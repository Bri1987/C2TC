#include "converter2/analysis.h"
#include <clang/AST/ParentMapContext.h>
#include <clang/Basic/Builtins.h>
#include <clang/Basic/SourceManager.h>
#include <clang/Basic/TargetInfo.h>
#include <llvm/ADT/DenseMap.h>
#include <llvm/ADT/STLExtras.h>
#include <llvm/ADT/StringSwitch.h>
#include <llvm/Support/SaveAndRestore.h>

#include <algorithm>
#include <ranges>
#include <utility>

#include "converter2/ast_helpers.h"
#include "converter2/rules/registry.h"
#include "converter2/source.h"
#include "rule_call.h"
#include "llvm_compat.h"

namespace cpp2rust::converter2 {
namespace {

bool IsFlexibleArrayMember(const clang::MemberExpr &member,
                           const clang::ASTContext &ctx) {
#if LLVM_VERSION_MAJOR == 15
  auto *field = clang::cast<clang::FieldDecl>(member.getMemberDecl());
  if (const auto *array = ctx.getAsConstantArrayType(member.getType())) {
    const unsigned level = ctx.getLangOpts().StrictFlexArrays;
    if (level >= 3)
      return false;
    if (array->getSize().isZero())
      return true;
    if (level == 2 || (level == 1 && array->getSize().ugt(1)))
      return false;
  } else if (!ctx.getAsIncompleteArrayType(member.getType())) {
    return false;
  }
  auto field_it = clang::RecordDecl::field_iterator(
      clang::DeclContext::decl_iterator(field));
  return ++field_it == field->getParent()->field_end();
#else
  return member.isFlexibleArrayMemberLike(
      ctx, ctx.getLangOpts().getStrictFlexArraysLevel());
#endif
}

// The pragma stays in the source, so its implicit visibility attribute
// does not require a separate declaration rewrite.
bool PreservedAttribute(const clang::Attr *attr) {
  return attr->isImplicit() && clang::isa<clang::VisibilityAttr>(attr);
}

const clang::Attr *
UnsupportedFunctionAttribute(const clang::FunctionDecl &decl) {
  const auto &sm = decl.getASTContext().getSourceManager();
  const bool native_redeclaration =
      !decl.getDefinition() &&
      sm.isInSystemHeader(decl.getCanonicalDecl()->getLocation());
  // A native prototype can inherit attributes from a retained system header.
  for (const auto *attr : decl.attrs())
    if (!(native_redeclaration && attr->isInherited()) &&
        !IsSourceOnlyFunctionAttribute(attr) &&
        !clang::isa<clang::VisibilityAttr, clang::UnusedAttr,
                    clang::AlwaysInlineAttr, clang::NoInlineAttr,
                    clang::ColdAttr, clang::HotAttr, clang::NoThrowAttr,
                    clang::C11NoReturnAttr,
                    clang::NoSanitizeAttr, clang::DeprecatedAttr,
                    clang::WarnUnusedResultAttr>(attr))
      return attr;
  return nullptr;
}

std::string AttributeError(llvm::StringRef declaration,
                           const clang::Attr &attr) {
  const auto *spelling = attr.getSpelling();
  return "[C2TC-UNSUPPORTED] " + declaration.str() +
         " attributes are not implemented: " +
         (spelling ? spelling : "<implicit>");
}

bool NativeArithmetic(clang::QualType type) {
  if (const auto *complex = type->getAs<clang::ComplexType>())
    return complex->getElementType()->isRealFloatingType();
  return type->isArithmeticType() && type->isRealType() &&
         type->getAs<clang::BuiltinType>();
}

bool SupportedArgvType(const clang::ParmVarDecl &parameter) {
  const auto &ctx = parameter.getASTContext();
  auto argv = parameter.getType();
  if (!argv->isPointerType())
    return false;
  // char *const argv[] has read-only slots, with the same entry ABI.
  auto slot = argv->getPointeeType().getCanonicalType();
  slot.removeLocalConst();
  return ctx.hasSameType(slot, ctx.getPointerType(ctx.CharTy)) ||
         ctx.hasSameType(slot, ctx.getPointerType(ctx.CharTy.withConst()));
}

// A signal handler can set this flag without a TLS lookup, allocation or
// lock. Keep the volatile accesses and require a lock-free atomic of the
// same size and alignment. Its address must never cross an ABI boundary.
bool IsSignalFlag(const clang::VarDecl &var) {
  auto type = var.getType();
  auto *alias = clang::dyn_cast<clang::TypedefType>(type.getTypePtr());
  if (var.getStorageClass() != clang::SC_Static || !var.isFileVarDecl() ||
      var.getTLSKind() != clang::VarDecl::TLS_None || type.isConstQualified() ||
      !alias || alias->getDecl()->getName() != "sig_atomic_t" ||
      IsUserDefinedDecl(alias->getDecl()) || !type->isIntegerType())
    return false;
  auto &ctx = var.getASTContext();
  auto atomic = ctx.getAtomicType(type.getUnqualifiedType());
  return ctx.getTypeSize(type) == ctx.getTypeSize(atomic) &&
         ctx.getTypeAlign(type) == ctx.getTypeAlign(atomic) &&
         ctx.getTargetInfo().hasBuiltinAtomic(ctx.getTypeSize(type),
                                             ctx.getTypeAlign(type));
}

bool SupportedGlobalAttributes(const clang::VarDecl &decl) {
  for (const auto *attr : decl.attrs()) {
    if (PreservedAttribute(attr) || clang::isa<clang::UnusedAttr>(attr) ||
        clang::isa<clang::VisibilityAttr>(attr))
      continue;
    if (clang::isa<clang::AlignedAttr>(attr) &&
        decl.getType().isConstQualified() && ManagedArrayAlignment(decl))
      continue;
    return false;
  }
  return true;
}

// Keep the condition in the output, including any short-circuit side effects.
bool AlwaysFalse(const clang::Expr *expr, const clang::ASTContext &ctx) {
  if (auto value = expr->getIntegerConstantExpr(ctx))
    return *value == 0;
  const auto *logical =
      clang::dyn_cast<clang::BinaryOperator>(expr->IgnoreParenImpCasts());
  return logical && logical->getOpcode() == clang::BO_LAnd &&
         (AlwaysFalse(logical->getLHS(), ctx) ||
          AlwaysFalse(logical->getRHS(), ctx));
}

bool HasEntryLabel(const clang::Stmt *stmt) {
  return stmt && (clang::isa<clang::LabelStmt, clang::SwitchCase>(stmt) ||
                  std::ranges::any_of(stmt->children(), HasEntryLabel));
}

bool IsNonLayoutTagAttribute(const clang::Attr *attr) {
  return clang::isa<clang::DeprecatedAttr, clang::UnusedAttr,
                    clang::VisibilityAttr>(attr);
}

bool SupportedRecordAttributes(const clang::RecordDecl &record) {
  return llvm::all_of(record.attrs(), [](const auto *attr) {
    return IsNonLayoutTagAttribute(attr) ||
           clang::isa<clang::PackedAttr, clang::AlignedAttr>(attr);
  });
}

// 每次分析一个函数；对象索引随分析结果交给后续阶段。
class FunctionAnalyzer {
public:
  FunctionAnalyzer(const RuleRegistry &rules, const BoxedVars &boxed,
                   TypeFacts &types, const GlobalObjects &globals)
      : rules_(rules), boxed_(boxed), types_(types), globals_(globals) {}

  // 先登记参数，再按原 AST 遍历函数体。失败时整份结果丢弃。
  llvm::Expected<FunctionAnalysis> Run(const clang::FunctionDecl &function) {
    result_.function = &function;
    if (&function.getASTContext() != &rules_.context())
      Fail({}, "[C2TC-INTERNAL] function belongs to another AST");
    else if (rules_.context().getDiagnostics().hasErrorOccurred())
      Fail(function.getLocation(), "cannot analyze an AST with errors");
    else if (rules_.context().getLangOpts().CPlusPlus)
      Fail(function.getLocation(),
           "[C2TC-UNSUPPORTED] C++ function analysis is not implemented");
    else if (const auto *attr = UnsupportedFunctionAttribute(function))
      Fail(function.getLocation(), (AttributeError("function", *attr) +
                                    " on '" + function.getNameAsString() + "'")
                                       .c_str());
    else if (!function.doesThisDeclarationHaveABody())
      Fail(function.getLocation(),
           "expected an ordinary C function definition");
    else {
      ValueRepresentation value;
      if (Value(function.getReturnType(), function.getLocation(), value)) {
        if (std::ranges::all_of(
                function.parameters(),
                [&](auto *param) { return Object(param, nullptr); }) &&
            Statement(function.getBody())) {
          for (auto *use : global_uses_) {
            auto *decl = clang::cast<clang::VarDecl>(use->getDecl());
            if (global_use_counts_.lookup(decl->getCanonicalDecl()) >= 2)
              result_.cached_global_uses.push_back(use);
          }
          if (!result_.jumps.empty()) {
            const auto &sm = rules_.context().getSourceManager();
            result_.lower_jumps =
                std::ranges::any_of(result_.jumps,
                                    [&](auto *jump) {
                                      return sm.isBeforeInTranslationUnit(
                                          jump->getLabel()->getLocation(),
                                          jump->getGotoLoc());
                                    }) ||
                !result_.literal_slots.empty() ||
                std::ranges::any_of(result_.objects, [&](const auto &object) {
                  return object.hoist ||
                         object.storage == ObjectStorage::Static ||
                         object.OwnsStorage(
                             types_.lookup(object.decl->getType()));
                });
          }
          return std::move(result_);
        }
      }
    }
    return std::move(error_);
  }

  llvm::Error CheckDeclaration(const clang::Decl *decl) {
    if (clang::isa<clang::StaticAssertDecl>(decl))
      return llvm::Error::success();
    ValueRepresentation value;
    if (auto *fn = clang::dyn_cast<clang::FunctionDecl>(decl)) {
      if (const auto *attr = UnsupportedFunctionAttribute(*fn))
        Fail(fn->getLocation(), (AttributeError("function", *attr) + " on '" +
                                 fn->getNameAsString() + "'")
                                    .c_str());
      else if ((!fn->hasPrototype() &&
                (fn->getNumParams() != 0 || !fn->getDefinition())) ||
               (fn->isMain() && fn->getNumParams() != 0 && !HasArgvEntry(*fn)))
        Fail(fn->getLocation(),
             "[C2TC-UNSUPPORTED] expected an ordinary C prototype");
      else if (HasArgvEntry(*fn) && !SupportedArgvType(*fn->getParamDecl(1)))
        Fail(fn->getLocation(), "expected char ** or const char ** argv");
      else {
        const bool declaration_only = !fn->getDefinition();
        const auto check_type = [&](clang::QualType type,
                                    clang::SourceLocation loc) {
          const auto *record = type->getAsRecordDecl();
          // An unimplemented function's declaration can mention an incomplete
          // record by value. There is no record layout to lower here.
          return (declaration_only && record && !record->getDefinition()) ||
                 Value(type, loc, value);
        };
        if (check_type(fn->getReturnType(), fn->getLocation()))
          for (auto *param : fn->parameters())
            if (!check_type(param->getType(), param->getLocation()))
              break;
      }
    } else if (auto *var = clang::dyn_cast<clang::VarDecl>(decl)) {
      if (!SupportedGlobalAttributes(*var))
        Fail(var->getLocation(),
             "[C2TC-UNSUPPORTED] global attributes are not implemented");
      else if (var->getType().isVolatileQualified() &&
               !var->getType()->isAtomicType() && !IsSignalFlag(*var))
        Fail(var->getLocation(), "[C2TC-UNSUPPORTED] volatile static storage "
                                 "requires synchronization");
      else
        Value(var->getType(), var->getLocation(), value);
    } else if (auto *alias = clang::dyn_cast<clang::TypedefDecl>(decl)) {
      const auto type = alias->getUnderlyingType();
      const auto supported = [&](const clang::Attr *attr) {
        // The C frontend checks the format before lowering the function pointer
        // ABI.
        if (clang::isa<clang::FormatAttr>(attr))
          return type->isFunctionPointerType();
        return !type->isPointerType() &&
               (clang::isa<clang::AlignedAttr, clang::DeprecatedAttr>(attr) ||
                (type->isIntegerType() && clang::isa<clang::ModeAttr>(attr)));
      };
      const auto attributes = alias->attrs();
      if (auto attr = llvm::find_if_not(attributes, supported);
          attr != attributes.end())
        Fail(alias->getLocation(), AttributeError("typedef", **attr).c_str());
      else if (auto *record = type->getAsRecordDecl();
               !record || record->getDefinition()) {
        // An alias for an opaque system type (e.g. FILE) needs no by-value
        // representation. Each actual use is checked separately.
        const auto *rule = record ? rules_.GetTypeRule(type) : nullptr;
        if (!rule || !rule->initializer.empty() || IsUserDefinedDecl(record))
          Value(type, alias->getLocation(), value);
      }
    } else if (auto *tag = clang::dyn_cast<clang::EnumDecl>(decl)) {
      if (!llvm::all_of(tag->attrs(), [](const auto *attr) {
            return IsNonLayoutTagAttribute(attr) ||
                   clang::isa<clang::PackedAttr>(attr);
          }))
        Fail(tag->getLocation(),
             "[C2TC-UNSUPPORTED] enum attributes are not supported");
    } else if (auto *tag = clang::dyn_cast<clang::RecordDecl>(decl)) {
      if ((!tag->isStruct() && !tag->isUnion()) ||
          !SupportedRecordAttributes(*tag))
        Fail(tag->getLocation(), "[C2TC-UNSUPPORTED] this record kind or "
                                 "attribute is not supported");
      else if (tag->isCompleteDefinition())
        Value(llvm_compat::CanonicalTagType(rules_.context(), tag),
              tag->getLocation(), value);
    } else {
      Fail(decl->getLocation(),
           "[C2TC-UNSUPPORTED] this declaration is not implemented");
    }
    return std::move(error_);
  }

  llvm::Expected<ExpressionChanges> Initializer(const clang::VarDecl &decl) {
    const auto *init = decl.getInit();
    if (init && !init->isConstantInitializer(rules_.context(), false))
      Fail(init->getExprLoc(), "expected a constant static initializer");
    else if (Expression(init, true))
      return std::move(result_.expressions);
    return std::move(error_);
  }

private:
  // 记下第一个不支持的位置。调用方拿到 Error 时不会同时拿到半份分析结果。
  bool Fail(clang::SourceLocation loc, const char *message) {
    error_ = llvm::createStringError(
        llvm::inconvertibleErrorCode(), "%s: %s",
        loc.printToString(rules_.context().getSourceManager()).c_str(),
        message);
    return false;
  }

  // 逐层检查类型映射和限定符，再决定标量或数据指针的表示。
  // 沿用原生表达式判定的排除条件，受检数据指针沿用 Ptr 路径。
  bool NativeArrayType(clang::QualType type) const {
    const auto *array = rules_.context().getAsConstantArrayType(type);
    if (!array)
      return false;
    auto element = types_.find(array->getElementType());
    return element != types_.end() &&
           element->second == ValueRepresentation::Native;
  }

  // 仅沿内联成员递归，
  // 指针本身拥有句柄，不展开它所指向的记录。
  bool OwnsField(clang::QualType type) const {
    if (IsVaCursorType(rules_.context(), type) ||
        (type->isPointerType() && !type->isFunctionPointerType() &&
         !rules_.IsNativePointer(type)) ||
        type->isIncompleteArrayType())
      return true;
    if (const auto *array = rules_.context().getAsConstantArrayType(type))
      return array->getElementType()->isArrayType() ||
             array->getElementType()->isFunctionPointerType() ||
             OwnsField(array->getElementType());
    if (const auto *record = type->getAsRecordDecl()) {
      if (record->isUnion() || boxed_.RequiresOwnedArrayFields(record))
        return true;
      if (const auto *definition = record->getDefinition())
        return std::ranges::any_of(
            definition->fields(),
            [&](const auto *field) { return OwnsField(field->getType()); });
    }
    return false;
  }

  bool NativeVolatileField(clang::QualType type) const {
    return type.isVolatileQualified() &&
           (type->isRealType() || type->isFunctionPointerType());
  }

