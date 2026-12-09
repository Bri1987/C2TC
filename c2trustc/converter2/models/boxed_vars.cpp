// Copyright (c) 2022-present INESC-ID.
// Distributed under the MIT license that can be found in the LICENSE file.

#include "converter2/models/boxed_vars.h"

#include <clang/AST/ParentMapContext.h>
#include <clang/AST/RecursiveASTVisitor.h>
#include <clang/Basic/SourceManager.h>

#include "converter2/ast_helpers.h"
#include "converter2/rules/registry.h"

namespace cpp2rust::converter2 {
namespace {
// 提升到文件作用域后仍是原生常量；指针、变量和调用可能需要 refcount 初始化。
bool NativeStaticInitializer(const RuleRegistry &rules,
                             const clang::Stmt *stmt) {
  if (!stmt ||
      clang::isa<clang::UnaryExprOrTypeTraitExpr, clang::OffsetOfExpr>(stmt))
    return true;
  if (auto *expr = clang::dyn_cast<clang::Expr>(stmt);
      expr &&
      (expr->getType()->isPointerType() || rules.Contains(expr->getType())))
    return false;
  if (auto *ref = clang::dyn_cast<clang::DeclRefExpr>(stmt);
      ref && clang::isa<clang::VarDecl>(ref->getDecl()))
    return false;
  return !clang::isa<clang::CallExpr, clang::CompoundLiteralExpr,
                     clang::StmtExpr>(stmt) &&
         std::ranges::all_of(stmt->children(), [&](auto *child) {
           return NativeStaticInitializer(rules, child);
         });
}

// Whether decl may be stored without a Value when its address is not taken.
bool CanUnbox(const RuleRegistry &rules, const clang::VarDecl *decl) {
  auto &ctx = rules.context();
  auto type = decl->getType();
  if (decl->isStaticLocal() && type->isFunctionPointerType() &&
      type.isConstQualified() && type.isVolatileQualified())
    return true;
  // C 的未取址静态标量由原生 TLS 承担；不把地址常量或拥有型映射提升出去。
  if (decl->isStaticLocal() && type->isRealType() && type->isArithmeticType() &&
      !type.isVolatileQualified() && !rules.Contains(type)) {
    return NativeStaticInitializer(rules, decl->getInit());
  }
  if (IsVaCursorType(ctx, type) || type->isAtomicType()) {
    // These types can use direct storage.
  } else if (type->isConstantArrayType()) {
    if (type->getAsArrayTypeUnsafe()->getElementType()->isArrayType()) {
      return false;
    }
  } else if (type->isStructureOrClassType()) {
    if (!IsUserDefinedDecl(type->getAsRecordDecl()) &&
        !rules.MapsToRefcountPointer(type)) {
      return false;
    }
  } else if (!type->isScalarType()) {
    return false;
  }
  return (decl->isLocalVarDecl() || clang::isa<clang::ParmVarDecl>(decl)) &&
         !IsGlobalVar(decl);
}

bool DiscardsCallResult(clang::ASTContext &ctx, const clang::CallExpr &call) {
  const clang::Stmt *use = &call;
  while (true) {
    const auto parents = ctx.getParents(*use);
    if (parents.size() != 1)
      return false;
    if (const auto *paren = parents[0].get<clang::ParenExpr>()) {
      use = paren;
      continue;
    }
    if (const auto *cast = parents[0].get<clang::CastExpr>())
      return cast->getCastKind() == clang::CK_ToVoid;
    if (const auto *block = parents[0].get<clang::CompoundStmt>())
      return block->body_back() != use ||
             llvm::none_of(ctx.getParents(*block), [](const auto &parent) {
               return parent.template get<clang::StmtExpr>();
             });
    return false;
  }
}

const clang::DeclRefExpr *
RuleArrayArgument(const RuleRegistry &rules, const clang::Expr *arg,
                  const TranslationRule::TypeInfo &parameter, bool write) {
  const auto type = arg->getType();
  if (!arg->getType()->isPointerType() ||
      arg->getType()->getPointeeType().isVolatileQualified() ||
      arg->getType()->getPointeeType().hasAddressSpace())
    return nullptr;
  if (const auto *mapped = rules.GetTypeRule(type);
      mapped && !(type->isVoidPointerType() && parameter.type == "AnyPtr" &&
                  mapped->type_info.type == "AnyPtr"))
    return nullptr;
  const auto *expr = arg->IgnoreParens();
  while (const auto *cast = clang::dyn_cast<clang::ImplicitCastExpr>(expr)) {
    const bool erase = cast->getCastKind() == clang::CK_BitCast &&
                       cast->getType()->isVoidPointerType() &&
                       parameter.type == "AnyPtr";
    if (cast->getCastKind() != clang::CK_NoOp && !erase)
      break;
    expr = cast->getSubExpr()->IgnoreParens();
  }
  const auto *decay = clang::dyn_cast<clang::ImplicitCastExpr>(expr);
  if (!decay || decay->getCastKind() != clang::CK_ArrayToPointerDecay)
    return nullptr;
  const auto *ref =
      clang::dyn_cast<clang::DeclRefExpr>(decay->getSubExpr()->IgnoreParens());
  const auto *decl =
      ref ? clang::dyn_cast<clang::VarDecl>(ref->getDecl()) : nullptr;
  if (!decl || !decl->isLocalVarDecl() ||
      decl->getStorageDuration() != clang::SD_Automatic ||
      decl->getStorageClass() == clang::SC_Register)
    return nullptr;

  auto &ctx = rules.context();
  const auto *array = ctx.getAsConstantArrayType(decl->getType());
  if (!array || array->getSize().isZero())
    return nullptr;
  auto element = array->getElementType();
  const bool character = ctx.hasSameUnqualifiedType(element, ctx.CharTy);
  const bool erased_character =
      parameter.type == "AnyPtr" &&
      (ctx.hasSameUnqualifiedType(element, ctx.SignedCharTy) ||
       ctx.hasSameUnqualifiedType(element, ctx.UnsignedCharTy));
  if (element.isVolatileQualified() || element.hasAddressSpace() ||
      (write && element.isConstQualified()) || rules.Contains(element) ||
      (!character && !erased_character))
    return nullptr;
  return ref;
}

std::vector<const clang::DeclRefExpr *>
RuleArrayArguments(const RuleRegistry &rules, const clang::CallExpr &call,
                   const TranslationRule::ExprRule &rule) {
  using TranslationRule::ArrayArgument;
  const auto *callee = call.getDirectCallee();
  if (!rule.array_borrow || !callee || callee->isVariadic() ||
      call.getNumArgs() != rule.params.size() ||
      (rule.array_borrow->discard_result &&
       !DiscardsCallResult(rules.context(), call)))
    return {};
  std::unordered_map<const clang::ValueDecl *, bool> accesses;
  std::vector<const clang::DeclRefExpr *> args;
  for (unsigned i = 0; i < call.getNumArgs(); ++i) {
    auto mode = rule.array_borrow->params[i];
    if (mode == ArrayArgument::Value) {
      args.push_back(nullptr);
      continue;
    }
    const bool write = mode == ArrayArgument::Write;
    const auto *array =
        RuleArrayArgument(rules, call.getArg(i), rule.params[i], write);
    if (!array)
      return {};
    auto [access, first] = accesses.try_emplace(array->getDecl(), write);
    if (!first && (write || access->second))
      return {};
    args.push_back(array);
  }
  return args;
}

template <typename E> E *IgnoreNoOpCasts(E *expr) {
  while (auto *cast = clang::dyn_cast<clang::ImplicitCastExpr>(expr)) {
    if (cast->getCastKind() != clang::CK_NoOp) {
      break;
    }
    expr = cast->getSubExpr();
  }
  return expr;
}

} // namespace

const clang::Expr *GetEnclosingObject(const clang::Expr *expr) {
  // A union member is accessed through a pointer to the union.
  if (auto *member = clang::dyn_cast<clang::MemberExpr>(expr)) {
    auto *field = clang::dyn_cast<clang::FieldDecl>(member->getMemberDecl());
    return !member->isArrow() && field && !field->getParent()->isUnion()
               ? member->getBase()
               : nullptr;
  }
  if (auto *subscript = clang::dyn_cast<clang::ArraySubscriptExpr>(expr)) {
    auto *cast = clang::dyn_cast<clang::ImplicitCastExpr>(subscript->getBase());
    return cast && cast->getCastKind() == clang::CK_ArrayToPointerDecay
               ? cast->getSubExpr()
               : nullptr;
  }
  return nullptr;
}

namespace {
// Statements are visited before their children, so the uses of a variable
// that only access its value are recorded before the variable is reached.
class AddressTakenVisitor
    : public clang::RecursiveASTVisitor<AddressTakenVisitor> {
public:
  AddressTakenVisitor(
      const RuleRegistry &rules,
      std::unordered_set<const clang::VarDecl *> &vars,
      std::unordered_set<const clang::VarDecl *> &reassigned,
      std::unordered_set<const clang::TagDecl *> &array_fields,
      std::unordered_map<const clang::CallExpr *,
                         std::vector<const clang::DeclRefExpr *>> &arrays)
      : rules_(rules), address_taken_(vars), reassigned_(reassigned),
        owned_array_fields_(array_fields), borrowed_arrays_(arrays) {}

  bool TraverseDecl(clang::Decl *decl) {
    if (decl && !llvm::isa<clang::TranslationUnitDecl>(decl) &&
        rules_.context().getSourceManager().isInSystemHeader(
            decl->getLocation())) {
      return true;
    }
    return RecursiveASTVisitor::TraverseDecl(decl);
  }

  // Only the semantic form of an initializer list is converted, in which the
  // values of variables are read through lvalue-to-rvalue conversions.
  bool TraverseInitListExpr(clang::InitListExpr *expr,
                            DataRecursionQueue *queue = nullptr) {
    return TraverseSynOrSemInitListExpr(
        expr->isSemanticForm() ? expr : expr->getSemanticForm(), queue);
  }

  bool VisitDeclRefExpr(clang::DeclRefExpr *expr) {
    if (!value_uses_.contains(expr)) {
      AddressTaken(expr->getDecl());
    }
    return true;
  }

  bool VisitArraySubscriptExpr(clang::ArraySubscriptExpr *expr) {
    indexed_arrays_.insert(expr->getBase()->IgnoreParens());
    return true;
  }

  bool VisitImplicitCastExpr(clang::ImplicitCastExpr *expr) {
    if (expr->getCastKind() == clang::CK_LValueToRValue ||
        (expr->getCastKind() == clang::CK_ArrayToPointerDecay &&
         IsVaCursorType(rules_.context(), expr->getSubExpr()->getType()))) {
      AddValueUse(expr->getSubExpr());
    }
    // Escaping array views use the existing FixedArray field path. An
    // immediate subscript can still use the original inline C storage.
    if (expr->getCastKind() == clang::CK_ArrayToPointerDecay &&
        !indexed_arrays_.contains(expr))
      RequireArrayFieldStorage(expr->getSubExpr());
    return true;
  }

  bool VisitCastExpr(clang::CastExpr *cast) {
    if (cast->getCastKind() == clang::CK_BitCast &&
        cast->getType()->isPointerType() &&
        cast->getSubExpr()->getType()->isPointerType()) {
      RequireByteArrayStorage(cast->getType()->getPointeeType());
      RequireByteArrayStorage(cast->getSubExpr()->getType()->getPointeeType());
    }
    return true;
  }

  bool VisitRecordDecl(clang::RecordDecl *record) {
    if (record->isUnion() && record->isCompleteDefinition())
      for (auto *field : record->fields())
        RequireByteArrayStorage(field->getType());
    return true;
  }

  bool VisitMemberExpr(clang::MemberExpr *member) {
    const auto *field =
        clang::dyn_cast<clang::FieldDecl>(member->getMemberDecl());
    if (!field || !field->getParent()->isUnion() || member->isArrow())
      return true;
    for (const auto *object = member->getBase()->IgnoreParens(); object;
         object = GetEnclosingObject(object))
      if (auto *ref = clang::dyn_cast<clang::DeclRefExpr>(object)) {
        AddressTaken(ref->getDecl());
        break;
      }
    return true;
  }

  bool VisitExplicitCastExpr(clang::ExplicitCastExpr *expr) {
    if (expr->getCastKind() == clang::CK_ToVoid) {
      AddValueUse(expr->getSubExpr());
    }
    return true;
  }

  bool VisitCallExpr(clang::CallExpr *expr) {
    // refcount 的 va_start 只使用参数包；末个具名参数并未取址。
    if (IsBuiltinVaStart(expr) || IsBuiltinVaCopy(expr) || IsBuiltinVaEnd(expr))
      for (auto *arg : expr->arguments())
        AddValueUse(arg->IgnoreParenImpCasts());
    AddRuleArgs(*expr);
    return true;
  }

  bool VisitVAArgExpr(clang::VAArgExpr *expr) {
    AddValueUse(expr->getSubExpr()->IgnoreParenImpCasts());
    return true;
  }

  bool VisitBinaryOperator(clang::BinaryOperator *expr) {
    if (expr->isAssignmentOp()) {
      AddValueUse(expr->getLHS(), /*write=*/true);
    }
    return true;
  }

  bool VisitUnaryOperator(clang::UnaryOperator *expr) {
    if (expr->isIncrementDecrementOp()) {
      AddValueUse(expr->getSubExpr(), /*write=*/true);
    }
    if (expr->getOpcode() == clang::UO_AddrOf)
      RequireArrayFieldStorage(expr->getSubExpr());
    return true;
  }

  bool VisitUnaryExprOrTypeTraitExpr(clang::UnaryExprOrTypeTraitExpr *expr) {
    if (!expr->isArgumentType()) {
      AddValueUse(expr->getArgumentExpr());
    }
    return true;
  }

private:
  void RequireArrayFieldStorage(const clang::Expr *expr) {
    if (const auto *member =
            clang::dyn_cast<clang::MemberExpr>(expr->IgnoreParens());
        member && expr->getType()->isArrayType())
      if (const auto *field =
              clang::dyn_cast<clang::FieldDecl>(member->getMemberDecl());
          field && !field->getParent()->hasAttr<clang::PackedAttr>())
        owned_array_fields_.insert(field->getParent()->getCanonicalDecl());
  }

  // The arguments of a call translated by a rule are passed by value or
  // borrowed, unless the rule takes a pointer to them. A pointer parameter
  // receives the value of an argument that is itself translated to a pointer.
  void AddRuleArgs(const clang::CallExpr &call) {
    auto *rule = rules_.GetExprRule(&call);
    if (!rule)
      return;
    if (auto arrays = RuleArrayArguments(rules_, call, *rule);
        !arrays.empty()) {
      for (const auto *array : arrays)
        if (array)
          AddValueUse(array);
      borrowed_arrays_.try_emplace(&call, std::move(arrays));
    }
    for (unsigned i = 0; i < call.getNumArgs() && i < rule->params.size();
         ++i) {
      auto *arg = IgnoreNoOpCasts(call.getArg(i));
      if (!rule->params[i].is_pointer() || arg->getType()->isPointerType() ||
          rules_.MapsToPointer(arg->getType())) {
        AddValueUse(arg);
      }
    }
  }

  // An array element or a field of a struct is accessed
  // without making a pointer to it.
  void AddValueUse(const clang::Expr *expr, bool write = false) {
    expr = expr->IgnoreParens();
    // The value of a conditional lvalue is the value of either operand; it is
    // written through a pointer to the operand.
    if (auto *cond = clang::dyn_cast<clang::ConditionalOperator>(expr)) {
      if (!write) {
        AddValueUse(cond->getTrueExpr());
        AddValueUse(cond->getFalseExpr());
      }
    } else if (auto *ref = clang::dyn_cast<clang::DeclRefExpr>(expr)) {
      value_uses_.insert(ref);
      if (auto *var = clang::dyn_cast<clang::VarDecl>(ref->getDecl());
          write && var)
        reassigned_.insert(var->getCanonicalDecl());
    } else if (auto *object = GetEnclosingObject(expr)) {
      AddValueUse(object, write);
    }
  }

  void AddressTaken(const clang::ValueDecl *decl) {
    if (!IsUserDefinedDecl(decl)) {
      return;
    }
    if (auto *var = clang::dyn_cast<clang::VarDecl>(decl);
        var && CanUnbox(rules_, var)) {
      address_taken_.insert(var);
    }
  }

  // The shared record codec decodes inline array fields as FixedArray values.
  // Only records used in a byte cast and their inline fields need this storage.
  void RequireByteArrayStorage(clang::QualType type) {
    if (type->isConstantArrayType() || type->isIncompleteArrayType()) {
      RequireByteArrayStorage(
          rules_.context().getAsArrayType(type)->getElementType());
    } else if (auto *record = type->getAsRecordDecl()) {
      const auto *definition = record->getDefinition();
      if (!definition || !byte_records_.insert(definition).second)
        return;
      for (auto *field : definition->fields()) {
        auto type = field->getType();
        if (type->isConstantArrayType())
          owned_array_fields_.insert(definition->getCanonicalDecl());
        RequireByteArrayStorage(type);
      }
    }
  }

  const RuleRegistry &rules_;
  std::unordered_set<const clang::VarDecl *> &address_taken_;
  std::unordered_set<const clang::VarDecl *> &reassigned_;
  std::unordered_set<const clang::TagDecl *> &owned_array_fields_;
  std::unordered_map<const clang::CallExpr *,
                     std::vector<const clang::DeclRefExpr *>> &borrowed_arrays_;
  std::unordered_set<const clang::Expr *> indexed_arrays_;
  std::unordered_set<const clang::RecordDecl *> byte_records_;
  // The references to variables that only access their value.
  std::unordered_set<const clang::DeclRefExpr *> value_uses_;
};
} // namespace

BoxedVars::BoxedVars(const RuleRegistry &rules) : rules_(rules) {
  AddressTakenVisitor(rules, address_taken_, reassigned_, owned_array_fields_,
                      borrowed_arrays_)
      .TraverseDecl(rules.context().getTranslationUnitDecl());

  // Falling back at a call requires pointers to all its array arguments.
  // Propagate those new address uses to the other calls sharing any array.
  std::unordered_map<const clang::VarDecl *,
                     std::vector<const clang::CallExpr *>>
      calls;
  std::vector<const clang::VarDecl *> pending;
  for (const auto &[call, arrays] : borrowed_arrays_)
    for (const auto *array : arrays) {
      if (!array)
        continue;
      const auto *decl = clang::cast<clang::VarDecl>(array->getDecl());
      auto [uses, first] = calls.try_emplace(decl);
      uses->second.push_back(call);
      if (first && contains(decl))
        pending.push_back(decl);
    }
  while (!pending.empty()) {
    const auto *decl = pending.back();
    pending.pop_back();
    for (const auto *call : calls.at(decl)) {
      auto plan = borrowed_arrays_.find(call);
      if (plan == borrowed_arrays_.end())
        continue;
      for (const auto *array : plan->second) {
        if (!array)
          continue;
        const auto *arg = clang::cast<clang::VarDecl>(array->getDecl());
        if (address_taken_.insert(arg).second)
          pending.push_back(arg);
      }
      borrowed_arrays_.erase(plan);
    }
  }
}

bool BoxedVars::contains(const clang::VarDecl *decl) const {
  return !CanUnbox(rules_, decl) || address_taken_.contains(decl);
}

bool BoxedVars::IsReassigned(const clang::VarDecl *decl) const {
  return reassigned_.contains(decl->getCanonicalDecl());
}

const std::vector<const clang::DeclRefExpr *> *
BoxedVars::BorrowedArrays(const clang::CallExpr *call) const {
  const auto found = borrowed_arrays_.find(call);
  return found == borrowed_arrays_.end() ? nullptr : &found->second;
}

bool BoxedVars::RequiresOwnedArrayFields(
    const clang::RecordDecl *record) const {
  return owned_array_fields_.contains(record->getCanonicalDecl());
}

} // namespace cpp2rust::converter2