  bool Record(clang::QualType type, const clang::RecordDecl &record,
              clang::SourceLocation loc, ValueRepresentation &value) {
    const auto *definition = record.getDefinition();
    if (!definition || (!definition->isStruct() && !definition->isUnion()) ||
        !SupportedRecordAttributes(*definition))
      return Fail(loc,
                  "[C2TC-UNSUPPORTED] this use requires a complete C record "
                  "with supported attributes");
    auto &ctx = rules_.context();
    const auto canonical = llvm_compat::CanonicalTagType(ctx, definition);
    if (auto known = types_.find(canonical); known != types_.end()) {
      value = known->second;
      types_.try_emplace(type, value);
      return true;
    }
    if (OwnsField(type)) {
      // Packed integer fields and their arrays use the source byte layout.
      if (definition->hasAttr<clang::PackedAttr>() &&
          !llvm::all_of(definition->fields(), [&](const auto *field) {
            auto type = field->getType();
            if (const auto *array = ctx.getAsIncompleteArrayType(type))
              return array->getElementType()->isCharType();
            if (!definition->hasFlexibleArrayMember())
              while (const auto *array = ctx.getAsConstantArrayType(type))
                type = array->getElementType();
            return type->isIntegerType();
          }))
        return Fail(loc, "[C2TC-UNSUPPORTED] packed managed record requires "
                         "integer fields and arrays");
      value = ValueRepresentation::OwnedRecord;
    }
    types_.try_emplace(canonical, value);
    types_.try_emplace(type, value);
    for (const auto *field : definition->fields()) {
      // Native declarations keep their attributes. Managed records use the
      // source layout for byte offsets and layout queries.
      if (!llvm::all_of(field->attrs(), [](const auto *attr) {
            return IsNonLayoutTagAttribute(attr) ||
                   clang::isa<clang::AlignedAttr>(attr);
          }))
        return Fail(
            field->getLocation(),
            "[C2TC-UNSUPPORTED] record field attributes are not implemented");
      if (value == ValueRepresentation::OwnedRecord) {
        if (field->isBitField() &&
            (!definition->isStruct() || !field->getIdentifier() ||
             field->getType().isVolatileQualified()))
          return Fail(field->getLocation(),
                      "[C2TC-UNSUPPORTED] owned bit-fields require named "
                      "non-volatile fields");
        if (field->getType().isVolatileQualified() &&
            (definition->isUnion() || !NativeVolatileField(field->getType())))
          return Fail(field->getLocation(),
                      "[C2TC-UNSUPPORTED] volatile field in an owned record "
                      "requires native storage");
        if (field->getType()->isAtomicType())
          return Fail(field->getLocation(),
                      "[C2TC-UNSUPPORTED] atomic field in an owned record is "
                      "not implemented");
      }
      auto field_type = field->getType();
      ValueRepresentation representation;
      if (!Value(field_type, field->getLocation(), representation))
        return false;
    }
    return true;
  }

  bool Value(clang::QualType type, clang::SourceLocation loc,
             ValueRepresentation &value) {
    if (auto known = types_.find(type); known != types_.end()) {
      value = known->second;
      return true;
    }
    if ((type.isVolatileQualified() && !type->isPointerType() &&
         !type->isVoidType()) ||
        type->isAtomicType()) {
      auto payload = type;
      if (const auto *atomic = type->getAs<clang::AtomicType>())
        payload = atomic->getValueType();
      if (!payload->isRealType())
        return Fail(loc, "[C2TC-UNSUPPORTED] qualified payload requires native "
                         "scalar storage");
      value = ValueRepresentation::Native;
      types_.try_emplace(type, value);
      return true;
    }
    if (IsVaCursorType(rules_.context(), type)) {
      value = ValueRepresentation::VaList;
      types_.try_emplace(type, value);
      return true;
    }
    const auto *type_rule = rules_.GetTypeRule(type);
    if (type_rule && type_rule->owned_record && type->isRecordType()) {
      value = ValueRepresentation::OwnedRecord;
      types_.try_emplace(type, value);
      types_.try_emplace(type.getCanonicalType(), value);
      return true;
    }
    if (type_rule &&
        (type->isEnumeralType() || rules_.GetNativeRecordRule(type))) {
      value = ValueRepresentation::Native;
      types_.try_emplace(type, value);
      return true;
    }
    if (rules_.IsNativePointer(type)) {
      value = ValueRepresentation::Native;
      types_.try_emplace(type, value);
      return true;
    }
    if (type->isPointerType() && type_rule &&
        type_rule->type_info.is_refcount_pointer &&
        !type->isVoidPointerType() && !type->isFunctionPointerType()) {
      value = ValueRepresentation::MappedPointer;
      types_.try_emplace(type, value);
      return true;
    }
    if (type->isPointerType()) {
      const auto *row = rules_.context().getAsVariableArrayType(type->getPointeeType());
      if (row && NativeArithmetic(row->getElementType()) &&
          !row->getElementType().hasQualifiers()) {
        value = ValueRepresentation::CheckedPointer;
        types_.try_emplace(type, value);
        types_.try_emplace(type.getCanonicalType(), value);
        return true;
      }
    }
    if (type->isVariablyModifiedType())
      return Fail(loc, "[C2TC-UNSUPPORTED] variable-length array type requires "
                       "an automatic array");
    const auto mapping = type_rule ? type_rule->type_info.type : std::string();
    if (!mapping.empty() && !(type->isVoidPointerType() && mapping == "AnyPtr"))
      return Fail(loc, "[C2TC-UNSUPPORTED] mapped types are not implemented");
    value = ValueRepresentation::Native;
    if (type->isConstantArrayType() || type->isIncompleteArrayType()) {
      const auto *array = rules_.context().getAsArrayType(type);
      if (!Value(array->getElementType(), loc, value))
        return false;
      value = ValueRepresentation::FixedArray;
    } else if (type->isFunctionType() || type->isFunctionPointerType()) {
      const bool pointer = type->isPointerType();
      const auto *prototype = (pointer ? type->getPointeeType() : type)
                                  ->getAs<clang::FunctionProtoType>();
      if (!prototype)
        return Fail(loc,
                    "[C2TC-UNSUPPORTED] expected a function pointer prototype");
      auto signature_type = [&](clang::QualType item) {
        if (IsVaCursorType(rules_.context(), item))
          return Value(item, loc, value);
        auto base = item;
        while (base->isPointerType())
          base = base->getPointeeType();
        if (auto *tag = base->getAsTagDecl()) {
          // Owned records and enums get target tags for file-scope typedefs.
          const bool has_target_tag =
              tag->getIdentifier() ||
              (tag->getTypedefNameForAnonDecl() &&
               (clang::isa<clang::EnumDecl>(tag) || OwnsField(base) ||
                rules_.GetNativeRecordRule(base)));
          if (tag->getDeclContext()->isFunctionOrMethod() || !has_target_tag)
            return Fail(loc, ("[C2TC-UNSUPPORTED] function pointer requires "
                              "a named file-scope signature type: " +
                              base.getAsString())
                                 .c_str());
        }
        return Value(item, loc, value);
      };
      if (!signature_type(prototype->getReturnType()) ||
          !std::ranges::all_of(prototype->param_types(), signature_type))
        return false;
      value = pointer ? ValueRepresentation::FunctionPointer
                      : ValueRepresentation::Native;
    } else if (type->isPointerType()) {
      auto pointee = type->getPointeeType();
      if (pointee->isAtomicType())
        return Fail(loc, "[C2TC-UNSUPPORTED] checked pointer requires an "
                         "unqualified payload");
      const auto *record = pointee->getAsRecordDecl();
      const bool opaque = record && !record->getDefinition() &&
                          record->getIdentifier() &&
                          IsUserDefinedDecl(record) &&
                          !record->getDeclContext()->isFunctionOrMethod();
      if (!opaque && !Value(pointee, loc, value))
        return false;
      value = ValueRepresentation::CheckedPointer;
    } else if (const auto *record = type->getAsRecordDecl()) {
      return Record(type, *record, loc, value);
    } else if (!type->isVoidType() && !type->isEnumeralType() &&
               !NativeArithmetic(type)) {
      return Fail(
          loc,
          "[C2TC-UNSUPPORTED] this type is not implemented in local analysis");
    }
    types_.try_emplace(type, value);
    return true;
  }

  bool SupportsByteType(clang::QualType type) const {
    if (type->isPointerType())
      return !type.hasQualifiers();
    if (type->isVoidType() || type->isArithmeticType())
      return true;
    if (type->isConstantArrayType() || type->isIncompleteArrayType())
      return SupportsByteType(
          rules_.context().getAsArrayType(type)->getElementType());
    const auto *record = type->getAsRecordDecl();
    if (record && rules_.GetByteReprRule(type))
      return true;
    const auto *definition = record ? record->getDefinition() : nullptr;
    if (!record || !IsUserDefinedDecl(record))
      return false;
    if (!definition)
      return record->getIdentifier() && !record->getParentFunctionOrMethod();
    // A union stores bytes directly. Only accessing an individual member
    // needs that member's codec; unused members still determine C layout.
    return definition->isUnion() ||
           (definition->isStruct() &&
            std::ranges::all_of(definition->fields(), [&](const auto *field) {
              if (field->isBitField())
                return SupportsBitFieldBytes(*field);
              return !field->getType().isVolatileQualified() &&
                     SupportsByteType(field->getType());
            }));
  }

  // A slot view converts its pointer value in both directions. Apply the same
  // rule recursively; no call-site or declaration shape is involved.
  bool SupportsPointerSlots(clang::QualType from, clang::QualType to) const {
    auto source = from->getPointeeType();
    auto target = to->getPointeeType();
    if (source.hasQualifiers() || target.hasQualifiers() ||
        !source->isPointerType() || !target->isPointerType() ||
        source->isFunctionPointerType() || target->isFunctionPointerType())
      return false;
    if (rules_.context().hasSameType(source, target))
      return true;
    auto left = source->getPointeeType();
    auto right = target->getPointeeType();
    if (left.isVolatileQualified() || right.isVolatileQualified())
      return false;
    return source->isVoidPointerType() || target->isVoidPointerType() ||
           (SupportsByteType(left) && SupportsByteType(right)) ||
           SupportsPointerSlots(source, target);
  }

  void PointerValueConversion(clang::QualType from, clang::QualType to) {
    from = from.getCanonicalType();
    to = to.getCanonicalType();
    auto &conversions = result_.expressions.pointer_values;
    if (std::ranges::any_of(conversions, [&](const auto &c) {
          return c.from == from && c.to == to;
        }))
      return;
    conversions.push_back({from, to, SupportsByteType(from->getPointeeType()),
                           SupportsByteType(to->getPointeeType())});
    PointerConversionSupport(from, to);
  }

  void PointerConversionSupport(clang::QualType from, clang::QualType to) {
    auto source = from->getPointeeType(), target = to->getPointeeType();
    if (from->isVoidPointerType() && IsPointerSlotValue(target))
      source = rules_.context().VoidPtrTy;
    else if (to->isVoidPointerType() && IsPointerSlotValue(source))
      target = rules_.context().VoidPtrTy;
    if (!IsPointerSlotValue(source) || !IsPointerSlotValue(target))
      return;
    PointerValueConversion(source, target);
    PointerValueConversion(target, source);
  }

  // 可证明无损的数值提升保留为原生转换。
  bool NeedsScalarCast(const clang::CastExpr &cast) const {
    auto *operand = cast.getSubExpr();
    auto from = operand->getType();
    auto to = cast.getType();
    if (from->isRealFloatingType() &&
        (to->isIntegerType() || to->isEnumeralType()))
      return true;
    if (!clang::isa<clang::ImplicitCastExpr>(cast))
      return false;
    auto &ctx = rules_.context();
    if (ctx.hasSameUnqualifiedType(from, to))
      return false;
    if (to->isEnumeralType())
      return true;
    if (from->isIntegerType() && to->isIntegerType()) {
      const auto width = ctx.getIntWidth(to);
      const bool signed_to = to->isSignedIntegerType();
      if (const auto *literal =
              clang::dyn_cast<clang::IntegerLiteral>(operand->IgnoreParens())) {
        return !literal->getValue().isIntN(width - signed_to);
      }
      const auto source_width = ctx.getIntWidth(from);
      const bool signed_from = from->isSignedIntegerType();
      // TrustC requires an explicit conversion across signedness even
      // when the C destination can represent every source value.
      return signed_from != signed_to || source_width > width ||
             ctx.getIntegerTypeOrder(from, to) > 0 || source_width > 64 ||
             width > 64;
    }
    if (from->isRealFloatingType() && to->isRealFloatingType())
      return ctx.getFloatingTypeOrder(from, to) >= 0;
    return true;
  }

  bool Object(const clang::VarDecl *decl, const clang::DeclStmt *statement) {
    const bool managed = boxed_.contains(decl);
    const bool external = decl->hasExternalStorage();
    auto *hoist = switch_declarations_.lookup(statement);
    const auto type = decl->getType();
    const bool native_static_function = decl->isStaticLocal() && !managed &&
                                        !hoist && type->isFunctionPointerType();
    const bool managed_array_alignment =
        managed && statement && !hoist && !external &&
        decl->getStorageDuration() == clang::SD_Automatic &&
        decl->hasAttr<clang::AlignedAttr>() && ManagedArrayAlignment(*decl);
    if ((managed && (decl->getType()->isAtomicType() ||
                     (decl->getType()->isPointerType() &&
                      decl->getType().isVolatileQualified()))) ||
        ((decl->isStaticLocal() || external) && !native_static_function &&
         (type.isVolatileQualified() || type->isAtomicType())))
      return Fail(
          decl->getLocation(),
          "[C2TC-UNSUPPORTED] qualified object requires native scalar storage");
    if ((!decl->isLocalVarDeclOrParm() && !external) ||
        !llvm::all_of(decl->attrs(),
                      [&](const auto *attr) {
                        return PreservedAttribute(attr) ||
                               clang::isa<clang::UnusedAttr>(attr) ||
                               (decl->getStorageDuration() ==
                                    clang::SD_Automatic &&
                                clang::isa<clang::UninitializedAttr>(attr)) ||
                               (clang::isa<clang::ParmVarDecl>(decl) &&
                                clang::isa<clang::NoEscapeAttr>(attr)) ||
                               ((!managed || managed_array_alignment) &&
                                clang::isa<clang::AlignedAttr>(attr));
                      }) ||
        (decl->getStorageDuration() != clang::SD_Automatic &&
         !decl->isStaticLocal() && !external))
      return Fail(decl->getLocation(), "[C2TC-UNSUPPORTED] expected ordinary "
                                       "automatic or static object storage");
    if (external && !globals_.count(decl->getCanonicalDecl()))
      return Fail(decl->getLocation(),
                  "[C2TC-UNSUPPORTED] extern must be defined in this input");
    // A previous file-scope declaration in the combined AST can end up
    // in a different output file from this block-scope extern.
    if (external &&
        !llvm::is_contained(result_.forward_globals, decl->getCanonicalDecl()))
      result_.forward_globals.push_back(decl->getCanonicalDecl());
    ValueRepresentation value;
    auto &ctx = rules_.context();
    if (const auto *variable = ctx.getAsVariableArrayType(type)) {
      const auto *spelling = decl->getTypeSourceInfo();
      const auto element = variable->getElementType();
      if (!statement || external || decl->getInit() ||
          decl->getStorageDuration() != clang::SD_Automatic || !spelling ||
          !spelling->getTypeLoc().getAs<clang::VariableArrayTypeLoc>() ||
          element.hasQualifiers() ||
          !(NativeArithmetic(element) ||
            (element->isPointerType() && !element->isVariablyModifiedType() &&
             !rules_.GetTypeRule(element))))
        return Fail(decl->getLocation(),
                    "[C2TC-UNSUPPORTED] expected a one-dimensional automatic "
                    "array of unqualified scalars");
      if (!Value(element, decl->getLocation(), value) ||
          !Expression(variable->getSizeExpr(), true))
        return false;
      types_.try_emplace(type, ValueRepresentation::FixedArray);
      types_.try_emplace(type.getCanonicalType(),
                         ValueRepresentation::FixedArray);
    } else if (!Value(type, decl->getLocation(), value)) {
      return false;
    }
    if (type->isPointerType() && type->getPointeeType()->isVariableArrayType()) {
      const auto *row = ctx.getAsVariableArrayType(type->getPointeeType());
      if (!row->getSizeExpr() || external || managed || hoist)
        return Fail(decl->getLocation(), "[C2TC-UNSUPPORTED] expected a local variable row pointer");
      if (!Expression(row->getSizeExpr(), true))
        return false;
    }
    const auto *array = ctx.getAsConstantArrayType(type);
    // 未取址的标量定长数组保留原生存储，访问时使用已知容量。
    const bool native_array = array && !managed &&
                              NativeArrayType(decl->getType()) &&
                              decl->getStorageDuration() == clang::SD_Automatic;
    auto storage = ObjectStorage::Direct;
    if (external || (decl->isStaticLocal() && !native_static_function))
      storage = ObjectStorage::Static;
    else if (managed)
      storage = ObjectStorage::Managed;
    if (decl->isStaticLocal() && !managed && decl->getType()->isIntegerType() &&
        !decl->getType()->isEnumeralType() &&
        rules_.context().getIntWidth(decl->getType()) <= 64) {
      uint64_t bits = 0;
      if (const auto *init = decl->getInit()) {
        clang::Expr::EvalResult constant;
        if (!init->EvaluateAsInt(constant, rules_.context()))
          return Fail(init->getExprLoc(),
                      "static initializer is not an integer constant");
        bits = constant.Val.getInt().getZExtValue();
      }
      storage = ObjectStorage::ThreadLocal;
      result_.static_locals.push_back({decl, bits});
    }
    if (hoist && !external && storage == ObjectStorage::Static)
      return Fail(decl->getLocation(), "[C2TC-UNSUPPORTED] switch-local static "
                                       "owner requires hoisted initialization");
    if (external || storage == ObjectStorage::ThreadLocal)
      hoist = nullptr;
    result_.AddObject({decl, statement, storage, {}, hoist, native_array});
    return storage == ObjectStorage::ThreadLocal ||
           Expression(decl->getInit(), true);
  }

  // Only record a use after selecting the access path. A speculative
  // lookup (for example, to check an array) must not count as a read.
  bool UseObject(const clang::VarDecl *decl, const clang::DeclRefExpr *ref,
                 AccessInfo &access) {
    auto *object = result_.FindObject(decl);
    if (!object)
      return false;
    object->uses.push_back(ref);
    if (object->storage == ObjectStorage::Managed)
      access.path = AccessPath::ManagedObject;
    else if (object->storage == ObjectStorage::Static)
      access.path = AccessPath::StaticObject;
    return true;
  }

  // 保留原位置和求值关系，不把 *p 的基址提升到语句外，也不生成访问字符串。
  // 沿用原来的直接访问、Value 存储和受检指针三种分流。
  bool Access(const clang::Expr *operation, const clang::Expr *place,
              AccessKind kind, bool result_used, AccessInfo *cursor = nullptr) {
    auto *inner = place->IgnoreParens();
    if (!Spelled(place) || !Spelled(inner))
      return false;
    if ((place->getType()->isVoidType() && kind != AccessKind::Address) ||
        (place->getType()->isVoidPointerType() &&
         kind == AccessKind::ReadWrite))
      return Fail(place->getExprLoc(), "access requires a typed pointer");
    if (kind == AccessKind::ReadWrite && place->getType()->isVariablyModifiedType())
      return Fail(place->getExprLoc(), "[C2TC-UNSUPPORTED] update of variable row pointer");
    // Pointers to a variable row store the checked element view. &vla
    // shares its starting address and extent with the decayed array.
    if (kind == AccessKind::Address && place->getType()->isVariableArrayType() &&
        clang::isa<clang::DeclRefExpr>(inner))
      kind = AccessKind::Decay;
    AccessInfo access{operation, place, kind, AccessPath::Direct, result_used};
    ValueRepresentation value;
    if (!Value(place->getType(), place->getExprLoc(), value))
      return false;
    if (auto *index = clang::dyn_cast<clang::ArraySubscriptExpr>(inner)) {
      const auto *array_ref = clang::dyn_cast<clang::DeclRefExpr>(
          index->getBase()->IgnoreParenImpCasts());
      const auto *array_decl =
          array_ref ? clang::dyn_cast<clang::VarDecl>(array_ref->getDecl())
                    : nullptr;
      auto *object = result_.FindObject(array_decl);
      const auto *row = clang::dyn_cast<clang::ArraySubscriptExpr>(
          index->getBase()->IgnoreParenImpCasts());
      if (row && row->getType()->isVariableArrayType()) {
        auto *base = row->getBase();
        auto *ref = clang::dyn_cast<clang::DeclRefExpr>(base->IgnoreParenImpCasts());
        auto *pointer = ref ? clang::dyn_cast<clang::VarDecl>(ref->getDecl()) : nullptr;
        if (!pointer || !result_.FindObject(pointer) ||
            !pointer->getType()->isPointerType() || kind == AccessKind::Address)
          return Fail(row->getExprLoc(), "[C2TC-UNSUPPORTED] expected a direct variable row access");
        access.path = AccessPath::CheckedPointer;
        access.base = base;
        access.row_pointer = pointer;
        access.row_index = row->getIdx();
        access.index = index->getIdx();
        if (!Expression(access.row_index, true) ||
            !PointerPosition(base, access.index, kind, access.receiver))
          return false;
      } else if (kind != AccessKind::Address && kind != AccessKind::Decay &&
                 CanUseNativeArray(index->getBase())) {
        if (!NativeSubscript(*index, kind))
          return false;
      } else if (kind != AccessKind::Address && kind != AccessKind::Decay &&
                 InlineArrayProjection(*index)) {
        if (!CheckedProjection(*index, kind, access))
          return false;
      } else if (kind != AccessKind::Address && kind != AccessKind::Decay &&
                 array_decl &&
                 (array_decl->getType()->isConstantArrayType() ||
                  array_decl->getType()->isVariableArrayType()) &&
                 (object || globals_.count(array_decl->getCanonicalDecl()))) {
        access.path = AccessPath::FixedArrayElement;
        access.base = array_ref;
        access.index = index->getIdx();
        access.receiver = !object || object->storage == ObjectStorage::Static
                              ? AccessReceiver::StaticSlot
                          : object->storage == ObjectStorage::Managed
                              ? AccessReceiver::Slot
                              : AccessReceiver::Local;
        if (object)
          object->uses.push_back(array_ref);
        if (!FitsSizeIndex(access.index) || !Expression(access.index, true))
          return false;
      } else {
        access.path = AccessPath::CheckedPointer;
        access.base = index->getBase();
        access.index = index->getIdx();
        if (!PointerPosition(access.base, access.index, kind, access.receiver))
          return false;
      }
    } else if (auto *member = clang::dyn_cast<clang::MemberExpr>(inner)) {
      auto *field = clang::cast<clang::FieldDecl>(member->getMemberDecl());
      const bool native_place = CanUseNativePlace(member);
      const auto record =
          llvm_compat::CanonicalTagType(rules_.context(), field->getParent());
      const auto representation = types_.lookup(record);
      auto field_type = field->getType();
      access.live_volatile_field =
          representation == ValueRepresentation::OwnedRecord &&
          !field->getParent()->isUnion() && NativeVolatileField(field_type) &&
          kind != AccessKind::Address && kind != AccessKind::Decay;
      access.bit_field =
          !native_place && field->isBitField() &&
          field->getParent()->isStruct() &&
          !member->getType().isVolatileQualified() &&
          (kind == AccessKind::Read || kind == AccessKind::Write ||
           kind == AccessKind::ReadWrite);
      if (((field->isBitField() && !access.bit_field) ||
           field_type->isAtomicType() ||
           (field_type.isVolatileQualified() && !access.live_volatile_field)) &&
          !native_place)
        return Fail(member->getExprLoc(),
                    "[C2TC-UNSUPPORTED] qualified or bit-field access requires "
                    "native storage");
      if (field->getParent()->isUnion() && !IsNativeUnionField(*member)) {
        if (!SupportsByteType(field->getType()))
          return Fail(member->getExprLoc(),
                      ("union member requires a byte representation: " +
                       field->getNameAsString() + " (" +
                       field->getType().getAsString() + ")")
                          .c_str());
        access.union_member = field;
      }
      const bool replace_owned =
          kind == AccessKind::Write &&
          (IsCheckedHandle(value) || value == ValueRepresentation::OwnedRecord);
      if (access.union_member && !member->isArrow() &&
          !member->getBase()->isLValue() && kind == AccessKind::Read) {
        access.path = AccessPath::UnionValue;
        access.base = member->getBase();
        if (!Expression(access.base, true))
          return false;
      } else if (!member->isArrow() && !member->getBase()->isLValue() &&
                 kind == AccessKind::Read &&
                 types_.lookup(member->getBase()->getType()) ==
                     ValueRepresentation::OwnedRecord) {
        access.path = AccessPath::TemporaryRecord;
        access.base = member->getBase();
        if (!Expression(access.base, true))
          return false;
      } else if (!access.union_member && !replace_owned &&
                 !access.live_volatile_field && kind != AccessKind::Address &&
                 kind != AccessKind::Decay && native_place) {
        if (!NativeProjection(member, kind != AccessKind::Read))
          return false;
      } else if (!CheckedProjection(
                     *member, access.union_member ? AccessKind::Address : kind,
                     access)) {
        return false;
      }
      if (access.union_member && access.path != AccessPath::UnionValue)
        access.projection.pop_back();
    } else if (auto *ref = clang::dyn_cast<clang::DeclRefExpr>(inner)) {
      auto *decl = clang::dyn_cast<clang::VarDecl>(ref->getDecl());
      if (!UseObject(decl, ref, access)) {
        if (decl && globals_.count(decl->getCanonicalDecl())) {
          if (decl->getType().isVolatileQualified() &&
              !decl->getType()->isAtomicType()) {
            if (kind != AccessKind::Read && kind != AccessKind::Write)
              return Fail(ref->getExprLoc(), "[C2TC-UNSUPPORTED] signal flag "
                                             "requires direct loads and stores");
          } else if (!decl->getType()->isAtomicType())
            access.path = AccessPath::StaticObject;
        } else if (const auto *rule = rules_.GetExprRule(ref);
                   rule && rule->returns_place) {
          access.path = AccessPath::CheckedPointer;
          access.place_rule = rule;
        } else {
          return Fail(ref->getExprLoc(),
                      "[C2TC-UNSUPPORTED] access to an object "
                      "without a definition in this input");
        }
      }
    } else if (clang::isa<clang::StringLiteral, clang::PredefinedExpr>(inner) &&
               kind == AccessKind::Decay) {
      access.path = AccessPath::StringLiteral;
    } else if (auto *literal =
                   clang::dyn_cast<clang::CompoundLiteralExpr>(inner)) {
      if (!Literal(literal))
        return false;
      if (kind == AccessKind::Address || kind == AccessKind::Decay) {
        if (literal->getType()->isEnumeralType())
          return Fail(literal->getExprLoc(),
                      "[C2TC-UNSUPPORTED] this compound literal storage is not "
                      "implemented");
        if (literal->isFileScope()) {
          result_.expressions.static_literals.push_back(literal);
        } else {
          auto *scope = LiteralScope(*literal);
          if (!scope)
            return Fail(literal->getExprLoc(),
                        "compound literal requires an enclosing C scope");
          result_.literal_slots.push_back({literal, scope});
        }
        access.path = AccessPath::CompoundLiteral;
      } else if (kind == AccessKind::Read) {
        // A direct literal read constructs a fresh target value. Its source
        // lvalue category does not require cloning that temporary again.
        access.kind = AccessKind::Move;
      }
    } else if (auto *unary = clang::dyn_cast<clang::UnaryOperator>(inner);
               unary && unary->getOpcode() == clang::UO_Deref) {
      auto *base = unary->getSubExpr();
      access.path = AccessPath::CheckedPointer;
      access.base = base;
      if (kind == AccessKind::Read && place->getType()->isRealType() &&
          !place->getType().isVolatileQualified()) {
        auto *member =
            clang::dyn_cast<clang::MemberExpr>(base->IgnoreParenImpCasts());
        if (member && IsManagedPointerField(member) &&
            rules_.context().hasSameUnqualifiedType(base->getType(),
                                                    member->getType())) {
          access.path = AccessPath::Direct;
          if (!CheckedProjection(*member, kind, access))
            return false;
          access.follow_pointer_field = true;
        }
        auto *nested =
            clang::dyn_cast<clang::UnaryOperator>(base->IgnoreParenImpCasts());
        if (nested &&
            rules_.context().hasSameUnqualifiedType(base->getType(),
                                                    nested->getType()) &&
            IsDirectLocalPointer(nested->getSubExpr())) {
          if (nested->getOpcode() == clang::UO_Deref) {
            access.path = AccessPath::IndirectPointerRead;
            access.base = nested->getSubExpr();
          } else if (nested->isIncrementDecrementOp() && nested->isPostfix()) {
            access.pointer_step = nested;
            access.base = nested->getSubExpr();
          }
        }
      }
      if (!access.follow_pointer_field &&
          !PointerPosition(access.base, nullptr, kind, access.receiver))
        return false;
    } else {
      return Fail(place->getExprLoc(),
                  "[C2TC-UNSUPPORTED] this access path is not implemented");
    }
    if ((kind == AccessKind::Address || kind == AccessKind::Decay) &&
        access.path == AccessPath::Direct)
      return Fail(place->getExprLoc(),
                  "[C2TC-UNSUPPORTED] address requires checked object storage");
    // 同原 ConvertIncAndDec：safe 区的原生 ++ 不交出原 C 的结果。
    // 因此还要区分结果是否被使用，不能只看它的类型仍为 int。
    auto *update = clang::dyn_cast<clang::UnaryOperator>(operation);
    bool update_result = update && update->isIncrementDecrementOp() &&
                         (result_used || place->getType()->isBooleanType() ||
                          place->getType()->isEnumeralType());
    // 同原 ConvertAssignment：窄整数的复合更新须保留计算类型和写回转换。
    auto *compound = clang::dyn_cast<clang::CompoundAssignOperator>(operation);
    bool promoted_update =
        compound &&
        (!rules_.context().hasSameUnqualifiedType(
             place->getType(), compound->getComputationResultType()) ||
         !rules_.context().hasSameUnqualifiedType(compound->getRHS()->getType(),
                                                  place->getType()));
    if (access.path == AccessPath::Direct &&
        ((kind == AccessKind::ReadWrite && IsCheckedHandle(value) &&
          place->getType().isVolatileQualified()) ||
         ((update_result || promoted_update) &&
          (place->getType().isVolatileQualified() ||
           place->getType()->isAtomicType()))))
      return Fail(
          operation->getExprLoc(),
          "[C2TC-UNSUPPORTED] qualified update requires native evaluation");
    if (access.path == AccessPath::StaticObject ||
        (access.path == AccessPath::FixedArrayElement &&
         access.receiver == AccessReceiver::StaticSlot))
      StaticUse(access.base ? access.base : place);
    if (cursor || access.path != AccessPath::Direct ||
        (value != ValueRepresentation::Native &&
         value != ValueRepresentation::FunctionPointer) ||
        kind == AccessKind::Address || update_result || promoted_update) {
      access.check_index = access.path == AccessPath::CheckedPointer &&
                           access.index &&
                           NeedsOffsetCheck(*access.index, false);
      access.check_step =
          compound && place->getType()->isPointerType() &&
          NeedsOffsetCheck(*compound->getRHS(),
                           compound->getOpcode() == clang::BO_SubAssign);
      if (cursor)
        *cursor = std::move(access);
      else
        result_.expressions.accesses.push_back(std::move(access));
    }
    return true;
  }

  bool ExactRecordObject(const clang::Expr *expr) const {
    expr = expr->IgnoreParens();
    while (const auto *parent = GetEnclosingObject(expr))
      expr = parent->IgnoreParens();
    if (auto *ref = clang::dyn_cast<clang::DeclRefExpr>(expr)) {
      auto *object = clang::dyn_cast<clang::VarDecl>(ref->getDecl());
      return result_.FindObject(object) ||
             (object && globals_.count(object->getCanonicalDecl()));
    }
    auto *member = clang::dyn_cast<clang::MemberExpr>(expr);
    if (!member || !member->isArrow())
      return false;
    return PointsIntoDeclaredObject(member->getBase());
  }

  // A fixed array reached through an unchanged typed pointer still has its
  // declared shape. Byte views and unknown pointer origins use normal decay.
  bool PointsIntoDeclaredObject(const clang::Expr *expr) const {
    if (!IsDirectLocalPointer(expr))
      return false;
    auto *ref = clang::cast<clang::DeclRefExpr>(expr->IgnoreParenImpCasts());
    auto *pointer = clang::cast<clang::VarDecl>(ref->getDecl());
    if (!pointer->hasInit() || boxed_.IsReassigned(pointer))
      return false;
    auto &ctx = rules_.context();
    auto pointee = pointer->getType()->getPointeeType();
    auto *init = pointer->getInit()->IgnoreParens();
    if (auto *decay = clang::dyn_cast<clang::ImplicitCastExpr>(init);
        decay && decay->getCastKind() == clang::CK_ArrayToPointerDecay) {
      auto *array = decay->getSubExpr()->IgnoreParens();
      auto *fixed = ctx.getAsConstantArrayType(array->getType());
      return fixed && clang::isa<clang::DeclRefExpr>(array) &&
             ctx.hasSameUnqualifiedType(pointee, fixed->getElementType());
    }
    auto *address =
        clang::dyn_cast<clang::UnaryOperator>(init->IgnoreParenImpCasts());
    return address && address->getOpcode() == clang::UO_AddrOf &&
           clang::isa<clang::DeclRefExpr>(
               address->getSubExpr()->IgnoreParens()) &&
           ctx.hasSameUnqualifiedType(pointee,
                                      address->getSubExpr()->getType());
  }

  bool InlineArrayProjection(const clang::ArraySubscriptExpr &subscript) const {
    auto &ctx = rules_.context();
    const auto *sub = &subscript;
    const clang::Expr *array;
    do {
      array = sub->getBase()->IgnoreParenImpCasts();
      if (!array->getType()->isArrayType())
        return false;
      auto *nested = clang::dyn_cast<clang::ArraySubscriptExpr>(array);
      if (!nested ||
          !nested->getBase()->IgnoreParenImpCasts()->getType()->isArrayType())
        break;
      sub = nested;
    } while (true);
    auto *member = clang::dyn_cast<clang::MemberExpr>(array);
    if (!member) {
      if (!ctx.getAsConstantArrayType(array->getType()))
        return false;
      if (auto *row = clang::dyn_cast<clang::ArraySubscriptExpr>(array))
        return PointsIntoDeclaredObject(row->getBase());
      if (auto *row = clang::dyn_cast<clang::UnaryOperator>(array))
        return row->getOpcode() == clang::UO_Deref &&
               PointsIntoDeclaredObject(row->getSubExpr());
      return sub != &subscript && clang::isa<clang::DeclRefExpr>(array);
    }
    if (clang::cast<clang::FieldDecl>(member->getMemberDecl())
            ->getParent()
            ->isUnion())
      return false;
    if (ctx.getAsConstantArrayType(array->getType()) &&
        ExactRecordObject(member))
      return true;
    if (!OwnsRecordArrayField(*member))
      return false;
    if (CanUseNativePlace(member) || !IsFlexibleArrayMember(*member, ctx))
      return true;
    // A flexible tail reached through a pointer can span more than the
    // declared header. Keep the allocation-backed decay unless the source
    // index already fits in the inline header shape.
    const auto *fixed = ctx.getAsConstantArrayType(array->getType());
    clang::Expr::EvalResult index;
    return fixed && sub->getIdx()->EvaluateAsInt(index, ctx) &&
           !index.Val.getInt().isNegative() &&
           index.Val.getInt().getLimitedValue() <
               fixed->getSize().getLimitedValue();
  }

  // Keep inline union paths of rule-mapped native records intact. They use
  // the system ABI, not the byte representation of a translated C union.
  bool IsNativeUnionField(const clang::MemberExpr &member) const {
    const auto *base = &member;
    while (!base->isArrow()) {
      auto *parent = clang::dyn_cast<clang::MemberExpr>(
          base->getBase()->IgnoreParens());
      if (!parent)
        break;
      base = parent;
    }
    auto type = base->getBase()->getType();
    return rules_.GetNativeRecordRule(base->isArrow() ? type->getPointeeType()
                                                      : type);
  }

  // 沿字段和内联数组找到根，另存数组偏移供运行库定位。
  bool CheckedProjection(const clang::Expr &place, AccessKind kind,
                         AccessInfo &access) {
    const bool escapes =
        kind == AccessKind::Address || kind == AccessKind::Decay;
    auto *member = clang::dyn_cast<clang::MemberExpr>(&place);
    if (kind == AccessKind::Address && place.getType()->isArrayType() &&
        (!member || !OwnsRecordArrayField(*member)))
      return Fail(place.getExprLoc(), "[C2TC-UNSUPPORTED] whole native array "
                                      "field address is not implemented");
    access.base = &place;
    while (true) {
      if (auto *member = clang::dyn_cast<clang::MemberExpr>(access.base)) {
        auto *field = clang::cast<clang::FieldDecl>(member->getMemberDecl());
        if (member != &place && field->getParent()->isUnion() &&
            !IsNativeUnionField(*member)) {
          if (!Access(member, member, AccessKind::Address, true))
            return false;
          access.record = member->getType();
          access.path = AccessPath::CheckedPointer;
          break;
        }
        access.projection.push_back(field);
        access.base = member->getBase()->IgnoreParens();
        if (member->isArrow()) {
          access.path = AccessPath::CheckedPointer;
          break;
        }
        continue;
      }
      if (auto *sub = clang::dyn_cast<clang::ArraySubscriptExpr>(access.base);
          sub && !escapes &&
          (InlineArrayProjection(*sub) ||
           (access.has_projected_index && sub->getBase()
                                              ->IgnoreParenImpCasts()
                                              ->getType()
                                              ->isConstantArrayType()))) {
        access.projection.push_back(sub);
        access.has_projected_index = true;
        access.base = sub->getBase()->IgnoreParenImpCasts();
        continue;
      }
      if (auto *unary = clang::dyn_cast<clang::UnaryOperator>(access.base);
          unary && unary->getOpcode() == clang::UO_Deref) {
        access.base = unary->getSubExpr();
        access.path = AccessPath::CheckedPointer;
      }
      if (auto *literal =
              clang::dyn_cast<clang::CompoundLiteralExpr>(access.base)) {
        if (!Access(literal, literal, AccessKind::Address, true))
          return false;
        access.record = literal->getType();
        access.path = AccessPath::CheckedPointer;
      }
      break;
    }
    std::ranges::reverse(access.projection);
    for (const auto &step : access.projection)
      if (auto *sub = std::get_if<const clang::ArraySubscriptExpr *>(&step)) {
        auto *offset = (*sub)->getIdx();
        if (!FitsSizeIndex(offset) || !Expression(offset, true))
          return false;
      }
    if (const auto *sub =
            clang::dyn_cast<clang::ArraySubscriptExpr>(access.base);
        access.path == AccessPath::Direct && sub) {
      access.record = sub->getType();
      const auto *array = sub->getBase()->IgnoreParenImpCasts();
      const auto *ref = clang::dyn_cast<clang::DeclRefExpr>(array);
      const auto *var =
          ref ? clang::dyn_cast<clang::VarDecl>(ref->getDecl()) : nullptr;
      auto *object = result_.FindObject(var);
      access.index = sub->getIdx();
      if (!escapes && object && object->storage == ObjectStorage::Direct &&
          var->getType()->isConstantArrayType()) {
        access.path = AccessPath::FixedArrayElement;
        access.receiver = AccessReceiver::Local;
        access.base = array;
        object->uses.push_back(ref);
        if (!FitsSizeIndex(access.index) || !Expression(access.index, true))
          return false;
      } else {
        access.path = AccessPath::CheckedPointer;
        access.base = sub->getBase();
        if (!PointerPosition(access.base, access.index, AccessKind::Read,
                             access.receiver))
          return false;
      }
    } else if (access.path == AccessPath::CheckedPointer &&
               access.record.isNull()) {
      access.record = access.base->getType()->getPointeeType();
      if (!PointerOperand(access.base, access.receiver, true))
        return false;
    } else if (access.path == AccessPath::Direct) {
      access.record = access.base->getType();
      if (escapes && !access.base->isLValue() &&
          access.record->isRecordType()) {
        access.path = AccessPath::TemporaryObject;
        if (!Expression(access.base, true))
          return false;
        KeepTemporary(access.base);
      } else {
        const auto *ref = clang::dyn_cast<clang::DeclRefExpr>(access.base);
        const auto *var =
            ref ? clang::dyn_cast<clang::VarDecl>(ref->getDecl()) : nullptr;
        if (UseObject(var, ref, access)) {
          if (access.path == AccessPath::Direct) {
            if (escapes)
              return Fail(place.getExprLoc(),
                          "checked field has no managed storage");
            access.path = AccessPath::DirectProjection;
          }
        } else if (var && globals_.count(var->getCanonicalDecl())) {
          access.path = AccessPath::StaticObject;
        } else {
          return Fail(place.getExprLoc(),
                      "[C2TC-UNSUPPORTED] this checked record projection base "
                      "is not implemented");
        }
      }
    }
    if (access.has_projected_index && access.record->isConstantArrayType())
      return true;
    auto *decl = access.record->getAsRecordDecl();
    if (!decl || !decl->getDefinition())
      return Fail(place.getExprLoc(),
                  "checked field projection requires a complete record");
    return true;
  }

  bool CompoundInitializer(const clang::Expr *value) const {
    for (const auto &parent : rules_.context().getParents(*value)) {
      if (parent.get<clang::CompoundLiteralExpr>())
        return true;
      if (auto *expr = parent.get<clang::Expr>();
          expr &&
          clang::isa<clang::InitListExpr, clang::DesignatedInitExpr>(expr) &&
          CompoundInitializer(expr))
        return true;
    }
    return false;
  }

  const clang::Expr *FullExpression(const clang::Expr *value) const {
    auto *full = value;
    for (const auto &parent : rules_.context().getParents(*value)) {
      auto *expr = parent.get<clang::Expr>();
      if (expr &&
          (!clang::isa<clang::InitListExpr>(expr) || CompoundInitializer(expr)))
        full = FullExpression(expr);
    }
    return full;
  }

  // C 6.2.4p8 and 6.8p4: compound-literal initializers are part of the
  // containing expression; ordinary initializer expressions end separately.
  void KeepTemporary(const clang::Expr *value) {
    if (std::ranges::any_of(
            result_.expressions.temporary_objects,
            [&](const auto &item) { return item.value == value; }))
      return;
    auto *full = FullExpression(value);
    auto parents = rules_.context().getParents(*full);
    bool used = !full->getType()->isVoidType();
    if (parents.size() == 1) {
      if (parents[0].get<clang::CompoundStmt>() ||
          parents[0].get<clang::LabelStmt>() ||
          parents[0].get<clang::SwitchCase>())
        used = false;
      else if (auto *loop = parents[0].get<clang::ForStmt>())
        used = full == loop->getCond();
      else if (auto *loop = parents[0].get<clang::WhileStmt>())
        used = full == loop->getCond();
      else if (auto *loop = parents[0].get<clang::DoStmt>())
        used = full == loop->getCond();
      else if (auto *branch = parents[0].get<clang::IfStmt>())
        used = full == branch->getCond();
    }
    result_.expressions.temporary_objects.push_back({value, full, used});
  }

  bool CanUseNativePlace(const clang::Expr *expr) const {
    expr = expr->IgnoreParens();
    if (const auto *ref = clang::dyn_cast<clang::DeclRefExpr>(expr)) {
      const auto *decl = clang::dyn_cast<clang::VarDecl>(ref->getDecl());
      auto *object = result_.FindObject(decl);
      return object && object->storage == ObjectStorage::Direct;
    }
    if (const auto *member = clang::dyn_cast<clang::MemberExpr>(expr))
      return !member->isArrow() && (!member->getBase()->isLValue() ||
                                    CanUseNativePlace(member->getBase()));
    if (const auto *sub = clang::dyn_cast<clang::ArraySubscriptExpr>(expr))
      return CanUseNativeArray(sub->getBase());
    return clang::isa<clang::CompoundLiteralExpr>(expr);
  }

  bool CanUseNativeArray(const clang::Expr *base) const {
    base = base->IgnoreParenImpCasts();
    if (const auto *ref = clang::dyn_cast<clang::DeclRefExpr>(base)) {
      auto *object =
          result_.FindObject(clang::dyn_cast<clang::VarDecl>(ref->getDecl()));
      return object && object->native_array;
    }
    if (const auto *member = clang::dyn_cast<clang::MemberExpr>(base);
        member && OwnsRecordArrayField(*member))
      return false;
    return NativeArrayType(base->getType()) && CanUseNativePlace(base);
  }

  bool OwnsRecordArrayField(const clang::MemberExpr &member) const {
    auto *field = clang::cast<clang::FieldDecl>(member.getMemberDecl());
    auto record =
        llvm_compat::CanonicalTagType(rules_.context(), field->getParent());
    return types_.lookup(record) == ValueRepresentation::OwnedRecord;
  }

  bool NativeProjection(const clang::Expr *expr, bool write) {
    expr = expr->IgnoreParens();
    if (!Spelled(expr))
      return false;
    if (const auto *member = clang::dyn_cast<clang::MemberExpr>(expr))
      return member->isArrow() || !member->getBase()->isLValue()
                 ? Expression(member->getBase(), true)
                 : NativeProjection(member->getBase(), write);
    if (const auto *sub = clang::dyn_cast<clang::ArraySubscriptExpr>(expr))
      return NativeSubscript(*sub,
                             write ? AccessKind::Write : AccessKind::Read);
    if (const auto *literal = clang::dyn_cast<clang::CompoundLiteralExpr>(expr))
      return Literal(literal);
    if (!expr->isLValue())
      return Expression(expr, true);
    if (const auto *ref = clang::dyn_cast<clang::DeclRefExpr>(expr)) {
      const auto *decl = clang::dyn_cast<clang::VarDecl>(ref->getDecl());
      auto *object = result_.FindObject(decl);
      if (object) {
        object->uses.push_back(ref);
        return true;
      }
      if (decl && globals_.count(decl->getCanonicalDecl()))
        return true;
    }
    return Fail(
        expr->getExprLoc(),
        "[C2TC-UNSUPPORTED] this native projection base is not implemented");
  }

  bool NativeSubscript(const clang::ArraySubscriptExpr &place,
                       AccessKind kind) {
    auto *base = place.getBase()->IgnoreParenImpCasts();
    auto *index = place.getIdx();
    auto &ctx = rules_.context();
    auto length = ctx.getAsConstantArrayType(base->getType())
                      ->getSize()
                      .getLimitedValue();
    if (kind == AccessKind::Address)
      return Fail(place.getExprLoc(), "[C2TC-UNSUPPORTED] address of native "
                                      "array element is not implemented");
    if (!NativeProjection(base, kind != AccessKind::Read) ||
        !Expression(index, true))
      return false;
    clang::Expr::EvalResult constant;
    if (index->EvaluateAsInt(constant, ctx) &&
        !constant.Val.getInt().isNegative() &&
        constant.Val.getInt().getLimitedValue() < length)
      return true;
    if (!FitsSizeIndex(index))
      return false;
    result_.expressions.native_indices.push_back(
        {&place, base, length, kind != AccessKind::Read});
    return true;
  }

  bool FitsSizeIndex(const clang::Expr *index) {
    auto &ctx = rules_.context();
    if (ctx.getIntWidth(index->getType()) > ctx.getIntWidth(ctx.getSizeType()))
      return Fail(index->getExprLoc(),
                  "[C2TC-UNSUPPORTED] array index is wider than size_t");
    return true;
  }

  bool NeedsOffsetCheck(const clang::Expr &index, bool negate) const {
    auto &ctx = rules_.context();
    auto type = index.getType();
    const auto bits = ctx.getIntWidth(ctx.getPointerDiffType());
    const bool signed_index = type->isSignedIntegerOrEnumerationType();
    if (ctx.getIntWidth(type) <= bits - (!signed_index || negate))
      return false;
    clang::Expr::EvalResult constant;
    if (!index.EvaluateAsInt(constant, ctx))
      return true;
    const auto &number = constant.Val.getInt();
    if (!signed_index)
      return !number.isIntN(bits - 1);
    return !number.isSignedIntN(bits) ||
           (negate && number.sextOrTrunc(bits).isMinSignedValue());
  }

  bool PointerPosition(const clang::Expr *base, const clang::Expr *index,
                       AccessKind kind, AccessReceiver &receiver) {
    if (!Expression(index, true))
      return false;
    return kind == AccessKind::Address || kind == AccessKind::Decay
               ? Expression(base, true)
               : PointerOperand(base, receiver, true);
  }

  // 控制条件和未加花括号的子语句各有自己的 C 存储期。
  const clang::Stmt *LiteralScope(const clang::CompoundLiteralExpr &literal) {
    auto &ctx = rules_.context();
    auto node = clang::DynTypedNode::create(literal);
    while (true) {
      auto parents = ctx.getParents(node);
      if (parents.size() != 1)
        return nullptr;
      const auto &parent = parents[0];
      const auto *child = node.get<clang::Stmt>();
      if (auto *block = parent.get<clang::CompoundStmt>()) {
        auto outer = ctx.getParents(*block);
        if (outer.size() == 1)
          if (auto *selection = outer[0].get<clang::SwitchStmt>())
            return selection;
        return block;
      }
      if (auto *branch = parent.get<clang::IfStmt>())
        return child == branch->getThen() || child == branch->getElse()
                   ? child
                   : branch;
      if (auto *loop = parent.get<clang::ForStmt>())
        return child == loop->getBody() ? child : loop;
      if (auto *loop = parent.get<clang::WhileStmt>())
        return child == loop->getBody() ? child : loop;
      if (auto *loop = parent.get<clang::DoStmt>())
        return child == loop->getBody() ? child : loop;
      if (auto *selection = parent.get<clang::SwitchStmt>())
        return selection;
      node = parent;
    }
  }

  bool InitializerList(const clang::Expr *expr) {
    auto *list = clang::cast<clang::InitListExpr>(expr);
    if (auto *semantic = list->getSemanticForm())
      list = semantic;
    if (!expr->getType()->isScalarType() && !expr->getType()->isArrayType() &&
        !expr->getType()->isRecordType())
      return Fail(
          expr->getExprLoc(),
          "[C2TC-UNSUPPORTED] this initializer list is not implemented");
    ValueRepresentation value;
    if (!Value(expr->getType(), expr->getExprLoc(), value))
      return false;
    if (const auto *field = list->getInitializedFieldInUnion();
        field && !SupportsByteType(field->getType()))
      return Fail(list->getExprLoc(),
                  ("union member requires a byte representation: " +
                   field->getNameAsString() + " (" +
                   field->getType().getAsString() + ")")
                      .c_str());
    // 改成 nullptr 后，C 的 {0} 不再是目标编译器识别的整对象零初始化。
    // 将有省略成员的记录按语义初始化表补齐，完整原生初始化仍保留原文。
    const bool omitted_record_fields =
        expr->getType()->isRecordType() &&
        std::ranges::any_of(list->inits(), [](const auto *item) {
          return item && clang::isa<clang::ImplicitValueInitExpr>(item);
        });
    if (value == ValueRepresentation::OwnedRecord || IsCheckedHandle(value) ||
        omitted_record_fields)
      result_.expressions.initializers.push_back(list);
    return std::ranges::all_of(list->inits(), [&](const auto *item) {
      return !item || clang::isa<clang::ImplicitValueInitExpr>(item) ||
             Expression(item, true);
    });
  }

  bool Literal(const clang::CompoundLiteralExpr *literal) {
    if (literal->getType()->isRecordType() && OwnsField(literal->getType()))
      result_.expressions.owned_literals.push_back(literal);
    if (literal->getType()->isArrayType() || literal->getType()->isRecordType())
      return InitializerList(literal->getInitializer());
    auto *init =
        clang::dyn_cast<clang::InitListExpr>(literal->getInitializer());
    if (!init || !literal->getType()->isArithmeticType())
      return Fail(literal->getExprLoc(),
                  "[C2TC-UNSUPPORTED] only scalar compound literal values are "
                  "implemented");
    if (init->getNumInits() == 0 ||
        clang::isa<clang::ImplicitValueInitExpr>(init->getInit(0))) {
      result_.expressions.initializers.push_back(init);
      return true;
    }
    return Expression(init->getInit(0), true);
  }

  bool IsDirectLocalPointer(const clang::Expr *expr) const {
    auto *ref =
        clang::dyn_cast<clang::DeclRefExpr>(expr->IgnoreParenImpCasts());
    auto *var = ref ? clang::dyn_cast<clang::VarDecl>(ref->getDecl()) : nullptr;
    auto *found = result_.FindObject(var);
    return found && var->getType()->isPointerType() &&
           !var->getType().isVolatileQualified() &&
           found->storage == ObjectStorage::Direct;
  }

  bool IsManagedPointerField(const clang::MemberExpr *member) const {
    const clang::Expr *root = member;
    while (auto *step = clang::dyn_cast<clang::MemberExpr>(root)) {
      auto *field = clang::cast<clang::FieldDecl>(step->getMemberDecl());
      if (step->isArrow() || field->getParent()->isUnion())
        return false;
      root = step->getBase()->IgnoreParens();
    }
    auto *ref = clang::dyn_cast<clang::DeclRefExpr>(root);
    auto *decl =
        ref ? clang::dyn_cast<clang::VarDecl>(ref->getDecl()) : nullptr;
    auto *found = result_.FindObject(decl);
    return found && found->storage == ObjectStorage::Managed;
  }

  // Reuse a live pointer slot for an immediate access. Other expressions
  // produce an independent handle that the runtime or a scoped local consumes.
  bool PointerOperand(const clang::Expr *expr, AccessReceiver &receiver,
                      bool allow_static_slot = false) {
    auto *inner = expr->IgnoreParens();
    while (auto *cast = clang::dyn_cast<clang::ImplicitCastExpr>(inner)) {
      if (cast->getCastKind() != clang::CK_LValueToRValue &&
          cast->getCastKind() != clang::CK_NoOp)
        break;
      inner = cast->getSubExpr()->IgnoreParens();
    }
    if (auto *member = clang::dyn_cast<clang::MemberExpr>(inner);
        member && member->getType()->isPointerType() &&
        member->getBase()->isLValue() && CanUseNativePlace(member) &&
        !clang::cast<clang::FieldDecl>(member->getMemberDecl())
             ->getParent()
             ->isUnion()) {
      receiver = AccessReceiver::Local;
      return NativeProjection(member, false);
    }
    if (auto *sub = clang::dyn_cast<clang::ArraySubscriptExpr>(inner);
        sub && sub->getType()->isPointerType()) {
      auto *array = clang::dyn_cast<clang::DeclRefExpr>(
          sub->getBase()->IgnoreParenImpCasts());
      auto *decl =
          array ? clang::dyn_cast<clang::VarDecl>(array->getDecl()) : nullptr;
      auto *object = result_.FindObject(decl);
      if (object && decl->getType()->isConstantArrayType() &&
          object->storage == ObjectStorage::Direct) {
        receiver = AccessReceiver::Local;
        return Access(inner, inner, AccessKind::Borrow, true);
      }
    }
    auto *ref = clang::dyn_cast<clang::DeclRefExpr>(inner);
    auto *decl =
        ref ? clang::dyn_cast<clang::VarDecl>(ref->getDecl()) : nullptr;
    if (!decl || !decl->getType()->isPointerType() ||
        decl->getType().isVolatileQualified())
      return Expression(expr, true);
    if (allow_static_slot && globals_.count(decl->getCanonicalDecl())) {
      receiver = AccessReceiver::StaticSlot;
      StaticUse(ref);
      return Spelled(expr) && Spelled(ref);
    }
    auto *object = result_.FindObject(decl);
    if (!object)
      return Expression(expr, true);
    if (!Spelled(expr) || !Spelled(ref))
      return false;
    if (object->storage == ObjectStorage::Static && !allow_static_slot)
      return Expression(expr, true);
    object->uses.push_back(ref);
    receiver = object->storage == ObjectStorage::Static
                   ? AccessReceiver::StaticSlot
                   : object->storage == ObjectStorage::Managed
                         ? AccessReceiver::Slot
                         : AccessReceiver::Local;
    return true;
  }

  // Count getter accesses. The runtime populates the cache lazily.
  void StaticUse(const clang::Expr *expr) {
    if (!result_.function)
      return;
    auto *ref = clang::cast<clang::DeclRefExpr>(expr->IgnoreParenImpCasts());
    auto *decl = clang::cast<clang::VarDecl>(ref->getDecl());
    if (decl->isStaticLocal())
      return;
    global_uses_.push_back(ref);
    global_use_counts_[decl->getCanonicalDecl()] += in_loop_ ? 2 : 1;
  }

  bool TestPointer(const clang::Expr *operation, const clang::Expr *left,
                   const clang::Expr *right, bool negate) {
    PointerTest test{operation,
                     left,
                     right,
                     AccessReceiver::Temporary,
                     AccessReceiver::Temporary,
                     negate};
    if (left->getType()->isFunctionPointerType()) {
      if (!Expression(left, true) ||
          (right && !PointerOperand(right, test.right_receiver)))
        return false;
    } else if (!PointerOperand(left, test.left_receiver) ||
               (right && !PointerOperand(right, test.right_receiver)))
      return false;
    if (!right &&
        types_.lookup(left->getType()) == ValueRepresentation::CheckedPointer) {
      // Fold only the exact field read consumed by this null test. Casts,
      // union decoding and indexed projections keep their existing paths.
      auto found =
          std::ranges::find(result_.expressions.accesses, left->IgnoreParens(),
                            &AccessInfo::operation);
      if (found != result_.expressions.accesses.end() &&
          found->kind == AccessKind::Read &&
          found->ClassifyFieldAccess(types_) == FieldAccessKind::Read &&
          !found->place->getType().isVolatileQualified() &&
          !found->place->getType()->isAtomicType()) {
        found->kind = AccessKind::IsNull;
        test.field_is_null = true;
      }
    }
    result_.expressions.pointer_tests.push_back(test);
    return true;
  }

  static bool IsNullPointer(const clang::Expr *expr) {
    while (auto *cast =
               clang::dyn_cast<clang::CastExpr>(expr->IgnoreParens())) {
      if (cast->getCastKind() == clang::CK_NullToPointer)
        return true;
      if (cast->getCastKind() != clang::CK_NoOp &&
          cast->getCastKind() != clang::CK_BitCast)
        break;
      expr = cast->getSubExpr();
    }
    return false;
  }

  bool ComparePointers(const clang::BinaryOperator *expr) {
    auto *left = expr->getLHS();
    auto *right = expr->getRHS();
    if (rules_.IsNativePointer(left->getType()) ||
        rules_.IsNativePointer(right->getType()))
      return Expression(left, true) && Expression(right, true);
    const bool negate = expr->getOpcode() == clang::BO_NE;
    if (IsNullPointer(right))
      return TestPointer(expr, left, nullptr, negate);
    if (IsNullPointer(left))
      return TestPointer(expr, right, nullptr, negate);
    return TestPointer(expr, left, right, negate);
  }

  bool PointerBinary(const clang::BinaryOperator *expr) {
    if (expr->getLHS()->getType()->isFunctionPointerType() ||
        expr->getRHS()->getType()->isFunctionPointerType()) {
      if (!expr->isEqualityOp())
        return Fail(expr->getExprLoc(), "[C2TC-UNSUPPORTED] Cannot translate "
                                        "arithmetic on function pointers.");
      // For equality Clang may insert a void* -> function pointer cast.
      // Compare addresses without granting a sentinel permission to call.
      const auto *fn = expr->getLHS();
      const auto *other = expr->getRHS();
      auto erased = [](const clang::Expr *value) -> const clang::Expr * {
        const auto *cast = clang::dyn_cast<clang::ImplicitCastExpr>(value);
        if (cast && cast->getCastKind() == clang::CK_BitCast &&
            cast->getSubExpr()->getType()->isVoidPointerType())
          return cast->getSubExpr();
        return nullptr;
      };
      // SIG_ERR and SIG_IGN are integer sentinels. Compare their bits
      // without manufacturing a callable pointer from the integer.
      auto sentinel = [](const clang::Expr *value) -> const clang::Expr * {
        auto *cast = clang::dyn_cast<clang::CastExpr>(value->IgnoreParens());
        if (cast && cast->getCastKind() == clang::CK_IntegralToPointer)
          return cast->getSubExpr();
        return nullptr;
      };
      if (erased(fn) || sentinel(fn))
        std::swap(fn, other);
      if (const auto *integer = sentinel(other))
        return TestPointer(expr, fn, integer, expr->getOpcode() == clang::BO_NE);
      if (const auto *pointer = erased(other))
        return TestPointer(expr, fn, IsNullPointer(pointer) ? nullptr : pointer,
                           expr->getOpcode() == clang::BO_NE);
      return Expression(fn, true) && Expression(other, true);
    }
    if (expr->isEqualityOp())
      return ComparePointers(expr);
    const auto *lhs = expr->getLHS();
    const auto *rhs = expr->getRHS();
    const bool left_pointer = lhs->getType()->isPointerType();
    const bool right_pointer = rhs->getType()->isPointerType();
    if ((left_pointer && lhs->getType()->isVariablyModifiedType()) ||
        (right_pointer && rhs->getType()->isVariablyModifiedType()))
      return Fail(expr->getExprLoc(), "[C2TC-UNSUPPORTED] arithmetic on variable row pointers");
    PointerMath math{expr, AccessReceiver::Temporary, AccessReceiver::Temporary,
                     false};
    if (left_pointer && right_pointer) {
      if (expr->getOpcode() == clang::BO_Sub &&
          (lhs->getType()->isVoidPointerType() ||
           rhs->getType()->isVoidPointerType()))
        return Fail(expr->getExprLoc(),
                    "[C2TC-UNSUPPORTED] difference of erased pointers");
      if (expr->getOpcode() != clang::BO_Sub && !expr->isRelationalOp())
        return Fail(
            expr->getExprLoc(),
            "[C2TC-UNSUPPORTED] this pointer operation is not implemented");
      if (!PointerOperand(lhs, math.left) || !PointerOperand(rhs, math.right))
        return false;
    } else {
      if (!expr->isAdditiveOp())
        return Fail(
            expr->getExprLoc(),
            "[C2TC-UNSUPPORTED] this pointer operation is not implemented");
      auto *step = left_pointer ? rhs : lhs;
      auto *base = left_pointer ? lhs : rhs;
      auto &receiver = left_pointer ? math.left : math.right;
      if (!PointerOperand(base, receiver) || !Expression(step, true))
        return false;
      math.check_step =
          NeedsOffsetCheck(*step, expr->getOpcode() == clang::BO_Sub);
    }
    result_.expressions.pointer_math.push_back(math);
    return true;
  }

  // 宏内部的节点不能直接用其展开位置做局部编辑；完整宏来源处理留在后续阶段。
  bool Spelled(const clang::Stmt *stmt) {
    auto &ctx = rules_.context();
    return (HasDirectSpelling(stmt->getBeginLoc(), ctx.getSourceManager(),
                              ctx.getLangOpts()) &&
            HasDirectSpelling(stmt->getEndLoc(), ctx.getSourceManager(),
                              ctx.getLangOpts())) ||
           Fail(stmt->getBeginLoc(), "[C2TC-UNSUPPORTED] macro expansion "
                                     "analysis is not implemented");
  }

  bool StatementValue(const clang::StmtExpr *expr, bool result_used) {
    const auto *block = expr->getSubStmt();
    auto object_count = result_.objects.size();
    auto literal_count = result_.literal_slots.size();
    llvm::SaveAndRestore inside(in_statement_expression_, true);
    const auto *last = block->body_empty() ? nullptr : block->body_back();
    const auto *value = result_used && !expr->getType()->isVoidType()
                            ? clang::dyn_cast_or_null<clang::Expr>(last)
                            : nullptr;
    if (result_used && !expr->getType()->isVoidType() && !value)
      return Fail(expr->getExprLoc(),
                  "statement expression requires a final value");
    for (const auto *child : block->body())
      if (!(child == value ? Expression(value, true) : Statement(child)))
        return false;
    if (expr->getType()->isPointerType() ||
        types_.lookup(expr->getType()) == ValueRepresentation::OwnedRecord ||
        result_.literal_slots.size() != literal_count ||
        llvm::any_of(llvm::drop_begin(result_.objects, object_count),
                     [&](const auto &object) {
                       return object.OwnsStorage(
                           types_.lookup(object.decl->getType()));
                     }))
      result_.expressions.statement_expressions.push_back({expr, value});
    return true;
  }

  bool ExternalFunction(const clang::Expr &operation,
                        const clang::FunctionDecl &callee) {
    const bool user = IsUserDefinedDecl(&callee);
    auto contracts = rules_.BoundaryContracts();
    if (!contracts) {
      error_ = contracts.takeError();
      return false;
    }
    const auto *binding = (*contracts)->Find(callee.getName());
    const auto missing_rule =
        "[C2TC-UNSUPPORTED] No translation rule or native-call contract for " +
        callee.getNameAsString();
    // User declarations need an explicit contract, both for direct calls
    // and when taking the address of the checked wrapper.
    if (user && (!binding || callee.getDefinition()))
      return Fail(operation.getExprLoc(), missing_rule.c_str());
    std::string error;
    auto plan = protocols::PlanBoundary(callee, **contracts, error);
    if (!plan)
      return Fail(operation.getExprLoc(),
                  error.empty() ? missing_rule.c_str() : error.c_str());
    result_.expressions.boundary_uses.push_back(
        {&operation, &callee, std::move(plan->roles), *contracts});
    return true;
  }

  bool VaPayload(clang::QualType type, clang::SourceLocation loc) {
    if ((type->isRealFloatingType() || type->isPointerType() ||
         (type->isIntegerType() && !type->isBooleanType() &&
          rules_.context().getIntWidth(type) <= 64)) &&
        !IsVaCursorType(rules_.context(), type))
      return true;
    if (const auto *record = type->getAsRecordDecl();
        record && record->getDefinition() && record->getIdentifier() &&
        !record->getDeclContext()->isFunctionOrMethod())
      return true;
    return Fail(loc,
                "[C2TC-UNSUPPORTED] this variadic payload is not implemented");
  }

  bool CallArguments(const clang::CallExpr &call,
                     std::optional<unsigned> fixed_count = {},
                     bool mapped = false) {
    for (unsigned i = 0; i < call.getNumArgs(); ++i) {
      const auto *arg = call.getArg(i);
      if (mapped)
        arg = MappedExpression::Argument(arg);
      if ((fixed_count && i >= *fixed_count &&
           !VaPayload(arg->getType(), arg->getExprLoc())) ||
          !Expression(arg, true))
        return false;
      if (fixed_count && i >= *fixed_count && arg->getType()->isPointerType() &&
          !arg->getType()->isFunctionPointerType() &&
          !arg->getType()->isVoidPointerType() &&
          !rules_.IsNativePointer(arg->getType()))
        PointerValueConversion(arg->getType(), rules_.context().VoidPtrTy);
    }
    return true;
  }

  bool VariadicOperation(const clang::Expr *operation, VaOperationKind kind,
                         const clang::Expr *cursor, bool result_used,
                         const clang::Expr *source = nullptr) {
    cursor = cursor->IgnoreParenImpCasts();
    if (source)
      source = source->IgnoreParenImpCasts();
    if (kind == VaOperationKind::Arg &&
        !VaPayload(operation->getType(), operation->getExprLoc()))
      return false;
    if (kind == VaOperationKind::Arg && operation->getType()->isPointerType() &&
        !operation->getType()->isFunctionPointerType() &&
        !operation->getType()->isVoidPointerType() &&
        !rules_.IsNativePointer(operation->getType()))
      PointerValueConversion(rules_.context().VoidPtrTy, operation->getType());
    if (!IsVaCursorType(rules_.context(), cursor->getType()))
      return Fail(cursor->getExprLoc(),
                  "[C2TC-UNSUPPORTED] va_list operation requires a recognized "
                  "cursor");
    AccessInfo access{};
    if (!Access(operation, cursor,
                kind == VaOperationKind::Arg ? AccessKind::ReadWrite
                                             : AccessKind::Write,
                result_used, &access) ||
        (source && !Access(source, source, AccessKind::Read, true)))
      return false;
    if (kind == VaOperationKind::Start)
      result_.owns_varargs = true;
    result_.expressions.va_operations.push_back(
        {std::move(access), kind, source});
    return true;
  }

  // Honor the rule's checked deletion using the existing typed pointer.
  const clang::Expr *
  TypedFreeArgument(const clang::CallExpr &call,
                    const TranslationRule::ExprRule *rule) const {
    if (!rule || call.getNumArgs() != 1 ||
        call.getDirectCallee()->getName() != "free")
      return nullptr;
    if (!rule_call::MatchesUnaryCall<TranslationRule::TextFragment,
                                     TranslationRule::PlaceholderFragment>(
            rule, "cstdlib/cstdlib.th", "refcount_free"))
      return nullptr;
    const auto *cast = clang::dyn_cast<clang::ImplicitCastExpr>(
        call.getArg(0)->IgnoreParens());
    if (!cast || cast->getCastKind() != clang::CK_BitCast ||
        !cast->getType()->isVoidPointerType())
      return nullptr;
    auto *source = cast->getSubExpr();
    auto type = source->getType();
    if (!type->isPointerType() || type->isVoidPointerType() ||
        type->isFunctionPointerType() || rules_.Contains(type) ||
        rules_.context()
            .getBaseElementType(type->getPointeeType())
            ->isRecordType())
      return nullptr;
    return source;
  }

  std::vector<const clang::DeclRefExpr *>
  BorrowedRuleArguments(const clang::CallExpr &call,
                        const TranslationRule::ExprRule &rule) const {
    if (rule.borrowed_function.empty() || rule.is_unsafe_call ||
        !rule.canCallDirectly(call.getNumArgs()) ||
        rule.params.size() != call.getNumArgs())
      return {};
    // Every argument must be a side-effect-free read of a direct local slot.
    // Evaluating a different argument must not change the borrowed handle.
    std::vector<const clang::DeclRefExpr *> arguments;
    for (const auto *argument : call.arguments()) {
      const auto *expr = argument->IgnoreParens();
      while (auto *cast = clang::dyn_cast<clang::ImplicitCastExpr>(expr)) {
        if (cast->getCastKind() != clang::CK_LValueToRValue &&
            cast->getCastKind() != clang::CK_NoOp)
          return {};
        expr = cast->getSubExpr()->IgnoreParens();
      }
      if (!IsDirectLocalPointer(expr))
        return {};
      const auto *ref = clang::cast<clang::DeclRefExpr>(expr);
      auto type = ref->getType();
      if (type->isVoidPointerType() || type->isFunctionPointerType() ||
          rules_.Contains(type) || !argument->getType()->isPointerType() ||
          !rules_.context().hasSameUnqualifiedType(
              type->getPointeeType(), argument->getType()->getPointeeType()) ||
          !rule.params[arguments.size()].is_refcount_pointer)
        return {};
      arguments.push_back(ref);
    }
    return arguments;
  }

  bool Call(const clang::CallExpr &call, ValueRepresentation value,
            bool result_used) {
    if (IsBuiltinVaStart(&call))
      return VariadicOperation(&call, VaOperationKind::Start, call.getArg(0),
                               result_used);
    if (IsBuiltinVaCopy(&call))
      return VariadicOperation(&call, VaOperationKind::Copy, call.getArg(0),
                               result_used, call.getArg(1));
    if (IsBuiltinVaEnd(&call))
      return VariadicOperation(&call, VaOperationKind::End, call.getArg(0),
                               result_used);
    const auto *callee = call.getDirectCallee();
    if (!callee) {
      const auto *target = call.getCallee();
      auto *dereference =
          clang::dyn_cast<clang::UnaryOperator>(target->IgnoreParenImpCasts());
      if (dereference && dereference->getOpcode() == clang::UO_Deref &&
          dereference->getType()->isFunctionType())
        target = dereference->getSubExpr();
      if (!target->getType()->isFunctionPointerType())
        return Fail(call.getExprLoc(),
                    "indirect call requires a function pointer");
      std::optional<unsigned> fixed;
      const auto *type = target->getType()
                             ->getPointeeType()
                             ->getAs<clang::FunctionProtoType>();
      if (!type)
        return Fail(call.getExprLoc(),
                    "[C2TC-UNSUPPORTED] expected a function pointer prototype");
      if (type->isVariadic())
        fixed = type->getNumParams();
      result_.expressions.function_calls.push_back(
          {&call, target, true, fixed, result_used});
      return Expression(target, true) && CallArguments(call, fixed);
    }
    if (callee->getBuiltinID() == clang::Builtin::BI__builtin_fpclassify) {
      const auto &ctx = rules_.context();
      // The builtin evaluates result operands in its classification branches.
      // Its mapped function can take these operands eagerly when they are ICEs.
      auto results = llvm::ArrayRef(call.getArgs(), 5);
      if (llvm::any_of(results, [&](const auto *arg) {
            return !arg->isIntegerConstantExpr(ctx);
          }))
        return Fail(call.getExprLoc(),
                    "fpclassify result arguments must be integer constants");
      clang::Expr::EvalResult folded;
      if (call.isIntegerConstantExpr(ctx) && call.EvaluateAsInt(folded, ctx)) {
        result_.expressions.constants.push_back(&call);
        return true;
      }
    }
    if (callee->getBuiltinID() == clang::Builtin::BI__builtin_constant_p) {
      // The query does not evaluate its operand. Fold it before rewriting
      // the operand's source types and expressions.
      result_.expressions.constants.push_back(&call);
      return true;
    }
    if (auto format = protocols::FindNativeFormat(*callee)) {
      const unsigned cursor = format->format_index + 1;
      if (format->managed_cursor &&
          (call.getNumArgs() != cursor + 1 ||
           !IsVaCursorType(rules_.context(), call.getArg(cursor)->getType())))
        return Fail(call.getExprLoc(),
                    "[C2TC-INTERNAL] Selected format rule requires a managed "
                    "va_list argument.");
      result_.expressions.format_calls.push_back({&call, *format, result_used});
      return CallArguments(call);
    }
    std::optional<unsigned> fixed;
    if (auto *rule = rules_.GetExprRule(&call)) {
      if (rule->usesVaArgs())
        fixed = rule->params.size();
      if ((fixed && (!callee->isVariadic() || call.getNumArgs() < *fixed)) ||
          (!fixed && !rules_.IsLibcPassthrough(&call) &&
           rule->params.size() != call.getNumArgs()))
        return Fail(call.getExprLoc(),
                    ("[C2TC-INTERNAL] Translation rule for '" +
                     callee->getNameAsString() +
                     "' does not match the call arguments.")
                        .c_str());
      if (const auto *arrays = boxed_.BorrowedArrays(&call)) {
        if (!Spelled(call.getCallee()))
          return false;
        if (result_used && rule->array_borrow->discard_result)
          return Fail(call.getExprLoc(),
                      "array borrow would discard a used result");
        for (unsigned i = 0; i < arrays->size(); ++i) {
          const auto *arg = call.getArg(i);
          const auto *array = (*arrays)[i];
          if (!array) {
            if (!Expression(arg, true))
              return false;
            continue;
          }
          if (!CanUseNativeArray(array))
            return Fail(arg->getExprLoc(),
                        "rule borrow requires native array storage");
          const bool write = rule->array_borrow->params[i] ==
                             TranslationRule::ArrayArgument::Write;
          if (!Spelled(arg) || !NativeProjection(array, write))
            return false;
        }
        result_.expressions.mapped.push_back({.operation = &call,
                                              .rule = rule,
                                              .result_used = result_used,
                                              .array_arguments = *arrays});
        return true;
      }
      // Never expose sigaction's native callback union as writable bytes.
      // A whole-object zero fill can use the typed zero initializer instead.
      if (!result_used && call.getNumArgs() == 3 &&
          callee->getName() == "memset" && rule->include == "cstring/cstring.th") {
        const auto *dst = call.getArg(0)->IgnoreParenImpCasts();
        const auto *address = clang::dyn_cast<clang::UnaryOperator>(dst);
        if (address && address->getOpcode() == clang::UO_AddrOf) {
          auto type = address->getSubExpr()->getType();
          auto &ctx = rules_.context();
          const auto *record = rules_.GetNativeRecordRule(type);
          auto fill = call.getArg(1)->getIntegerConstantExpr(ctx);
          auto size = call.getArg(2)->getIntegerConstantExpr(ctx);
          if (record && record->native_record == "sigaction" &&
              !type.hasQualifiers() && fill && *fill == 0 && size &&
              *size == ctx.getTypeSizeInChars(type).getQuantity()) {
            result_.expressions.mapped.push_back({.operation = &call,
                                                  .rule = rule,
                                                  .result_used = false,
                                                  .zero_destination = dst});
            return Spelled(call.getCallee()) && Expression(dst, true);
          }
        }
      }
      auto *typed_free = TypedFreeArgument(call, rule);
      auto borrowed = BorrowedRuleArguments(call, *rule);
      if (!borrowed.empty()) {
        if (!Spelled(call.getCallee()))
          return false;
        for (unsigned i = 0; i < borrowed.size(); ++i) {
          AccessReceiver receiver = AccessReceiver::Temporary;
          if (!PointerOperand(call.getArg(i), receiver))
            return false;
        }
        result_.expressions.mapped.push_back(
            {&call, rule, result_used, nullptr, nullptr, std::move(borrowed)});
        return true;
      }
      result_.expressions.mapped.push_back(
          {&call, rule, result_used, typed_free});
      if (typed_free)
        return Spelled(call.getCallee()) && Expression(typed_free, true);
      // On glibc SIG_IGN expands to ((__sighandler_t)1). Leave just that
      // literal in the native signal call. It is not a callable address.
      if (callee->getName() == "signal" && call.getNumArgs() == 2 &&
          rules_.context().getSourceManager().isInSystemHeader(
              callee->getLocation())) {
        const auto *cast = clang::dyn_cast<clang::CastExpr>(
            call.getArg(1)->IgnoreParenImpCasts());
        if (cast && cast->getCastKind() == clang::CK_IntegralToPointer &&
            cast->getType()->isFunctionPointerType())
          if (const auto *literal = clang::dyn_cast<clang::IntegerLiteral>(
                  cast->getSubExpr()->IgnoreParens());
              literal && literal->getValue() == 1)
            return Spelled(call.getCallee()) && Expression(call.getArg(0), true);
      }
      return Spelled(call.getCallee()) && CallArguments(call, fixed, true);
    } else {
      // As in Converter::ConvertCallExpr, mapped calls use the rule's
      // parameters; custom-typechecked builtins need not have a C prototype.
      if (!callee->hasPrototype() &&
          (callee->getNumParams() != 0 || call.getNumArgs() != 0 ||
           !callee->getDefinition()))
        return Fail(call.getExprLoc(),
                    ("[C2TC-UNSUPPORTED] expected a function prototype: " +
                     callee->getNameAsString())
                        .c_str());
      const auto &sm = rules_.context().getSourceManager();
      const auto *definition = callee->getDefinition();
      const bool local =
          result_.function && definition &&
          !UnsupportedFunctionAttribute(*callee) &&
          sm.isWrittenInSameFile(definition->getLocation(),
                                 result_.function->getLocation());
      if (callee->isVariadic()) {
        if (!local)
          return Fail(call.getExprLoc(),
                      ("[C2TC-UNSUPPORTED] external variadic call requires a "
                       "translation rule: " +
                       callee->getNameAsString())
                          .c_str());
        fixed = callee->getNumParams();
        result_.expressions.function_calls.push_back(
            {&call, call.getCallee(), false, fixed, result_used});
      }
      if (!local && !ExternalFunction(*call.getCallee(), *callee))
        return false;
      if (!result_used &&
          (IsCheckedHandle(value) || value == ValueRepresentation::OwnedRecord))
        result_.expressions.discarded.push_back({&call, true});
    }
    return Spelled(call.getCallee()) && CallArguments(call, fixed);
  }

  bool FunctionReference(const clang::Expr *operation,
                         const clang::Expr *expr) {
    const auto *source = expr->IgnoreParens();
    if (auto *deref = clang::dyn_cast<clang::UnaryOperator>(source);
        deref && deref->getOpcode() == clang::UO_Deref) {
      result_.expressions.function_values.push_back(
          {operation, deref->getSubExpr()});
      return Expression(deref->getSubExpr(), true);
    }
    auto *ref = clang::dyn_cast<clang::DeclRefExpr>(source);
    auto *fn =
        ref ? clang::dyn_cast<clang::FunctionDecl>(ref->getDecl()) : nullptr;
    auto *definition = fn ? fn->getDefinition() : nullptr;
    if (fn && !IsUserDefinedDecl(fn))
      return ExternalFunctionReference(operation, fn);
    if (fn && !definition)
      return ExternalFunction(*operation, *fn);
    if (!definition || !rules_.context().getSourceManager().isWrittenInSameFile(
                           definition->getLocation(), expr->getExprLoc()))
      return Fail(expr->getExprLoc(), "[C2TC-UNSUPPORTED] function value "
                                      "requires a definition in this input");
    return Spelled(expr);
  }

  bool ExternalFunctionReference(const clang::Expr *operation,
                                 const clang::FunctionDecl *fn) {
    // These existing Safe wrappers have an addressable native variadic ABI.
    if (auto format = protocols::FindNativeFormat(*fn);
        format && !format->managed_cursor) {
      auto wrapper =
          llvm::StringSwitch<llvm::StringRef>(format->wrapper)
              .Case("safe_printf", "c2tc_native_printf")
              .Case("c2tc_native_fprintf_direct", "c2tc_native_fprintf")
              .Case("c2tc_native_snprintf", format->wrapper)
              .Default({});
      if (!wrapper.empty()) {
        result_.expressions.function_values.push_back(
            {operation, nullptr, wrapper, format->format_index});
        return true;
      }
    }
    if (rules_.HasExprRule(fn)) {
      const auto *proto = fn->getType()->getAs<clang::FunctionProtoType>();
      if (proto) {
        auto *rule =
            rules_.GetExprRule(rule_call::MakePrototypeCall(*fn, *proto));
        if (rule && !rule->body.empty() && !rule->multi_statement &&
            !rule->is_unsafe_call &&
            (proto->isVariadic() || !rule->usesVaArgs()) &&
            rule->params.size() == proto->getNumParams()) {
          for (unsigned i = 0; i < proto->getNumParams(); ++i)
            if (rule->params[i].is_unsafe_pointer &&
                !proto->getParamType(i)->isFunctionPointerType() &&
                !rules_.IsNativePointer(proto->getParamType(i)))
              return Fail(operation->getExprLoc(),
                          "[C2TC-UNSUPPORTED] native pointer argument requires "
                          "a boundary contract");
          result_.expressions.mapped.push_back(
              {operation, rule, true, nullptr, fn});
          return true;
        }
      }
    }
    return ExternalFunction(*operation, *fn);
  }

  // 沿原 AST 分析表达式；result_used 只描述外层是否使用结果，不携带输出状态。
  std::optional<CTypeTest> GlibcCTypeTest(const clang::Expr *expr) const {
    const auto *op = clang::dyn_cast<clang::BinaryOperator>(expr);
    if (!op || op->getOpcode() != clang::BO_And)
      return std::nullopt;
    const auto *entry = clang::dyn_cast<clang::ArraySubscriptExpr>(
        op->getLHS()->IgnoreParenImpCasts());
    const auto *flag =
        clang::dyn_cast<clang::DeclRefExpr>(op->getRHS()->IgnoreParenCasts());
    if (!entry || !flag)
      return std::nullopt;
    const auto *mask =
        clang::dyn_cast<clang::EnumConstantDecl>(flag->getDecl());
    const auto *table = clang::dyn_cast<clang::UnaryOperator>(
        entry->getBase()->IgnoreParenImpCasts());
    if (!mask || !std::string_view(mask->getName()).starts_with("_IS") ||
        !table || table->getOpcode() != clang::UO_Deref)
      return std::nullopt;
    const auto *call = clang::dyn_cast<clang::CallExpr>(
        table->getSubExpr()->IgnoreParenImpCasts());
    const auto *function = call ? call->getDirectCallee() : nullptr;
    const auto &sm = rules_.context().getSourceManager();
    if (!function || call->getNumArgs() != 0 ||
        function->getName() != "__ctype_b_loc" ||
        !sm.isInSystemHeader(function->getLocation()) ||
        !sm.isInSystemHeader(mask->getLocation()))
      return std::nullopt;
    return CTypeTest{
        expr, entry->getIdx(),
        static_cast<unsigned>(mask->getInitVal().getLimitedValue())};
  }

  bool FgetsReaderCast(const clang::CastExpr &cast) const {
    const auto *ref = clang::dyn_cast<clang::DeclRefExpr>(
        cast.getSubExpr()->IgnoreParenImpCasts());
    const auto *function =
        ref ? clang::dyn_cast<clang::FunctionDecl>(ref->getDecl()) : nullptr;
    if (!function || function->getName() != "fgets" ||
        !rules_.context().getSourceManager().isInSystemHeader(
            function->getLocation()))
      return false;
    const auto *from = function->getType()->getAs<clang::FunctionProtoType>();
    const auto *to =
        cast.getType()->getPointeeType()->getAs<clang::FunctionProtoType>();
    if (!from || !to || from->isVariadic() || to->isVariadic() ||
        from->getNumParams() != 3 || to->getNumParams() != 3 ||
        from->getCallConv() != to->getCallConv() ||
        !to->getParamType(2)->isVoidPointerType())
      return false;
    auto &ctx = rules_.context();
    return ctx.hasSameType(from->getReturnType(), to->getReturnType()) &&
           ctx.hasSameUnqualifiedType(from->getParamType(0),
                                      to->getParamType(0)) &&
           ctx.hasSameUnqualifiedType(from->getParamType(1),
                                      to->getParamType(1));
  }

  bool Expression(const clang::Expr *expr, bool result_used) {
    if (!expr)
      return true;
    if (!Spelled(expr))
      return false;
    ValueRepresentation value;
    if (!Value(expr->getType(), expr->getExprLoc(), value))
      return false;
    if (auto *paren = clang::dyn_cast<clang::ParenExpr>(expr))
      return Expression(paren->getSubExpr(), result_used);
    if (auto *cleanups = clang::dyn_cast<clang::ExprWithCleanups>(expr))
      return Expression(cleanups->getSubExpr(), result_used);
    if (auto *temporary =
            clang::dyn_cast<clang::MaterializeTemporaryExpr>(expr))
      return Expression(temporary->getSubExpr(), result_used);
    if (auto *call = clang::dyn_cast<clang::CallExpr>(expr))
      return Call(*call, value, result_used);
    // The glibc ctype macros expand to a masked read from a thread-local table.
    if (auto test = GlibcCTypeTest(expr)) {
      if (!Expression(test->index, true))
        return false;
      result_.expressions.ctype_tests.push_back(*test);
      return true;
    }
    // A rule for a global value (e.g. stdout) replaces the read, not an
    // enclosing conversion such as FILE * to void *.
    if (auto *ref =
            clang::dyn_cast<clang::DeclRefExpr>(expr->IgnoreParenLValueCasts());
        ref && !clang::isa<clang::FunctionDecl>(ref->getDecl())) {
      if (auto *rule = rules_.GetExprRule(expr)) {
        if (rule->returns_place)
          return Access(expr, ref, AccessKind::Read, result_used);
        if (!rule->params.empty() || rule->usesVaArgs())
          return Fail(expr->getExprLoc(),
                      "value does not match rule arguments");
        result_.expressions.mapped.push_back({expr, rule, result_used});
        return true;
      }
    }
    if (!clang::isa<clang::CastExpr>(expr) &&
        expr == expr->IgnoreParenImpCasts() && rules_.Contains(expr))
      return Fail(
          expr->getExprLoc(),
          "[C2TC-UNSUPPORTED] mapped expression shape is not implemented");
    if (!result_used &&
        (IsCheckedHandle(value) || value == ValueRepresentation::OwnedRecord)) {
      auto *binary = clang::dyn_cast<clang::BinaryOperator>(expr);
      auto *unary = clang::dyn_cast<clang::UnaryOperator>(expr);
      if ((!binary || (!binary->isAssignmentOp() &&
                       binary->getOpcode() != clang::BO_Comma)) &&
          (!unary || !unary->isIncrementDecrementOp())) {
        AccessReceiver receiver = AccessReceiver::Temporary;
        if (!(expr->getType()->isPointerType() ? PointerOperand(expr, receiver)
                                               : Expression(expr, true)))
          return false;
        result_.expressions.discarded.push_back(
            {expr, receiver == AccessReceiver::Temporary});
        return true;
      }
    }
    if (auto *constant = clang::dyn_cast<clang::ConstantExpr>(expr))
      return Expression(constant->getSubExpr(), result_used);
    if (auto *argument = clang::dyn_cast<clang::VAArgExpr>(expr))
      return VariadicOperation(argument, VaOperationKind::Arg,
                               argument->getSubExpr(), result_used);
    if (auto *block = clang::dyn_cast<clang::StmtExpr>(expr))
      return StatementValue(block, result_used);
    if (auto *literal = clang::dyn_cast<clang::CompoundLiteralExpr>(expr))
      return Literal(literal);
    if (clang::isa<clang::InitListExpr>(expr))
      return InitializerList(expr);
    if (clang::isa<clang::ArraySubscriptExpr, clang::MemberExpr>(expr))
      return Access(expr, expr, AccessKind::Read, result_used);
    if (auto *selected = clang::dyn_cast<clang::GenericSelectionExpr>(expr)) {
      result_.expressions.selections.push_back(selected);
      return Expression(selected->getResultExpr(), result_used);
    }
    if (auto *trait = clang::dyn_cast<clang::UnaryExprOrTypeTraitExpr>(expr)) {
      if (trait->getKind() == clang::UETT_SizeOf &&
          trait->getTypeOfArgument()->isVariableArrayType()) {
        if (!trait->isArgumentType()) {
          auto *deref = clang::dyn_cast<clang::UnaryOperator>(
              trait->getArgumentExpr()->IgnoreParens());
          if (deref && deref->getOpcode() == clang::UO_Deref) {
            auto *ref = clang::dyn_cast<clang::DeclRefExpr>(
                deref->getSubExpr()->IgnoreParenImpCasts());
            auto *pointer = ref ? clang::dyn_cast<clang::VarDecl>(ref->getDecl()) : nullptr;
            if (pointer && result_.FindObject(pointer) &&
                pointer->getType()->isPointerType()) {
              result_.expressions.variable_array_sizes.push_back(
                  {trait, false, pointer});
              return true;
            }
          }
        }
        const auto *reference =
            trait->isArgumentType()
                ? nullptr
                : clang::dyn_cast<clang::DeclRefExpr>(
                      trait->getArgumentExpr()->IgnoreParens());
        const auto *array =
            reference ? clang::dyn_cast<clang::VarDecl>(reference->getDecl())
                      : nullptr;
        const auto *found = result_.FindObject(array);
        if (!found)
          return Fail(trait->getExprLoc(),
                      "[C2TC-UNSUPPORTED] sizeof a variable-length array "
                      "requires its local object");
        result_.expressions.variable_array_sizes.push_back(
            {trait, found->storage == ObjectStorage::Managed});
        return true;
      }
      ValueRepresentation ignored;
      if (!Value(trait->getTypeOfArgument(), trait->getExprLoc(), ignored))
        return false;
      result_.expressions.constants.push_back(trait);
      return true;
    }
    if (clang::isa<clang::OffsetOfExpr, clang::SourceLocExpr,
                   clang::PredefinedExpr>(expr)) {
      result_.expressions.constants.push_back(expr);
      return true;
    }
    if (auto *cast = clang::dyn_cast<clang::CastExpr>(expr)) {
      auto *operand = cast->getSubExpr();
      if (IsCheckedHandle(value) && cast->getCastKind() == clang::CK_NoOp) {
        const auto from = operand->getType()->getPointeeType();
        const auto to = cast->getType()->getPointeeType();
        if (!from.isNull() && !to.isNull() &&
            from.isVolatileQualified() != to.isVolatileQualified())
          return Fail(cast->getExprLoc(),
                      "[C2TC-UNSUPPORTED] Cannot add or remove volatile from "
                      "the pointed-to type.");
      }
      switch (cast->getCastKind()) {
      case clang::CK_FunctionToPointerDecay:
        return FunctionReference(cast, operand);
      case clang::CK_ArrayToPointerDecay:
        return Access(cast, operand,
                      value == ValueRepresentation::VaList ? AccessKind::Read
                                                           : AccessKind::Decay,
                      result_used);
      case clang::CK_LValueToRValue:
        return Access(cast, operand, AccessKind::Read, result_used);
      case clang::CK_BitCast: {
        if (value == ValueRepresentation::FunctionPointer &&
            IsNullPointer(cast)) {
          result_.expressions.conversions.push_back({cast});
          return true;
        }
        auto from = operand->getType();
        auto to = expr->getType();
        if ((from->isFunctionPointerType() && to->isVoidPointerType()) ||
            (from->isVoidPointerType() && to->isFunctionPointerType())) {
          result_.expressions.conversions.push_back({cast});
          return Expression(operand, true);
        }
        if (from->isFunctionPointerType() && to->isFunctionPointerType()) {
          if (FgetsReaderCast(*cast)) {
            result_.expressions.conversions.push_back(
                {.operation = cast, .fgets_reader = true});
            return true;
          }
          auto &ctx = rules_.context();
          const auto *function =
              from->getPointeeType()->getAs<clang::FunctionType>();
          const auto *target =
              to->getPointeeType()->getAs<clang::FunctionType>();
          // Dropping noreturn or noescape keeps the callable value and ABI.
          // Preserve any guarantees still present in the destination type.
          const auto *adjusted = ctx.adjustFunctionType(
              function, function->getExtInfo().withNoReturn(
                            function->getExtInfo().getNoReturn() &&
                            target->getExtInfo().getNoReturn()));
          clang::QualType signature(adjusted, 0);
          const auto *source_proto =
              clang::dyn_cast<clang::FunctionProtoType>(adjusted);
          const auto *target_proto =
              clang::dyn_cast<clang::FunctionProtoType>(target);
          // A pre-C23 f() definition with no parameters is emitted as
          // f(void). Only accept that exact signature for a direct reference.
          if (!source_proto && target_proto && !target_proto->isVariadic() &&
              target_proto->getNumParams() == 0 &&
              clang::isa<clang::ImplicitCastExpr>(cast) &&
              adjusted->getExtInfo() == target_proto->getExtInfo() &&
              ctx.hasSameType(adjusted->getReturnType(),
                              target_proto->getReturnType())) {
            const auto *ref = clang::dyn_cast<clang::DeclRefExpr>(
                operand->IgnoreParenImpCasts());
            const auto *fn = ref ? clang::dyn_cast<clang::FunctionDecl>(
                                       ref->getDecl())
                                 : nullptr;
            if (fn && fn->getDefinition() &&
                fn->getDefinition()->getNumParams() == 0)
              return FunctionReference(cast, ref);
          }
          if (source_proto && target_proto &&
              source_proto->hasExtParameterInfos() &&
              source_proto->getNumParams() == target_proto->getNumParams()) {
            llvm::SmallVector<clang::FunctionType::ExtParameterInfo, 4>
                parameters;
            for (unsigned i = 0; i < source_proto->getNumParams(); ++i) {
              const auto source_info = source_proto->getExtParameterInfo(i);
              const auto target_info = target_proto->getExtParameterInfo(i);
              parameters.push_back(source_info.withIsNoEscape(
                  source_info.isNoEscape() && target_info.isNoEscape()));
            }
            auto info = source_proto->getExtProtoInfo();
            info.ExtParameterInfos =
                llvm::any_of(
                    parameters,
                    [](auto param) { return param.getOpaqueValue() != 0; })
                    ? parameters.data()
                    : nullptr;
            signature =
                ctx.getFunctionType(source_proto->getReturnType(),
                                    source_proto->getParamTypes(), info);
          }
          if (ctx.hasSameType(signature, to->getPointeeType())) {
            result_.expressions.function_values.push_back({cast, operand});
            return Expression(operand, result_used);
          }
        }
        if (from->isPointerType() && to->isPointerType()) {
          // Clang adjusts a parameter's variable bound to [*] in its
          // function type. Passing the same element view keeps its storage.
          auto &ctx = rules_.context();
          auto *a = ctx.getAsVariableArrayType(from->getPointeeType());
          auto *b = ctx.getAsVariableArrayType(to->getPointeeType());
          if (a && b && clang::isa<clang::ImplicitCastExpr>(cast) &&
              ctx.hasSameType(a->getElementType(), b->getElementType()))
            return Expression(operand, result_used);
          bool from_bytes = SupportsByteType(from->getPointeeType());
          bool to_bytes = SupportsByteType(to->getPointeeType());
          bool erasure =
              (from->isVoidPointerType() || to->isVoidPointerType()) &&
              !from->isFunctionPointerType() && !to->isFunctionPointerType();
          const bool slots = !erasure && SupportsPointerSlots(from, to);
          if ((from_bytes && to_bytes) || erasure || slots) {
            PointerConversionSupport(from, to);
            AccessReceiver receiver = AccessReceiver::Temporary;
            if (!PointerOperand(operand, receiver, true))
              return false;
            result_.expressions.conversions.push_back(
                {cast, receiver, from_bytes, to_bytes});
            return true;
          }
        }
        return Fail(cast->getExprLoc(),
                    ("[C2TC-UNSUPPORTED] Cannot translate checked pointer "
                     "reinterpretation from " +
                     from.getAsString() + " to " + to.getAsString())
                        .c_str());
      }
      case clang::CK_PointerToBoolean:
        if (!rules_.IsNativePointer(operand->getType()))
          return TestPointer(cast, operand, nullptr, true);
        break;
      case clang::CK_PointerToIntegral:
      case clang::CK_IntegralToPointer: {
        const bool expose = cast->getCastKind() == clang::CK_PointerToIntegral;
        auto pointer = expose ? operand->getType() : cast->getType();
        if (expose && pointer->isFunctionPointerType()) {
          result_.expressions.conversions.push_back({cast});
          return Expression(operand, true);
        }
        if (pointer->isFunctionPointerType() || rules_.IsNativePointer(pointer))
          return Fail(cast->getExprLoc(),
                      "[C2TC-UNSUPPORTED] native/function pointer integer "
                      "conversion requires a boundary contract");
        auto erased = rules_.context().VoidPtrTy;
        PointerConversionSupport(expose ? pointer : erased,
                                 expose ? erased : pointer);
        AccessReceiver receiver = AccessReceiver::Temporary;
        if (expose ? !PointerOperand(operand, receiver, true)
                   : !Expression(operand, true))
          return false;
        bool bytes = SupportsByteType(pointer->getPointeeType());
        result_.expressions.conversions.push_back(
            {cast, receiver, expose && bytes, !expose && bytes});
        return true;
      }
      case clang::CK_ToVoid:
        return Expression(operand, false);
      case clang::CK_AtomicToNonAtomic:
      case clang::CK_NonAtomicToAtomic:
      case clang::CK_FloatingRealToComplex:
      case clang::CK_FloatingComplexToReal:
      case clang::CK_FloatingComplexToBoolean:
      case clang::CK_FloatingComplexCast:
        return Expression(operand, result_used);
      case clang::CK_NoOp:
      case clang::CK_NullToPointer:
        if (IsCheckedHandle(value) ||
            (cast->getCastKind() == clang::CK_NullToPointer &&
             (value == ValueRepresentation::FunctionPointer ||
              rules_.IsNativePointer(cast->getType()))))
          result_.expressions.conversions.push_back({cast});
        break;
      case clang::CK_IntegralCast:
      case clang::CK_IntegralToFloating:
      case clang::CK_FloatingToIntegral:
      case clang::CK_FloatingCast:
      case clang::CK_IntegralToBoolean:
      case clang::CK_FloatingToBoolean:
        if (NeedsScalarCast(*cast))
          result_.expressions.conversions.push_back({cast});
        return Expression(operand, true);
      default:
        return Fail(cast->getExprLoc(),
                    "[C2TC-UNSUPPORTED] Cannot translate this conversion.");
      }
      return Expression(operand, result_used);
    }
    if (auto *binary = clang::dyn_cast<clang::BinaryOperator>(expr)) {
      auto *lhs = binary->getLHS(), *rhs = binary->getRHS();
      if (binary->isAssignmentOp()) {
        return Access(binary, lhs,
                      binary->isCompoundAssignmentOp() ? AccessKind::ReadWrite
                                                       : AccessKind::Write,
                      result_used) &&
               Expression(rhs, true);
      }
      if (binary->getOpcode() == clang::BO_Comma) {
        if (result_used && (IsCheckedHandle(value) ||
                            value == ValueRepresentation::OwnedRecord))
          result_.expressions.comma_values.push_back(binary);
        return Expression(lhs, false) && Expression(rhs, result_used);
      }
      if (binary->isLogicalOp())
        return Condition(lhs) && Condition(rhs);
      if (lhs->getType()->isPointerType() || rhs->getType()->isPointerType())
        return PointerBinary(binary);
      return Expression(lhs, true) && Expression(rhs, true);
    }
    if (auto *unary = clang::dyn_cast<clang::UnaryOperator>(expr)) {
      auto *operand = unary->getSubExpr();
      if (unary->isIncrementDecrementOp())
        return Access(unary, operand, AccessKind::ReadWrite, result_used);
      switch (unary->getOpcode()) {
      case clang::UO_AddrOf:
        return operand->getType()->isFunctionType()
                   ? FunctionReference(unary, operand)
                   : Access(unary, operand, AccessKind::Address, result_used);
      case clang::UO_Deref:
        return Access(unary, unary, AccessKind::Read, result_used);
      case clang::UO_Extension:
        return Expression(operand, result_used);
      case clang::UO_Plus:
      case clang::UO_Minus:
      case clang::UO_Not:
        return Expression(operand, true);
      case clang::UO_LNot:
        if (operand->getType()->isPointerType())
          return TestPointer(unary, operand, nullptr, false);
        return Condition(operand);
      default:
        return Fail(
            expr->getExprLoc(),
            "[C2TC-UNSUPPORTED] Cannot translate this unary operation.");
      }
    }
    if (auto *conditional = clang::dyn_cast<clang::ConditionalOperator>(expr)) {
      // Both arms of a value-producing conditional keep their source type,
      // including when a surrounding comma discards the selected value.
      const bool value_arm =
          result_used || !conditional->getType()->isVoidType();
      return Condition(conditional->getCond()) &&
             Expression(conditional->getTrueExpr(), value_arm) &&
             Expression(conditional->getFalseExpr(), value_arm);
    }
    if (auto *ref = clang::dyn_cast<clang::DeclRefExpr>(expr)) {
      if (auto *enumerator =
              clang::dyn_cast<clang::EnumConstantDecl>(ref->getDecl())) {
        auto *enumeration =
            clang::cast<clang::EnumDecl>(enumerator->getDeclContext());
        if (!enumeration->isFixed() &&
            !rules_.context().hasSameType(ref->getType(),
                                          enumeration->getIntegerType()))
          result_.expressions.constants.push_back(ref);
        return true;
      }
      return Access(expr, expr, AccessKind::Read, result_used);
    }
    return clang::isa<clang::IntegerLiteral, clang::FloatingLiteral,
                      clang::ImaginaryLiteral, clang::CharacterLiteral,
                      clang::StringLiteral>(expr) ||
           Fail(expr->getExprLoc(),
                "[C2TC-UNSUPPORTED] Cannot translate this kind of expression.");
  }

  bool Condition(const clang::Expr *expr) {
    if (expr && expr->getType()->isPointerType() &&
        !rules_.IsNativePointer(expr->getType()))
      return TestPointer(expr, expr, nullptr, true);
    return Expression(expr, true);
  }

  // 只登记 switch 顶层需要提升的声明。
  bool Switch(const clang::SwitchStmt *selection) {
    const auto *body = selection->getBody();
    auto record = [&](const clang::Stmt *child) {
      while (true) {
        if (const auto *label = clang::dyn_cast<clang::LabelStmt>(child))
          child = label->getSubStmt();
        else if (const auto *label = clang::dyn_cast<clang::SwitchCase>(child))
          child = label->getSubStmt();
        else
          break;
      }
      if (const auto *decls = clang::dyn_cast<clang::DeclStmt>(child)) {
        if (!std::ranges::all_of(decls->decls(), [](auto *decl) {
              return clang::isa<clang::VarDecl>(decl);
            }))
          return Fail(
              decls->getBeginLoc(),
              "[C2TC-UNSUPPORTED] switch storage includes a type declaration");
        switch_declarations_.try_emplace(decls, selection);
      }
      return true;
    };
    const auto *block = clang::dyn_cast<clang::CompoundStmt>(body);
    if (!(block ? std::ranges::all_of(block->body(), record) : record(body)))
      return false;
    result_.switches.push_back(selection);
    return Expression(selection->getCond(), true) && Statement(body);
  }

  // 只遍历控制流内部需要分析的部分，不把循环、分支另建一份 IR。
  bool Statement(const clang::Stmt *stmt) {
    if (!stmt)
      return true;
    if (!Spelled(stmt))
      return false;
    if (in_statement_expression_ &&
        clang::isa<clang::ReturnStmt, clang::GotoStmt, clang::LabelStmt>(stmt))
      return Fail(stmt->getBeginLoc(),
                  "[C2TC-UNSUPPORTED] non-local transfer in a statement "
                  "expression is not implemented");
    if (auto *expr = clang::dyn_cast<clang::Expr>(stmt))
      return Expression(expr, false);
    if (auto *attributed = clang::dyn_cast<clang::AttributedStmt>(stmt);
        attributed && llvm::all_of(attributed->getAttrs(), [](auto *attr) {
          return clang::isa<clang::FallThroughAttr>(attr);
        }))
      return Statement(attributed->getSubStmt());
    if (auto *block = clang::dyn_cast<clang::CompoundStmt>(stmt))
      return std::ranges::all_of(block->body(),
                                 [&](auto *child) { return Statement(child); });
    if (auto *decls = clang::dyn_cast<clang::DeclStmt>(stmt)) {
      for (auto *decl : decls->decls()) {
        if (auto *var = clang::dyn_cast<clang::VarDecl>(decl)) {
          if (!Object(var, decls))
            return false;
        } else if (auto error = CheckDeclaration(decl)) {
          error_ = std::move(error);
          return false;
        }
      }
      return true;
    }
    if (auto *branch = clang::dyn_cast<clang::IfStmt>(stmt)) {
      if (!Condition(branch->getCond()))
        return false;
      if (AlwaysFalse(branch->getCond(), rules_.context()) &&
          !HasEntryLabel(branch->getThen()))
        result_.unreachable_branches.push_back(branch->getThen());
      else if (!Statement(branch->getThen()))
        return false;
      return Statement(branch->getElse());
    }
    if (clang::isa<clang::ForStmt, clang::WhileStmt, clang::DoStmt>(stmt)) {
      llvm::SaveAndRestore loop_scope(in_loop_, true);
      if (auto *loop = clang::dyn_cast<clang::ForStmt>(stmt))
        return Statement(loop->getInit()) && Condition(loop->getCond()) &&
               Expression(loop->getInc(), false) && Statement(loop->getBody());
      if (auto *loop = clang::dyn_cast<clang::WhileStmt>(stmt))
        return Condition(loop->getCond()) && Statement(loop->getBody());
      auto *loop = clang::cast<clang::DoStmt>(stmt);
      return Statement(loop->getBody()) && Condition(loop->getCond());
    }
    if (auto *selection = clang::dyn_cast<clang::SwitchStmt>(stmt))
      return Switch(selection);
    if (auto *branch = clang::dyn_cast<clang::CaseStmt>(stmt))
      return Expression(branch->getLHS(), true) &&
             Expression(branch->getRHS(), true) &&
             Statement(branch->getSubStmt());
    if (auto *branch = clang::dyn_cast<clang::DefaultStmt>(stmt))
      return Statement(branch->getSubStmt());
    if (auto *jump = clang::dyn_cast<clang::GotoStmt>(stmt)) {
      result_.jumps.push_back(jump);
      return true;
    }
    if (auto *label = clang::dyn_cast<clang::LabelStmt>(stmt))
      return Statement(label->getSubStmt());
    if (auto *ret = clang::dyn_cast<clang::ReturnStmt>(stmt)) {
      if (ret->getRetValue())
        result_.returns.push_back(ret);
      auto *value = ret->getRetValue();
      if (value && value->getType()->isPointerType()) {
        auto *ref =
            clang::dyn_cast<clang::DeclRefExpr>(value->IgnoreParenImpCasts());
        auto *decl =
            ref ? clang::dyn_cast<clang::VarDecl>(ref->getDecl()) : nullptr;
        auto *found = result_.FindObject(decl);
        if (found && found->storage == ObjectStorage::Direct &&
            !decl->getType().isConstQualified() &&
            !decl->getType().isVolatileQualified() &&
            !rules_.IsNativePointer(decl->getType()) &&
            rules_.context().hasSameUnqualifiedType(decl->getType(),
                                                    value->getType()))
          return Access(value, ref, AccessKind::Move, true);
      }
      return Expression(value, true);
    }
    if (auto *loop_continue = clang::dyn_cast<clang::ContinueStmt>(stmt)) {
      result_.continues.push_back(loop_continue);
      return true;
    }
    if (clang::isa<clang::NullStmt, clang::BreakStmt>(stmt))
      return true;
    if (clang::isa<clang::AsmStmt>(stmt))
      return Fail(stmt->getBeginLoc(), "[C2TC-UNSUPPORTED] inline assembly");
    auto message = std::string("[C2TC-UNSUPPORTED] statement form: ") +
                   stmt->getStmtClassName();
    return Fail(stmt->getBeginLoc(), message.c_str());
  }

  const RuleRegistry &rules_;
  const BoxedVars &boxed_;
  TypeFacts &types_;
  const GlobalObjects &globals_;
  FunctionAnalysis result_;
  llvm::DenseMap<const clang::DeclStmt *, const clang::SwitchStmt *>
      switch_declarations_;
  std::vector<const clang::DeclRefExpr *> global_uses_;
  llvm::DenseMap<const clang::VarDecl *, unsigned> global_use_counts_;
  bool in_loop_ = false;
  bool in_statement_expression_ = false;
  llvm::Error error_ = llvm::Error::success();
};

// 初始化依赖来自实际执行的 getter；sizeof 等未求值表达式不计入。
void PlanStaticInitializers(GlobalObjects &objects) {
  llvm::DenseMap<const clang::VarDecl *, bool> ready;
  auto check = [&](auto &&self, const clang::VarDecl *key) -> bool {
    if (auto it = ready.find(key); it != ready.end())
      return it->second;
    ready.try_emplace(key, false);
    for (const auto &access :
         llvm_compat::DenseMapAt(objects, key).initializer.accesses) {
      if (access.path != AccessPath::StaticObject)
        continue;
      const auto *root = access.base ? access.base : access.place;
      const auto *ref = clang::cast<clang::DeclRefExpr>(root->IgnoreParens());
      const auto *dependency = clang::cast<clang::VarDecl>(ref->getDecl());
      if (!self(self, dependency->getCanonicalDecl()))
        return false;
    }
    ready[key] = true;
    return true;
  };
  for (auto &[key, object] : objects)
    object.publish_initial = check(check, key);
}

} // namespace

// With GNU extensions glibc declares socket address parameters as
// transparent unions. Clang wraps the original pointer in a synthetic
// literal. Only the first member has the type expected by the POSIX rule.
const clang::Expr *MappedExpression::Argument(const clang::Expr *expr) {
  const auto *literal = clang::dyn_cast<clang::CompoundLiteralExpr>(expr);
  if (!literal || literal->getLParenLoc().isValid())
    return expr;
  const auto *record = literal->getType()->getAsRecordDecl();
  const auto *init = clang::dyn_cast<clang::InitListExpr>(literal->getInitializer());
  if (record && record->isUnion() && record->hasAttr<clang::TransparentUnionAttr>() &&
      init && init->getNumInits() == 1 && !record->field_empty() &&
      init->getInitializedFieldInUnion() == *record->field_begin() &&
      init->getInit(0)->getType()->isPointerType())
    return init->getInit(0);
  return expr;
}

void FunctionAnalysis::AddObject(ObjectInfo object) {
  object_indices_.try_emplace(object.decl, objects.size());
  objects.push_back(std::move(object));
}

const ObjectInfo *
FunctionAnalysis::FindObject(const clang::VarDecl *decl) const {
  auto found = object_indices_.find(decl);
  return found == object_indices_.end() ? nullptr : &objects[found->second];
}

ObjectInfo *FunctionAnalysis::FindObject(const clang::VarDecl *decl) {
  return const_cast<ObjectInfo *>(std::as_const(*this).FindObject(decl));
}

Analysis::Analysis(const RuleRegistry &rules) : rules_(rules), boxed_(rules) {}

llvm::Expected<FunctionAnalysis>
Analysis::Analyze(const clang::FunctionDecl &function) const {
  TypeFacts types;
  return FunctionAnalyzer(rules_, boxed_, types, GlobalObjects{}).Run(function);
}

llvm::Expected<UnitAnalysis> Analysis::AnalyzeUnit(clang::FileID input) const {
  auto &ctx = rules_.context();
  if (ctx.getLangOpts().CPlusPlus || ctx.getDiagnostics().hasErrorOccurred())
    return llvm::createStringError(llvm::inconvertibleErrorCode(),
                                   "expected a successfully parsed C input");
  UnitAnalysis unit;
  unit.input = input;
  std::vector<const clang::Decl *> declarations;
  for (const auto *decl : ctx.getTranslationUnitDecl()->decls()) {
    if (decl->isImplicit() || clang::isa<clang::EmptyDecl>(decl) ||
        ctx.getSourceManager().getFileID(decl->getLocation()) != input)
      continue;
    if (auto error = FunctionAnalyzer(rules_, boxed_, unit.types, unit.globals)
                         .CheckDeclaration(decl))
      return std::move(error);
    if (const auto *var = clang::dyn_cast<clang::VarDecl>(decl)) {
      const auto *definition = var->getDefinition();
      if (!definition)
        for (const auto *redecl : var->redecls())
          if ((definition = redecl->getActingDefinition()))
            break;
      // Headers also declare objects supplied by optional build targets.
      // Keep the declaration, but require real storage for every reference.
      if (!definition && var->hasExternalStorage() && !var->isUsed() &&
          llvm::none_of(var->redecls(),
                        [](const auto *d) { return d->isReferenced(); }))
        continue;
      if (!definition ||
          ctx.getSourceManager().getFileID(definition->getLocation()) != input)
        return llvm::createStringError(
            llvm::inconvertibleErrorCode(),
            "%s: [C2TC-UNSUPPORTED] global '%s' must be defined in this input",
            var->getLocation().printToString(ctx.getSourceManager()).c_str(),
            var->getNameAsString().c_str());
      unit.globals.try_emplace(var->getCanonicalDecl(),
                               GlobalObject{definition, {}});
    }
    declarations.push_back(decl);
  }
  for (const auto *decl : declarations) {
    if (const auto *var = clang::dyn_cast<clang::VarDecl>(decl)) {
      auto &object =
          llvm_compat::DenseMapAt(unit.globals, var->getCanonicalDecl());
      if (object.definition == var) {
        auto initializer =
            FunctionAnalyzer(rules_, boxed_, unit.types, unit.globals)
                .Initializer(*var);
        if (!initializer)
          return initializer.takeError();
        object.initializer = std::move(*initializer);
      }
    }
    auto *fn = clang::dyn_cast<clang::FunctionDecl>(decl);
    if (!fn)
      continue;
    const auto *definition = fn->getDefinition();
    bool native_boundary = false;
    if (!definition) {
      auto contracts = rules_.BoundaryContracts();
      if (!contracts)
        return contracts.takeError();
      native_boundary = (*contracts)->Find(fn->getName()) ||
                        (*contracts)->HasDeallocator(fn->getName());
    }
    unit.functions.try_emplace(fn->getCanonicalDecl(),
                               FunctionInfo{definition, native_boundary});
    if (fn->doesThisDeclarationHaveABody()) {
      auto body =
          FunctionAnalyzer(rules_, boxed_, unit.types, unit.globals).Run(*fn);
      if (!body)
        return body.takeError();
      unit.bodies.push_back(std::move(*body));
    }
  }
  llvm::DenseSet<const clang::Type *> converted_variadics;
  for (const auto &[_, function] : unit.functions) {
    const auto *fn = function.definition;
    if (fn && fn->isVariadic())
      converted_variadics.insert(fn->getType().getCanonicalType().getTypePtr());
  }
  auto select_format_values = [&](ExpressionChanges &expressions) {
    for (auto &value : expressions.function_values) {
      if (value.wrapper.empty())
        continue;
      auto pointee = value.operation->getType()->getPointeeType();
      const auto *prototype = pointee.getCanonicalType().getTypePtr();
      if (converted_variadics.contains(prototype)) {
        // Both kinds of function value must use the same checked pack ABI.
        value.wrapper =
            llvm::StringSwitch<llvm::StringRef>(value.wrapper)
                .Case("c2tc_native_printf", "c2tc_packed_printf")
                .Case("c2tc_native_fprintf", "c2tc_packed_fprintf")
                .Case("c2tc_native_snprintf", "c2tc_packed_snprintf");
      } else {
        unit.native_format_types.try_emplace(prototype, value.format_index);
      }
    }
  };
  for (auto &body : unit.bodies)
    select_format_values(body.expressions);
  for (auto &[_, global] : unit.globals)
    select_format_values(global.initializer);
  PlanStaticInitializers(unit.globals);
  return unit;
}

} // namespace cpp2rust::converter2
