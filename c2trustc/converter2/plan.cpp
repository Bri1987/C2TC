#include "converter2/plan.h"
#include <clang/AST/ParentMapContext.h>
#include <clang/AST/RecursiveASTVisitor.h>
#include <clang/Lex/Lexer.h>
#include <clang/Tooling/Transformer/SourceCode.h>
#include <llvm/ADT/DenseSet.h>
#include <llvm/ADT/MapVector.h>

#include <algorithm>
#include <ranges>

#include "converter2/ast_helpers.h"
#include "converter2/converter.h"
#include "converter2/source.h"
#include "llvm_compat.h"

namespace cpp2rust::converter2 {
namespace {
bool EndsWithReturn(const clang::Stmt *statement,
                    const clang::CompoundStmt *lowered) {
  if (statement == lowered)
    return false;
  if (auto *body = clang::dyn_cast<clang::CompoundStmt>(statement)) {
    for (auto *tail : llvm::reverse(body->body()))
      if (!clang::isa<clang::NullStmt>(tail))
        return EndsWithReturn(tail, lowered);
    return false;
  }
  if (auto *branch = clang::dyn_cast<clang::IfStmt>(statement))
    return branch->getElse() && EndsWithReturn(branch->getThen(), lowered) &&
           EndsWithReturn(branch->getElse(), lowered);
  if (auto *label = clang::dyn_cast<clang::LabelStmt>(statement))
    return EndsWithReturn(label->getSubStmt(), lowered);
  return clang::isa<clang::ReturnStmt>(statement);
}

class PlanBuilder : public clang::RecursiveASTVisitor<PlanBuilder> {
public:
  bool VisitForStmt(clang::ForStmt *loop) {
    // A pure, forward character-copy loop has no observable intermediate
    // stores except through its source alias. Preserve its object provenance
    // as one byte transaction; the runtime also models overlapping aliases.
    const auto *decls =
        clang::dyn_cast_or_null<clang::DeclStmt>(loop->getInit());
    if (!decls || !decls->isSingleDecl())
      return true;
    const auto *index = clang::dyn_cast<clang::VarDecl>(decls->getSingleDecl());
    if (!index || !index->getInit() ||
        !index->getType()->isUnsignedIntegerType() ||
        index->getType().isVolatileQualified() ||
        index->getType()->isAtomicType() ||
        index->getInit()->HasSideEffects(ctx_))
      return true;
    clang::Expr::EvalResult initial;
    if (!index->getInit()->EvaluateAsInt(initial, ctx_) ||
        initial.Val.getInt() != 0)
      return true;
    const auto is_index = [&](const clang::Expr *expr) {
      const auto *ref =
          clang::dyn_cast<clang::DeclRefExpr>(expr->IgnoreParenImpCasts());
      return ref && ref->getDecl() == index;
    };
    const auto *condition =
        clang::dyn_cast_or_null<clang::BinaryOperator>(loop->getCond());
    const auto *step =
        clang::dyn_cast_or_null<clang::UnaryOperator>(loop->getInc());
    if (!condition || condition->getOpcode() != clang::BO_LT ||
        !is_index(condition->getLHS()) || !step || !step->isIncrementOp() ||
        !is_index(step->getSubExpr()) ||
        !condition->getRHS()->isIntegerConstantExpr(ctx_))
      return true;
    clang::Expr::EvalResult limit;
    if (!condition->getRHS()->EvaluateAsInt(limit, ctx_) ||
        limit.Val.getInt().isNegative() ||
        limit.Val.getInt().getActiveBits() > ctx_.getIntWidth(index->getType()))
      return true;
    const clang::Stmt *body = loop->getBody();
    if (const auto *block = clang::dyn_cast<clang::CompoundStmt>(body)) {
      if (block->size() != 1)
        return true;
      body = *block->body_begin();
    }
    const auto *assignment = clang::dyn_cast<clang::BinaryOperator>(body);
    if (!assignment || assignment->getOpcode() != clang::BO_Assign)
      return true;
    const auto *target = clang::dyn_cast<clang::ArraySubscriptExpr>(
        assignment->getLHS()->IgnoreParenImpCasts());
    const auto *source = clang::dyn_cast<clang::ArraySubscriptExpr>(
        assignment->getRHS()->IgnoreParenImpCasts());
    if (!target || !source || !is_index(target->getIdx()) ||
        !is_index(source->getIdx()))
      return true;
    const auto eligible = [](const clang::ArraySubscriptExpr *access) {
      auto type = access->getType();
      return type->isCharType() && !type.isVolatileQualified() &&
             !access->getBase()
                  ->IgnoreParenImpCasts()
                  ->getType()
                  .isVolatileQualified() &&
             clang::isa<clang::DeclRefExpr>(
                 access->getBase()->IgnoreParenImpCasts());
    };
    if (!eligible(target) || !eligible(source))
      return true;
    return Add(
        StatementRange(*loop),
        ByteCopyLoop{target->getBase(), source->getBase(), condition->getRHS()},
        2);
  }

  PlanBuilder(const UnitAnalysis &unit, const Source &source,
              clang::ASTContext &ctx)
      : unit_(unit), source_(source), ctx_(ctx) {}

  bool dataTraverseStmtPre(clang::Stmt *stmt) {
    return !unreachable_branches_.contains(stmt);
  }

  llvm::Expected<UnitPlan> Run(SharedHeaderUses *shared) {
    if (auto error = source_.CheckPlainInput(unit_.input))
      return std::move(error);
    for (const auto &body : unit_.bodies) {
      for (const auto *stmt : body.unreachable_branches) {
        unreachable_branches_.insert(stmt);
        if (!Add(StatementRange(*stmt), EmptyStatement::Block, 0))
          return std::move(error_);
      }
      RequireLayouts(body.expressions);
      for (const auto &object : body.objects) {
        if (!object.statement || object.storage != ObjectStorage::Managed)
          continue;
        // The object rewrite replaces its whole declaration, including any
        // record definition that shares that declaration.
        for (const auto *decl : object.statement->decls())
          if (const auto *record = clang::dyn_cast<clang::RecordDecl>(decl);
              record && record->isCompleteDefinition())
            required_records_.insert(record);
      }
      if (body.lower_jumps && !CanKeepJumps(body)) {
        if (CanRouteNestedJumps(body))
          routed_jumps_.insert(body.function);
        else
          lowered_jumps_.insert(body.function);
      }
    }
    for (const auto &[_, global] : unit_.globals) {
      RequireLayouts(global.initializer);
      const auto *decl = global.definition;
      if (!decl ||
          ctx_.getSourceManager().getFileID(decl->getLocation()) != unit_.input)
        continue;
      const auto *record =
          ctx_.getBaseElementType(decl->getType())->getAsRecordDecl();
      // The global storage rewrite separates an embedded record from its
      // declarators.
      if (record && record->isCompleteDefinition() &&
          record->getBeginLoc() == decl->getTypeSpecStartLoc())
        required_records_.insert(record);
    }
    for (const auto &[type, representation] : unit_.types)
      if (representation == ValueRepresentation::OwnedRecord &&
          type->isUnionType())
        RequireByteRepr(type);
    shared_ = shared;
    if (shared) {
      for (const auto *decl : ctx_.getTranslationUnitDecl()->decls()) {
        auto *record = clang::dyn_cast<clang::RecordDecl>(decl);
        if (!record || !record->isCompleteDefinition() ||
            !record->getIdentifier() ||
            ctx_.getSourceManager().getFileID(decl->getLocation()) != unit_.input)
          continue;
        auto name = record->getNameAsString();
        if (byte_records_.contains(record))
          shared->bytes.insert(name);
        if (record_layouts_.contains(record))
          shared->layouts.insert(name);
        if (variadic_records_.contains(record))
          shared->variadics.insert(name);
        if (shared->bytes.contains(name))
          RequireByteRepr(llvm_compat::CanonicalTagType(ctx_, record));
        if (shared->layouts.contains(name))
          RequireRecordLayout(record);
        if (shared->variadics.contains(name))
          variadic_records_.insert(record);
      }
    }
    for (auto *decl : ctx_.getTranslationUnitDecl()->decls()) {
      if (!decl->isImplicit() && !clang::isa<clang::EmptyDecl>(decl) &&
          ctx_.getSourceManager().getFileID(decl->getLocation()) ==
              unit_.input &&
          !TraverseDecl(decl))
        return std::move(error_);
    }
    if (!FunctionPrototypes() || !Globals())
      return std::move(error_);
    for (const auto &body : unit_.bodies) {
      llvm::DenseMap<const clang::Stmt *, ScopeStorage> scopes;
      if ((lowered_jumps_.contains(body.function) && !Jumps(body)) ||
          (routed_jumps_.contains(body.function) &&
           !RouteNestedJumps(body, scopes)) ||
          !NestedCases(body, scopes) || !SwitchContinues(body, scopes) ||
          !Scopes(body, std::move(scopes)) || !Objects(body) ||
          !Expressions(body.expressions))
        return std::move(error_);
    }
    // Equal spelling ranges occur for implicit casts. The AST parent order
    // places the outer cast first and identifier edits last.
    llvm::stable_sort(entries_, [](const Entry &a, const Entry &b) {
      return std::tuple(a.begin, -int64_t(a.end), a.depth) <
             std::tuple(b.begin, -int64_t(b.end), b.depth);
    });
    size_t i = 0;
    std::vector<Rewrite> roots;
    while (i < entries_.size())
      roots.push_back(Take(i));
    return UnitPlan{std::move(roots), std::move(hoisted_),
                    std::move(byte_records_), std::move(cached_global_uses_)};
  }

  bool VisitFunctionDecl(clang::FunctionDecl *decl) {
    auto found = unit_.functions.find(decl->getCanonicalDecl());
    if (found == unit_.functions.end())
      return Fail(
          decl->getLocation(),
          ("[C2TC-INTERNAL] Missing analysis for function declaration '" +
           decl->getNameAsString() + "'.")
              .c_str());
    if (found->second.native_boundary)
      return Add(Tokens(decl->getSourceRange()), Signature{decl, true}, 0);
    // Analysis validates evaluated calls and function values. Clang also marks
    // references in branches whose bodies the plan will remove.
    if (!decl->doesThisDeclarationHaveABody()) {
      // A prototype can be unused in one program and implemented in
      // another. Emit the same checked signature in their common header.
      if (shared_ && decl->hasExternalFormalLinkage() && decl->hasPrototype()) {
        auto key = std::pair(decl->getNameAsString(),
                             decl->getType().getCanonicalType().getAsString());
        if (found->second.definition)
          shared_->prototypes.insert(std::move(key));
        else if (!shared_->prototypes.contains(key))
          return true;
      } else if (!found->second.definition) {
        return true;
      }
      prototypes_[decl->getBeginLoc()].push_back(decl);
      return true;
    }
    const auto *body =
        decl->doesThisDeclarationHaveABody() ? decl->getBody() : nullptr;
    auto range = body ? clang::CharSourceRange::getCharRange(
                            decl->getBeginLoc(), body->getBeginLoc())
                      : Tokens(decl->getSourceRange());
    const FunctionAnalysis *facts = nullptr;
    const bool forced_inline = decl->hasAttr<clang::AlwaysInlineAttr>();
    if (body || forced_inline) {
      auto definition = std::ranges::find(
          unit_.bodies, found->second.definition, &FunctionAnalysis::function);
      if (definition == unit_.bodies.end() && body)
        return Fail(decl->getLocation(),
                    "[C2TC-INTERNAL] Missing analysis for the function body.");
      if (definition != unit_.bodies.end())
        facts = &*definition;
    }
    Signature signature{decl};
    // The source hint was sized for C locals. Inlining expanded owner
    // scopes and cleanup states at every call can exhaust the native stack,
    // including at -O0. Let the backend select these inlining decisions.
    signature.relax_inline =
        forced_inline && facts &&
        (facts->lower_jumps ||
         std::ranges::any_of(facts->objects, [&](const auto &object) {
           return OwnsLocal(object);
         }));
    signature.rebuild_declarator =
        signature.relax_inline || !decl->hasWrittenPrototype() ||
        decl->isVariadic() ||
        decl->getReturnTypeSourceRange().isInvalid() ||
        decl->getReturnType()->isPointerType() ||
        llvm::any_of(decl->attrs(), IsSourceOnlyFunctionAttribute) ||
        llvm::any_of(decl->parameters(), [&](const auto *param) {
          const auto *object = facts ? facts->FindObject(param) : nullptr;
          return param->getType()->isPointerType() ||
                 IsVaCursorType(ctx_, param->getType()) ||
                 (object && object->storage == ObjectStorage::Managed);
        });
    signature.body = facts;
    if (!Add(range, std::move(signature), 0))
      return false;
    if (!body || decl->getReturnType()->isVoidType() ||
        EndsWithReturn(body, lowered_jumps_.contains(decl)
                                 ? JumpTargetBlock(*facts->jumps.front())
                                 : nullptr))
      return true;
    return Add(Tokens(body->getEndLoc()),
               decl->isMain() ? ReturnTail::Zero : ReturnTail::Missing, 0);
  }

  bool VisitNamedDecl(clang::NamedDecl *decl) {
    if (auto *fn = clang::dyn_cast<clang::FunctionDecl>(decl))
      if (NativeBoundary(fn))
        return true;
    return decl->isImplicit() || !decl->getIdentifier() ||
           Name(decl, decl->getLocation());
  }
  bool VisitEnumDecl(clang::EnumDecl *decl) {
    if (decl->isCompleteDefinition())
      tag_begins_.insert(decl->getBeginLoc());
    if (decl->isFixed() && decl->getIdentifier())
      return true;
    if (!decl->isCompleteDefinition()) {
      if (auto *definition = decl->getDefinition();
          definition && !definition->getIntegerType().isNull())
        return Add(Tokens(decl->getSourceRange()), decl, 0);
      return true;
    }
    if (!enums_.insert(decl).second)
      return true;
    // Keep the source enum layout, as converter.cpp::VisitEnumDecl does.
    return Add(clang::CharSourceRange::getCharRange(
                   decl->getBeginLoc(), decl->getBraceRange().getBegin()),
               decl, 0);
  }
  bool VisitEnumConstantDecl(clang::EnumConstantDecl *decl) {
    const auto *value = decl->getInitExpr();
    return !ContainsSourceQuery(value) ||
           Expression(value, SourceConstant{value, decl});
  }

  bool VisitDeclRefExpr(clang::DeclRefExpr *expr) {
    if (!IsUserDefinedDecl(expr->getDecl()))
      return true;
    if (auto *callee = clang::dyn_cast<clang::FunctionDecl>(expr->getDecl());
        callee && NativeBoundary(callee))
      return true;
    return Name(expr->getDecl(), expr->getLocation());
  }
  bool VisitLabelStmt(clang::LabelStmt *stmt) {
    return Name(stmt->getDecl(), stmt->getIdentLoc());
  }
  bool VisitGotoStmt(clang::GotoStmt *stmt) {
    return Name(stmt->getLabel(), stmt->getLabelLoc());
  }
  bool VisitTypedefTypeLoc(clang::TypedefTypeLoc loc) {
    auto *alias = loc.getTypePtr()->getDecl();
    // Builtin typedefs such as __int128_t have no source declaration.
    if (alias->isImplicit() || IsVaListType(loc.getType()) ||
        ctx_.getSourceManager().isInSystemHeader(alias->getLocation()))
      return true;
    if (alias->getParentFunctionOrMethod()) {
      auto parents = ctx_.getParents(loc);
      while (parents.size() == 1) {
        if (auto *field = parents[0].get<clang::FieldDecl>()) {
          if (records_.count(field->getParent()) &&
              field->getParent()->getParentFunctionOrMethod())
            return Add(Tokens(loc.getSourceRange()),
                       loc.getType().getCanonicalType(), 1);
          break;
        }
        if (!parents[0].get<clang::TypeLoc>())
          break;
        parents = ctx_.getParents(parents[0]);
      }
    }
    return Name(alias, loc.getNameLoc());
  }
  bool VisitEnumTypeLoc(clang::EnumTypeLoc loc) {
    auto *decl = loc.getDecl();
    return !decl->getIdentifier() || Name(decl, loc.getNameLoc());
  }
#if LLVM_VERSION_MAJOR == 15
  bool TraverseElaboratedTypeLoc(clang::ElaboratedTypeLoc loc) {
    auto record = loc.getNamedTypeLoc().getAs<clang::RecordTypeLoc>();
    if (record && !record.isDefinition() &&
        loc.getElaboratedKeywordLoc().isValid() &&
        !ctx_.getSourceManager().isInSystemHeader(
            record.getDecl()->getLocation()) &&
        OwnedRecord(*record.getDecl()))
      return Add(Tokens(loc.getSourceRange()), loc.getType(), 1);
    return RecursiveASTVisitor::TraverseElaboratedTypeLoc(loc);
  }
#endif

  bool VisitRecordTypeLoc(clang::RecordTypeLoc loc) {
    auto *decl = loc.getDecl();
    if (ctx_.getSourceManager().isInSystemHeader(decl->getLocation()))
      return true;
#if LLVM_VERSION_MAJOR != 15
    if (OwnedRecord(*decl) && !loc.isDefinition() &&
        loc.getElaboratedKeywordLoc().isValid())
      return Add(Tokens(loc.getLocalSourceRange()), loc.getType(), 1);
#endif
    return !decl->getIdentifier() || Name(decl, loc.getNameLoc());
  }
  bool VisitRecordDecl(clang::RecordDecl *decl) {
    if (decl->isCompleteDefinition())
      tag_begins_.insert(decl->getBeginLoc());
    const bool owned = OwnedRecord(*decl);
    const bool layout =
        decl->isCompleteDefinition() && record_layouts_.contains(decl);
    const bool byte_repr = byte_records_.contains(decl->getDefinition());
    const bool variadic =
        decl->isCompleteDefinition() && variadic_records_.contains(decl);
    const bool packed = decl->hasAttr<clang::PackedAttr>();
    const auto *parent =
        clang::dyn_cast<clang::RecordDecl>(decl->getLexicalDeclContext());
    const bool nested = parent && OwnedRecord(*parent);
    // Native anonymous members retain C field promotion; the parent's layout
    // describes their leaves without a separate type or nested method bodies.
    if (decl->isAnonymousStructOrUnion() && parent && !nested && !owned &&
        !byte_repr && !variadic && !packed)
      return true;
    if ((!owned && !layout && !byte_repr && !variadic && !packed && !nested &&
         !required_records_.contains(decl)) ||
        !records_.insert(decl).second)
      return true;
    const auto *fn = clang::dyn_cast_or_null<clang::FunctionDecl>(
        decl->getParentFunctionOrMethod());
    if (nested)
      return Add(Tokens(decl->getSourceRange()),
                 RecordDefinition{decl, owned, layout, byte_repr, variadic,
                                  false, nullptr, true},
                 0);
    auto original = source_.Locate(Tokens(decl->getSourceRange()));
    if (!original) {
      error_ = original.takeError();
      return false;
    }
    auto range =
        clang::tooling::getExtendedRange(*decl, clang::tok::semi, ctx_);
    auto extended = source_.Locate(range);
    if (!extended) {
      error_ = extended.takeError();
      return false;
    }
    const bool embedded = original->bytes == extended->bytes;
    if (embedded)
      embedded_record_begins_.insert(decl->getBeginLoc());
    return Add(range,
               RecordDefinition{decl, owned, layout, byte_repr, variadic,
                                embedded, fn},
               0);
  }
  bool VisitAttributedStmt(clang::AttributedStmt *stmt) {
    if (llvm::all_of(stmt->getAttrs(), [](auto *attr) {
          return clang::isa<clang::FallThroughAttr>(attr);
        }))
      return Add(Tokens(stmt->getSourceRange()), EmptyStatement::Semicolon, 0);
    return true;
  }
  bool VisitMemberExpr(clang::MemberExpr *expr) {
    const auto *member = expr->getMemberDecl();
    return !member->getIdentifier() ||
           ctx_.getSourceManager().isInSystemHeader(member->getLocation()) ||
           Name(member, expr->getMemberLoc());
  }
  bool VisitTypedefDecl(clang::TypedefDecl *decl) {
    // A native array typedef cannot contain owned elements. Render the
    // entire declarator using the same FixedArray type as its uses.
    auto type = decl->getUnderlyingType();
    while (const auto *array = ctx_.getAsConstantArrayType(type))
      type = array->getElementType();
    const auto *record = type->getAsRecordDecl();
    if ((!type->isPointerType() && !(record && OwnedRecord(*record)) &&
         !embedded_record_begins_.contains(
             decl->getTypeSourceInfo()->getTypeLoc().getBeginLoc())) ||
        !pointer_typedefs_.insert(decl->getBeginLoc()).second)
      return true;
    PointerTypedefs group;
    for (auto *entry : decl->getLexicalDeclContext()->decls())
      if (auto *alias = clang::dyn_cast<clang::TypedefDecl>(entry);
          alias && alias->getBeginLoc() == decl->getBeginLoc())
        group.declarations.push_back(alias);
    if (group.declarations.empty())
      group.declarations.push_back(decl);
    auto end = group.declarations.back()->getEndLoc();
    if (llvm::any_of(group.declarations, [](const clang::TypedefDecl *alias) {
          return alias->hasAttr<clang::FormatAttr>();
        })) {
      // GNU decorations after the declarator can extend past its AST range.
      const auto &sm = ctx_.getSourceManager();
      while (auto next =
                 clang::Lexer::findNextToken(end, sm, ctx_.getLangOpts())) {
        if (next->is(clang::tok::semi))
          break;
        end = next->getLocation();
      }
    }
    return Add(Tokens({decl->getBeginLoc(), end}), std::move(group), 0);
  }
  bool VisitFieldDecl(clang::FieldDecl *decl) {
    if (!decl->getType()->isFunctionPointerType() ||
        OwnedRecord(*decl->getParent()) ||
        !function_fields_.insert(decl->getBeginLoc()).second)
      return true;
    RecordFields group;
    for (auto *field : decl->getParent()->fields())
      if (field->getBeginLoc() == decl->getBeginLoc())
        group.declarations.push_back(field);
    auto range = Tokens(clang::SourceRange(
        decl->getBeginLoc(), group.declarations.back()->getEndLoc()));
    return Add(range, std::move(group), 0);
  }
  bool TraverseTypeOfExprTypeLoc(clang::TypeOfExprTypeLoc loc, bool = true) {
    return DeducedTypeSpelling(loc);
  }
  bool TraverseTypeOfTypeLoc(clang::TypeOfTypeLoc loc, bool = true) {
    return DeducedTypeSpelling(loc);
  }
  bool VisitTypeLoc(clang::TypeLoc loc) {
    auto type = loc.getType();
#if LLVM_VERSION_MAJOR == 15
    if (auto elaborated = loc.getAs<clang::ElaboratedTypeLoc>())
      type = elaborated.getNamedTypeLoc().getType();
#endif
    if (!clang::isa<clang::BuiltinType, clang::TypedefType, clang::EnumType,
                    clang::PointerType, clang::FunctionProtoType,
                    clang::FunctionNoProtoType, clang::AtomicType,
                    clang::ComplexType, clang::RecordType, clang::ParenType,
                    clang::AdjustedType, clang::ConstantArrayType,
                    clang::IncompleteArrayType, clang::VariableArrayType>(
            type.getTypePtr()))
      return Fail(
          loc.getBeginLoc(),
          "[C2TC-UNSUPPORTED] Cannot rewrite this form of type declaration.");
    if (!DirectSpelling(loc.getBeginLoc()) || !DirectSpelling(loc.getEndLoc()))
      return Fail(loc.getBeginLoc(),
                  "[C2TC-UNSUPPORTED] macro in a type spelling");
    return true;
  }
  bool VisitConstantArrayTypeLoc(clang::ConstantArrayTypeLoc loc) {
    const auto *size = loc.getSizeExpr();
    if (!size)
      return true;
    // sizeof and _Generic are evaluated with source types, even when the
    // declaration they inspect uses an owning representation in the output.
    return !ContainsSourceQuery(size) ||
           !array_extents_.insert(size->getBeginLoc()).second ||
           Add(Tokens(size->getSourceRange()),
               ArrayExtent{loc.getTypePtr()->getSize().getLimitedValue()}, 1);
  }
  bool VisitStaticAssertDecl(clang::StaticAssertDecl *decl) {
    const auto *condition = decl->getAssertExpr();
    return !ContainsSourceQuery(condition) ||
           Expression(condition, SourceConstant{condition});
  }
  bool VisitExpr(clang::Expr *expr) {
    return (DirectSpelling(expr->getBeginLoc()) &&
            DirectSpelling(expr->getEndLoc())) ||
           Fail(expr->getExprLoc(),
                "[C2TC-UNSUPPORTED] macro in an expression");
  }

private:
  bool DeducedTypeSpelling(clang::TypeLoc loc) {
    auto type = loc.getType().getDesugaredType(ctx_);
    if (type->isVariablyModifiedType() || type->isArrayType() ||
        type->isFunctionType())
      return Fail(loc.getBeginLoc(), "[C2TC-UNSUPPORTED] typeof requires a "
                                     "value type with a fixed layout");
    // The source expression is unevaluated. Use its deduced type directly.
    return Add(Tokens(loc.getSourceRange()), DeducedType{type}, 1);
  }

  bool DirectSpelling(clang::SourceLocation loc) const {
    return HasDirectSpelling(loc, ctx_.getSourceManager(), ctx_.getLangOpts());
  }

  static bool ContainsSourceQuery(const clang::Stmt *node) {
    return node &&
           (clang::isa<clang::UnaryExprOrTypeTraitExpr, clang::OffsetOfExpr,
                       clang::GenericSelectionExpr>(node) ||
            std::ranges::any_of(node->children(), ContainsSourceQuery));
  }

  bool NativeBoundary(const clang::FunctionDecl *fn) const {
    auto found = unit_.functions.find(fn->getCanonicalDecl());
    return found != unit_.functions.end() && found->second.native_boundary;
  }

  void RequireLayouts(const ExpressionChanges &expressions) {
    for (const auto &access : expressions.accesses) {
      if (access.union_member)
        RequireByteRepr(access.union_member->getType());
      if (!access.projection.empty() &&
          (access.kind == AccessKind::Address ||
           access.kind == AccessKind::Decay || access.union_member))
        RequireRecordLayout(access.record->getAsRecordDecl()->getDefinition());
    }
    for (const auto *initial : expressions.initializers)
      if (const auto *member = initial->getInitializedFieldInUnion())
        RequireByteRepr(member->getType());
    for (const auto &conversion : expressions.conversions) {
      if (conversion.target_byte_repr)
        RequireByteRepr(conversion.operation->getType()->getPointeeType());
      if (conversion.source_byte_repr)
        RequireByteRepr(
            conversion.operation->getSubExpr()->getType()->getPointeeType());
    }
    for (const auto &conversion : expressions.pointer_values) {
      if (conversion.source_byte_repr)
        RequireByteRepr(conversion.from->getPointeeType());
      if (conversion.target_byte_repr)
        RequireByteRepr(conversion.to->getPointeeType());
    }
    auto require_variadic = [&](clang::QualType type) {
      if (const auto *record = type->getAsRecordDecl())
        variadic_records_.insert(record->getDefinition());
    };
    for (const auto &op : expressions.va_operations)
      if (op.kind == VaOperationKind::Arg)
        require_variadic(op.cursor.operation->getType());
    for (const auto &call : expressions.function_calls)
      if (call.fixed_count &&
          !unit_.native_format_types.count(call.callee->getType()
                                               ->getPointeeType()
                                               .getCanonicalType()
                                               .getTypePtrOrNull()))
        for (auto *arg :
             llvm::drop_begin(call.operation->arguments(), *call.fixed_count))
          require_variadic(arg->getType());
    for (const auto &call : expressions.mapped)
      if (!call.function_value && call.rule->usesVaArgs())
        for (auto *arg :
             llvm::drop_begin(call.Arguments(), call.rule->params.size()))
          require_variadic(arg->getType());
  }

  void RequireByteRepr(clang::QualType type) {
    if (type->isConstantArrayType() || type->isIncompleteArrayType()) {
      RequireByteRepr(ctx_.getAsArrayType(type)->getElementType());
    } else if (auto *record = type->getAsRecordDecl()) {
      auto *definition = record->getDefinition();
      if (!definition || !byte_records_.insert(definition).second)
        return;
      RequireRecordLayout(definition);
      // Union storage holds the source bytes. Only a member access or
      // initializer requests the selected member's codec.
      if (definition->isUnion())
        return;
      for (auto *field : definition->fields())
        RequireByteRepr(field->getType());
    }
  }

  void RequireRecordLayout(const clang::RecordDecl *definition) {
    if (!record_layouts_.insert(definition).second)
      return;
    for (auto *field : definition->fields())
      if (auto *child = field->getType()->getAsRecordDecl())
        RequireRecordLayout(child->getDefinition());
  }

  bool OwnedRecord(const clang::RecordDecl &decl) const {
    return unit_.types.lookup(llvm_compat::CanonicalTagType(ctx_, &decl)) ==
           ValueRepresentation::OwnedRecord;
  }
  struct Entry {
    unsigned begin, end, depth;
    Rewrite rewrite;
  };

  bool AssignmentSequences(const ExpressionChanges &expressions,
                           llvm::DenseSet<const clang::Expr *> &grouped) {
    auto eligible = [&](const AccessInfo &access) {
      return access.kind == AccessKind::Write && !access.result_used &&
             access.path == AccessPath::Direct &&
             !access.place->getType().hasQualifiers() &&
             !access.place->getType()->isVoidPointerType() &&
             unit_.types.lookup(access.place->getType()) ==
                 ValueRepresentation::CheckedPointer;
    };
    std::vector<const clang::BinaryOperator *> candidates;
    for (const auto &access : expressions.accesses) {
      if (!eligible(access))
        continue;
      const clang::Stmt *node = access.operation;
      const clang::BinaryOperator *sequence = nullptr;
      while (const auto *parent = Parent(*node)) {
        if (auto *comma = clang::dyn_cast<clang::BinaryOperator>(parent);
            comma && comma->getOpcode() == clang::BO_Comma) {
          sequence = comma;
        } else if (!clang::isa<clang::ParenExpr>(parent) &&
                   !(clang::isa<clang::CastExpr>(parent) &&
                     clang::cast<clang::CastExpr>(parent)
                         ->getType()
                         ->isVoidType())) {
          break;
        }
        node = parent;
      }
      // TrustC can drop an owned pointer too early when a comma chain
      // swaps it on a later iteration. Sequence discarded statements just
      // like for-loop updates, leaving value-producing commas untouched.
      auto *loop = clang::dyn_cast_or_null<clang::ForStmt>(Parent(*node));
      if (sequence &&
          (Standalone(node) ||
           (loop && (node == loop->getInit() || node == loop->getInc()))) &&
          std::ranges::find(candidates, sequence) == candidates.end())
        candidates.push_back(sequence);
    }
    if (candidates.empty())
      return true;
    llvm::DenseMap<const clang::Expr *, const AccessInfo *> by_operation;
    for (const auto &access : expressions.accesses)
      by_operation.try_emplace(access.operation, &access);
    for (const auto *candidate : candidates) {
      AssignmentSequence sequence;
      auto collect = [&](auto &&self, const clang::Expr *expr) -> bool {
        expr = expr->IgnoreParens();
        if (const auto *cast = clang::dyn_cast<clang::CastExpr>(expr);
            cast && cast->getType()->isVoidType())
          return self(self, cast->getSubExpr());
        if (const auto *comma = clang::dyn_cast<clang::BinaryOperator>(expr);
            comma && comma->getOpcode() == clang::BO_Comma)
          return self(self, comma->getLHS()) && self(self, comma->getRHS());
        const auto *found = by_operation.lookup(expr);
        if ((!found || !eligible(*found)) &&
            !(clang::isa<clang::CallExpr>(expr) && expr->getType()->isVoidType()))
          return false;
        sequence.operations.push_back(expr);
        return true;
      };
      if (!collect(collect, candidate))
        continue;
      // Full-expression temporary owners keep their own lifetime boundary.
      auto contains = [&](auto &&self, const clang::Stmt *node,
                          const clang::Stmt *target) -> bool {
        return node == target ||
               std::ranges::any_of(node->children(), [&](const auto *child) {
                 return child && self(self, child, target);
               });
      };
      if (std::ranges::any_of(
              expressions.temporary_objects, [&](const auto &temporary) {
                return contains(contains, candidate, temporary.value);
              }))
        continue;
      for (const auto *operation : sequence.operations)
        grouped.insert(operation);
      if (!Expression(candidate, std::move(sequence)))
        return false;
    }
    return true;
  }

  bool Expressions(const ExpressionChanges &expressions) {
    llvm::DenseSet<const clang::Expr *> grouped;
    if (!AssignmentSequences(expressions, grouped))
      return false;
    std::vector<TemporaryStorage> temporaries;
    for (const auto &object : expressions.temporary_objects) {
      auto found = std::ranges::find(temporaries, object.full_expression,
                                     &TemporaryStorage::expression);
      if (found == temporaries.end())
        temporaries.push_back(
            {object.full_expression, {object.value}, object.result_used});
      else
        found->values.push_back(object.value);
    }
    for (auto &storage : temporaries)
      if (!Expression(storage.expression, storage, true))
        return false;
    for (auto op : expressions.accesses) {
      if (grouped.contains(op.operation)) {
        // The sequence owns the expression scope; each write keeps its block.
        // Use the exact expression range, without swallowing a for semicolon.
        op.standalone = true;
        if (!Expression(op.operation, op))
          return false;
      } else if (!AccessChange(std::move(op)))
        return false;
    }
    for (auto test : expressions.pointer_tests)
      if (!Expression(test.operation, test, test.operation == test.left))
        return false;
    for (auto op : expressions.pointer_math)
      if (!Expression(op.operation, op))
        return false;
    for (auto discard : expressions.discarded)
      if (!Expression(discard.expression, discard, true))
        return false;
    for (auto op : expressions.conversions) {
      const clang::Expr *expression = op.operation;
      if (op.operation->getCastKind() == clang::CK_NullToPointer &&
          unit_.types.lookup(op.operation->getType()) ==
              ValueRepresentation::CheckedPointer) {
        // The target constructor is already a primary expression. TrustC
        // can parse leading parentheses as a cast before a generic :: call.
        while (const auto *paren = clang::dyn_cast_or_null<clang::ParenExpr>(
                   Parent(*expression)))
          expression = paren;
      }
      if (!Expression(expression, op))
        return false;
    }
    for (const auto &op : expressions.mapped)
      if (!Expression(op.operation, &op))
        return false;
    for (const auto &op : expressions.format_calls)
      if (!Expression(op.operation, op))
        return false;
    for (const auto &test : expressions.ctype_tests)
      if (!Expression(test.operation, test))
        return false;
    for (const auto &call : expressions.boundary_uses)
      if (!Expression(call.operation, &call))
        return false;
    for (const auto &call : expressions.function_calls) {
      const auto *prototype = call.callee->getType()
                                  ->getPointeeType()
                                  .getCanonicalType()
                                  .getTypePtrOrNull();
      auto format = unit_.native_format_types.find(prototype);
      if (call.indirect && format != unit_.native_format_types.end()) {
        if (!Expression(call.operation, FormatCall{call.operation,
                                                   {format->second, {}},
                                                   call.result_used,
                                                   call.callee}))
          return false;
      } else if (!Expression(call.operation, call)) {
        return false;
      }
    }
    for (const auto &op : expressions.va_operations)
      if (!Expression(op.cursor.operation, op))
        return false;
    for (const auto &value : expressions.function_values)
      if (!Expression(value.operation, value))
        return false;
    for (auto *op : expressions.selections)
      if (!Expression(op, op))
        return false;
    for (auto *op : expressions.constants)
      if (!Expression(op, SourceConstant{op}))
        return false;
    for (auto *op : expressions.initializers)
      if (!Expression(op, op))
        return false;
    for (auto *literal : expressions.owned_literals)
      if (!Expression(literal, literal))
        return false;
    for (auto index : expressions.native_indices)
      if (!Expression(index.place, index))
        return false;
    for (auto size : expressions.variable_array_sizes)
      if (!Expression(size.operation, size))
        return false;
    for (const auto *op : expressions.comma_values)
      if (!Expression(op, op))
        return false;
    for (auto op : expressions.statement_expressions) {
      if (!Expression(op.operation, op))
        return false;
      if (op.value && !Expression(op.value, StatementResult{op.value}, true))
        return false;
    }
    return true;
  }

  const clang::Stmt *Parent(const clang::Stmt &stmt) const {
    auto parents = ctx_.getParents(stmt);
    return parents.size() == 1 ? parents[0].get<clang::Stmt>() : nullptr;
  }

  const clang::CompoundStmt *
  JumpTargetBlock(const clang::GotoStmt &jump) const {
    const clang::Stmt *parent = Parent(*jump.getLabel()->getStmt());
    while (clang::isa_and_nonnull<clang::LabelStmt>(parent) ||
           clang::isa_and_nonnull<clang::SwitchCase>(parent))
      parent = Parent(*parent);
    return clang::dyn_cast_or_null<clang::CompoundStmt>(parent);
  }

  bool NestedJump(const clang::GotoStmt &jump) const {
    const auto *target = JumpTargetBlock(jump);
    if (!target)
      return true;
    for (const clang::Stmt *scope = Parent(jump); scope; scope = Parent(*scope))
      if (scope == target)
        return false;
    return true;
  }

  bool HasNestedJump(const FunctionAnalysis &facts) const {
    return std::ranges::any_of(facts.jumps,
                               [&](auto *jump) { return NestedJump(*jump); });
  }

  bool Forward(const clang::GotoStmt &jump) const {
    return ctx_.getSourceManager().isBeforeInTranslationUnit(
        jump.getGotoLoc(), jump.getLabel()->getLocation());
  }

  // TrustC needs structured jumps to return an owned result through cleanup.
  bool CanKeepJumps(const FunctionAnalysis &facts) const {
    const auto result = unit_.types.lookup(facts.function->getReturnType());
    if (IsCheckedHandle(result) || result == ValueRepresentation::OwnedRecord)
      return false;
    return std::ranges::all_of(facts.jumps, [&](auto *jump) {
      return Forward(*jump) && KeepsOwners(facts, jump->getGotoLoc(),
                                           jump->getLabel()->getLocation());
    });
  }

  struct OwnerLifetime {
    const clang::Stmt *scope;
    clang::SourceLocation begin;
  };

  OwnerLifetime Lifetime(const ObjectInfo &object, bool moved = false) const {
    const auto *scope = object.hoist
                            ? static_cast<const clang::Stmt *>(object.hoist)
                            : Parent(*object.statement);
    return {scope, (object.hoist || moved) && scope
                       ? scope->getBeginLoc()
                       : object.decl->getBeginLoc()};
  }

  bool Active(OwnerLifetime lifetime, clang::SourceLocation location) const {
    return lifetime.scope && InScope(*lifetime.scope, location) &&
           !ctx_.getSourceManager().isBeforeInTranslationUnit(location,
                                                              lifetime.begin);
  }

  bool OwnsLocal(const ObjectInfo &object) const {
    return object.statement &&
           object.OwnsStorage(unit_.types.lookup(object.decl->getType()));
  }

  bool KeepsLiterals(const FunctionAnalysis &facts,
                     clang::SourceLocation source,
                     clang::SourceLocation target) const {
    return std::ranges::all_of(facts.literal_slots, [&](const auto &literal) {
      return InScope(*literal.scope, source) == InScope(*literal.scope, target);
    });
  }

  bool KeepsOwners(const FunctionAnalysis &facts, clang::SourceLocation source,
                   clang::SourceLocation target,
                   std::vector<const ObjectInfo *> *crossed = nullptr) const {
    for (const auto &object : facts.objects) {
      if (!OwnsLocal(object))
        continue;
      auto lifetime = Lifetime(object);
      if (Active(lifetime, source) == Active(lifetime, target))
        continue;
      if (!crossed || !Active(lifetime, target))
        return false;
      crossed->push_back(&object);
    }
    return KeepsLiterals(facts, source, target);
  }

  bool InScope(const clang::Stmt &scope, clang::SourceLocation location) const {
    const auto &sm = ctx_.getSourceManager();
    return !sm.isBeforeInTranslationUnit(location, scope.getBeginLoc()) &&
           sm.isBeforeInTranslationUnit(location, scope.getEndLoc());
  }

  bool NestedSwitch(const clang::SwitchStmt &selection) const {
    for (const auto *branch = selection.getSwitchCaseList(); branch;
         branch = branch->getNextSwitchCase()) {
      const auto *parent = Parent(*branch);
      while (
          clang::isa_and_nonnull<clang::SwitchCase, clang::LabelStmt>(parent))
        parent = Parent(*parent);
      if (parent != &selection && parent != selection.getBody())
        return true;
    }
    return false;
  }

  bool CanRouteNestedJumps(const FunctionAnalysis &facts) const {
    if (!HasNestedJump(facts) ||
        std::ranges::any_of(facts.switches, [&](auto *selection) {
          return NestedSwitch(*selection);
        }))
      return false;
    // TrustC requires forward labels and omits codegen cleanup on a goto.
    // Track live objects explicitly so each exit can consume its owners.
    for (const auto *jump : facts.jumps) {
      const auto source = jump->getGotoLoc();
      const auto target = jump->getLabel()->getLocation();
      if (!Forward(*jump) || !KeepsLiterals(facts, source, target))
        return false;
      for (const auto &object : facts.objects) {
        if (!OwnsLocal(object))
          continue;
        const auto lifetime = Lifetime(object);
        if (!Active(lifetime, source) && Active(lifetime, target) &&
            (object.hoist ||
             !clang::isa_and_nonnull<clang::CompoundStmt>(lifetime.scope)))
          return false;
      }
    }
    return true;
  }

  bool
  RouteNestedJumps(const FunctionAnalysis &facts,
                   llvm::DenseMap<const clang::Stmt *, ScopeStorage> &scopes) {
    for (const auto *jump : facts.jumps) {
      const auto source = jump->getGotoLoc();
      const auto target = jump->getLabel()->getLocation();
      for (const auto &object : facts.objects) {
        if (!OwnsLocal(object))
          continue;
        const auto lifetime = Lifetime(object);
        if (Active(lifetime, source) || !Active(lifetime, target))
          continue;
        auto &entry = scopes[lifetime.scope];
        if (!entry.case_entry)
          entry.case_entry = next_case_scope_++;
        if (!hoisted_.contains(object.decl) &&
            !HoistJumpDeclarations(*object.statement, facts, entry.hoisted))
          return false;
      }
    }

    const auto &sm = ctx_.getSourceManager();
    const auto before_decl = [&](const ObjectInfo *a, const ObjectInfo *b) {
      return sm.isBeforeInTranslationUnit(a->decl->getLocation(),
                                          b->decl->getLocation());
    };
    for (auto &[scope, storage] : scopes)
      std::ranges::sort(storage.hoisted, before_decl);

    const unsigned resume = next_case_switch_++;
    unsigned index = 0;
    for (const auto *jump : facts.jumps) {
      const auto source = jump->getGotoLoc();
      const auto target = jump->getLabel()->getLocation();
      auto entries = EntryScopes(scopes, source, target);
      RoutedGoto route{resume, index, std::nullopt, jump->getLabel(), {}};
      auto lifetime = [&](const ObjectInfo &object) {
        return Lifetime(object, hoisted_.contains(object.decl));
      };
      for (const auto &object : facts.objects)
        if (OwnsLocal(object) && Active(lifetime(object), source) &&
            !Active(lifetime(object), target))
          route.drops.push_back(&object);
      std::ranges::sort(route.drops, [&](const auto *a, const auto *b) {
        auto a_begin = lifetime(*a).begin;
        auto b_begin = lifetime(*b).begin;
        return a_begin == b_begin
                   ? before_decl(b, a)
                   : sm.isBeforeInTranslationUnit(b_begin, a_begin);
      });
      if (!entries.empty()) {
        route.entry = scopes[entries.front()].case_entry;
        AddScopeTransfers(scopes, entries, resume, index++, jump->getLabel());
      }
      if ((route.entry || !route.drops.empty()) &&
          !Add(StatementRange(*jump), std::move(route), 0))
        return false;
    }
    if (index)
      scopes[facts.function->getBody()].goto_resume = resume;
    return true;
  }

  bool
  PrepareCaseScopes(const FunctionAnalysis &facts,
                    const clang::SwitchStmt &selection,
                    const clang::SwitchCase &branch,
                    llvm::DenseMap<const clang::Stmt *, ScopeStorage> &scopes) {
    std::vector<const ObjectInfo *> crossed;
    if (!KeepsOwners(facts, selection.getSwitchLoc(), branch.getBeginLoc(),
                     &crossed))
      return Fail(
          branch.getBeginLoc(),
          "[C2TC-UNSUPPORTED] switch dispatch crosses a literal's lifetime");

    for (const auto *object : crossed) {
      const auto *scope = clang::dyn_cast_or_null<clang::CompoundStmt>(
          Parent(*object->statement));
      if (!scope)
        return Fail(object->decl->getLocation(),
                    "[C2TC-UNSUPPORTED] switch dispatch requires an enclosing "
                    "owner block");
      auto &entry = scopes[scope];
      if (!entry.case_entry) {
        for (const auto *jump : facts.jumps) {
          const bool enters =
              InScope(*scope, jump->getLabel()->getStmt()->getBeginLoc());
          const bool leaves = InScope(*scope, jump->getGotoLoc());
          if ((!leaves && enters) ||
              (leaves && !enters && !lowered_jumps_.contains(facts.function)))
            return Fail(jump->getGotoLoc(),
                        "[C2TC-UNSUPPORTED] jump bypasses a generated case "
                        "entry or cleanup");
        }
        entry.case_entry = next_case_scope_++;
      }
      if (!hoisted_.contains(object->decl)) {
        if (!HoistJumpDeclarations(*object->statement, facts, entry.hoisted))
          return false;
      } else if (std::ranges::find(entry.hoisted, object) ==
                 entry.hoisted.end()) {
        return Fail(object->decl->getLocation(),
                    "[C2TC-UNSUPPORTED] switch dispatch shares an owner "
                    "hoisted by another jump");
      }
    }
    return true;
  }

  std::vector<const clang::Stmt *>
  EntryScopes(const llvm::DenseMap<const clang::Stmt *, ScopeStorage> &scopes,
              clang::SourceLocation source,
              clang::SourceLocation target) const {
    const auto &sm = ctx_.getSourceManager();
    // Once a scope has an entry, every case entering it must initialize
    // its hoisted owners, including cases before the original declarations.
    std::vector<const clang::Stmt *> entries;
    for (const auto &[scope, storage] : scopes)
      if (storage.case_entry && !InScope(*scope, source) &&
          InScope(*scope, target))
        entries.push_back(scope);
    std::ranges::sort(entries, [&](const auto *a, const auto *b) {
      return sm.isBeforeInTranslationUnit(a->getBeginLoc(), b->getBeginLoc());
    });
    return entries;
  }

  void
  AddScopeTransfers(llvm::DenseMap<const clang::Stmt *, ScopeStorage> &scopes,
                    llvm::ArrayRef<const clang::Stmt *> entries,
                    unsigned resume, unsigned index,
                    const clang::LabelDecl *destination = nullptr) {
    for (size_t i = 0; i < entries.size(); ++i) {
      auto next = i + 1 == entries.size() ? std::nullopt
                                          : scopes[entries[i + 1]].case_entry;
      scopes[entries[i]].case_transfers.push_back(
          {resume, index, next, destination});
    }
  }

  void RouteCase(const clang::SwitchCase &branch,
                 llvm::DenseMap<const clang::Stmt *, ScopeStorage> &scopes,
                 NestedCaseSwitch &dispatch) {
    auto entries = EntryScopes(scopes, dispatch.selection->getSwitchLoc(),
                               branch.getBeginLoc());
    // Enter nested scopes at their start, creating their checked storage
    // before dispatching farther inward. Source initializers stay in place.
    const auto index = static_cast<unsigned>(dispatch.entries.size());
    dispatch.entries.push_back(
        entries.empty() ? std::nullopt : scopes[entries.front()].case_entry);
    AddScopeTransfers(scopes, entries, dispatch.id, index);
  }

  bool NestedCases(const FunctionAnalysis &facts,
                   llvm::DenseMap<const clang::Stmt *, ScopeStorage> &scopes) {
    auto continues_outside = [&](auto &&self, const clang::Stmt *stmt) -> bool {
      if (!stmt || Loop(stmt))
        return false;
      if (clang::isa<clang::ContinueStmt>(stmt))
        return true;
      return std::ranges::any_of(
          stmt->children(), [&](auto *child) { return self(self, child); });
    };
    for (const auto *selection : facts.switches) {
      if (!NestedSwitch(*selection))
        continue;
      if (jump_switches_.contains(selection) ||
          std::ranges::any_of(
              facts.jumps,
              [&](const auto *jump) {
                return !InScope(*selection, jump->getGotoLoc()) &&
                       InScope(*selection,
                               jump->getLabel()->getStmt()->getBeginLoc());
              }) ||
          continues_outside(continues_outside, selection->getBody()) ||
          std::ranges::any_of(facts.objects, [&](const auto &object) {
            return object.hoist == selection;
          }))
        return Fail(selection->getSwitchLoc(),
                    "[C2TC-UNSUPPORTED] nested switch case requires compatible "
                    "control scopes");
      NestedCaseSwitch dispatch{selection, next_case_switch_++, {}};
      for (const auto *branch = selection->getSwitchCaseList(); branch;
           branch = branch->getNextSwitchCase())
        if (!PrepareCaseScopes(facts, *selection, *branch, scopes))
          return false;
      for (const auto *branch = selection->getSwitchCaseList(); branch;
           branch = branch->getNextSwitchCase())
        RouteCase(*branch, scopes, dispatch);
      const bool reset =
          std::ranges::any_of(dispatch.entries, [](const auto &entry) {
            return entry.has_value();
          });
      unsigned index = 0;
      for (const auto *branch = selection->getSwitchCaseList(); branch;
           branch = branch->getNextSwitchCase(), ++index)
        if (!Add(Tokens({branch->getBeginLoc(), branch->getColonLoc()}),
                 NestedCaseLabel{dispatch.id, index, reset}, 0))
          return false;
      nested_case_switches_.insert(selection);
      if (!Add(StatementRange(*selection), std::move(dispatch), 2))
        return false;
    }
    return true;
  }

  // Leave intervening switches through their usual exits before continuing
  // the loop. TrustC must finish the scopes that hold the loop's owners.
  bool
  SwitchContinues(const FunctionAnalysis &facts,
                  llvm::DenseMap<const clang::Stmt *, ScopeStorage> &scopes) {
    if (facts.continues.empty() ||
        (facts.literal_slots.empty() &&
         std::ranges::none_of(facts.objects, [&](const auto &object) {
           return OwnsLocal(object);
         })))
      return true;
    llvm::DenseMap<const clang::SwitchStmt *, SwitchContinue> exits;
    for (const auto *statement : facts.continues) {
      if (routed_continues_.contains(statement))
        continue;
      std::vector<const clang::SwitchStmt *> switches;
      for (auto *parent = Parent(*statement); parent && !Loop(parent);
           parent = Parent(*parent))
        if (const auto *selection = clang::dyn_cast<clang::SwitchStmt>(parent))
          switches.push_back(selection);
      if (switches.empty())
        continue;
      if (!Add(StatementRange(*statement), SwitchContinue::Request, 0))
        return false;
      for (const auto *selection : switches)
        exits.try_emplace(selection, selection == switches.back()
                                         ? SwitchContinue::Resume
                                         : SwitchContinue::Propagate);
    }
    if (!exits.empty())
      scopes[facts.function->getBody()].owns_switch_continue = true;
    for (const auto &[selection, exit] : exits)
      if (!Add(StatementRange(*selection), exit, 0))
        return false;
    return true;
  }

  bool Loop(const clang::Stmt *stmt) const {
    return clang::isa<clang::ForStmt, clang::WhileStmt, clang::DoStmt>(stmt);
  }

  // 每个源循环或 switch 先离开自己的作用域，再向外层传递退出标记。
  bool Exits(const clang::Stmt *stmt, const clang::CompoundStmt &block,
             JumpRegion &region,
             llvm::DenseMap<const clang::Stmt *, JumpPropagation> &propagation,
             bool in_loop = false, bool in_switch = false) {
    if (clang::isa<clang::SwitchCase>(stmt) && !in_switch && !region.selection)
      return Fail(
          stmt->getBeginLoc(),
          "[C2TC-UNSUPPORTED] jump region crosses an outer switch case");
    const bool exit_break =
        !in_loop && !in_switch && clang::isa<clang::BreakStmt>(stmt);
    const bool exit_continue =
        !in_loop && clang::isa<clang::ContinueStmt>(stmt);
    if (exit_break || exit_continue) {
      if (exit_continue)
        routed_continues_.insert(clang::cast<clang::ContinueStmt>(stmt));
      region.exits_with_break |= exit_break;
      region.exits_with_continue |= exit_continue;
      for (auto *parent = Parent(*stmt); parent && parent != &block;
           parent = Parent(*parent))
        if (clang::isa<clang::SwitchStmt>(parent) && parent != region.selection)
          propagation[parent].control = region.id;
      return Add(StatementRange(*stmt), JumpExit{exit_break, region.id}, 0);
    }
    return std::ranges::all_of(stmt->children(), [&](const auto *child) {
      return !child ||
             Exits(child, block, region, propagation, in_loop || Loop(stmt),
                   in_switch || clang::isa<clang::SwitchStmt>(stmt));
    });
  }

  bool Hoist(const ObjectInfo &object, std::vector<const ObjectInfo *> &out) {
    auto type = object.decl->getType();
    while (auto *array = ctx_.getAsArrayType(type))
      type = array->getElementType();
    while (type->isPointerType())
      type = type->getPointeeType();
    if (auto *tag = type->getAsTagDecl();
        tag && tag->getDeclContext()->isFunctionOrMethod())
      return Fail(object.decl->getLocation(),
                  "[C2TC-UNSUPPORTED] hoisted storage depends on a local type "
                  "definition");
    hoisted_.insert(object.decl);
    out.push_back(&object);
    return true;
  }

  bool HoistJumpDeclarations(const clang::DeclStmt &group,
                             const FunctionAnalysis &facts,
                             std::vector<const ObjectInfo *> &owners) {
    for (auto *decl : group.decls()) {
      const auto *var = clang::dyn_cast<clang::VarDecl>(decl);
      const auto *object = var ? facts.FindObject(var) : nullptr;
      if (!object)
        return Fail(
            decl->getLocation(),
            "[C2TC-UNSUPPORTED] jump storage includes a type declaration");
      if (object->storage == ObjectStorage::ThreadLocal ||
          var->hasExternalStorage())
        continue;
      if (var->getStorageDuration() != clang::SD_Automatic)
        return Fail(var->getLocation(), "[C2TC-UNSUPPORTED] Cannot translate a "
                                        "jump across a managed static local.");
      if (!Hoist(*object, owners))
        return false;
    }
    return true;
  }

  const clang::Stmt *ChildIn(const clang::Stmt &statement,
                             const clang::CompoundStmt &block) const {
    for (auto *child = &statement; child; child = Parent(*child))
      if (Parent(*child) == &block)
        return child;
    return nullptr;
  }

  const clang::CompoundStmt *
  EnclosingBlock(const clang::Stmt &statement) const {
    for (auto *parent = Parent(statement); parent; parent = Parent(*parent))
      if (auto *block = clang::dyn_cast<clang::CompoundStmt>(parent))
        return block;
    return nullptr;
  }

  using JumpBlocks = llvm::MapVector<const clang::CompoundStmt *,
                                     std::vector<const clang::GotoStmt *>>;

  bool Jumps(const FunctionAnalysis &facts) {
    JumpBlocks regions;
    llvm::DenseMap<const clang::LabelDecl *, unsigned> ids;
    llvm::DenseMap<const clang::LabelDecl *, const clang::CompoundStmt *>
        blocks;
    llvm::DenseSet<const clang::LabelDecl *> lifted;
    for (auto *jump : facts.jumps) {
      const auto *label = jump->getLabel();
      const auto *original = JumpTargetBlock(*jump);
      auto at = blocks.try_emplace(label, original).first;
      auto *block = at->second;
      if (!block)
        block = EnclosingBlock(*label->getStmt());
      while (block && !ChildIn(*jump, *block))
        block = EnclosingBlock(*block);
      at->second = block;
      if (block != original)
        lifted.insert(label);
      if (!block)
        return Fail(jump->getGotoLoc(),
                    "[C2TC-UNSUPPORTED] jump target needs an enclosing block");
      ids.try_emplace(label, static_cast<unsigned>(ids.size() + 1));
    }
    for (const auto *jump : facts.jumps)
      regions[llvm_compat::DenseMapAt(blocks, jump->getLabel())].push_back(
          jump);

    for (const auto *label : lifted) {
      auto *block = llvm_compat::DenseMapAt(blocks, label);
      auto *child = ChildIn(*label->getStmt(), *block);
      if (!child ||
          !KeepsOwners(facts, child->getBeginLoc(), label->getLocation()))
        return Fail(label->getLocation(),
                    "[C2TC-UNSUPPORTED] nested goto entry crosses an owning "
                    "declaration");
      for (auto *scope = Parent(*label->getStmt()); scope != block;
           scope = Parent(*scope))
        if (const auto *nested = clang::dyn_cast<clang::CompoundStmt>(scope);
            nested && regions.count(nested))
          return Fail(label->getLocation(),
                      "[C2TC-UNSUPPORTED] nested goto crosses another lowered "
                      "jump region");
    }
    if (!lifted.empty())
      nested_jump_functions_.insert(facts.function);
    unsigned id = 0;
    for (const auto &[block, jumps] : regions)
      if (!JumpBlock(facts, *block, jumps, regions, ids, lifted, id++))
        return false;
    return true;
  }

  bool JumpBlock(const FunctionAnalysis &facts,
                 const clang::CompoundStmt &block,
                 llvm::ArrayRef<const clang::GotoStmt *> jumps,
                 const JumpBlocks &blocks,
                 const llvm::DenseMap<const clang::LabelDecl *, unsigned> &ids,
                 const llvm::DenseSet<const clang::LabelDecl *> &lifted,
                 unsigned id) {
    JumpRegion region;
    region.id = id;
    region.selection =
        clang::dyn_cast_or_null<clang::SwitchStmt>(Parent(block));
    auto first = region.selection ? block.body_begin() : block.body_end();
    llvm::DenseSet<const clang::LabelDecl *> targets;
    llvm::DenseMap<const clang::Stmt *, JumpPropagation> propagation;
    llvm::DenseMap<const clang::Stmt *, std::vector<JumpArmEntry>> entries;
    for (auto *jump : jumps) {
      const auto *label = jump->getLabel();
      if (targets.insert(label).second && lifted.contains(label)) {
        const auto *child = ChildIn(*label->getStmt(), block);
        entries[child].push_back({llvm_compat::DenseMapAt(ids, label), label});
        first = std::min(
            first, std::find(block.body_begin(), block.body_end(), child));
      }
      auto *root = static_cast<const clang::Stmt *>(jump);
      while (Parent(*root) != &block) {
        root = Parent(*root);
        if (!root)
          return Fail(jump->getGotoLoc(), "[C2TC-UNSUPPORTED] Cannot translate "
                                          "a jump into this nested block.");
        if (Loop(root)) {
          propagation[root].jump = true;
          propagation[LoopBody(*root)].jump = true;
        } else if (auto *compound = clang::dyn_cast<clang::CompoundStmt>(root);
                   clang::isa<clang::SwitchStmt>(root) ||
                   (compound && blocks.count(compound) &&
                    !clang::isa<clang::SwitchStmt>(Parent(*compound)))) {
          // A nested dispatcher consumes its own jumps and passes the rest
          // out to the surrounding arm. Check it before that arm continues.
          propagation[root].jump = true;
        }
      }
      first = std::min(first,
                       std::find(block.body_begin(), block.body_end(), root));
    }
    for (auto it = block.body_begin(); it != first; ++it) {
      auto *head = *it;
      while (auto *label = clang::dyn_cast<clang::LabelStmt>(head)) {
        if (targets.contains(label->getDecl())) {
          first = it;
          break;
        }
        head = label->getSubStmt();
      }
      if (it == first)
        break;
    }
    auto begin = (*first)->getBeginLoc();
    auto arm_begin = begin;
    JumpArm arm;
    unsigned matched = 0;
    auto finish_arm = [&](clang::SourceLocation end) {
      arm.body = clang::CharSourceRange::getCharRange(arm_begin, end);
      region.arms.push_back(std::exchange(arm, {}));
    };
    for (auto it = first; it != block.body_end(); ++it) {
      auto *head = *it;
      if (clang::isa<clang::LabelStmt>(head) ||
          (region.selection && clang::isa<clang::SwitchCase>(head))) {
        if (arm_begin != head->getBeginLoc())
          finish_arm(head->getBeginLoc());
        for (;;) {
          if (auto *label = clang::dyn_cast<clang::LabelStmt>(head)) {
            if (targets.contains(label->getDecl()) &&
                !lifted.contains(label->getDecl())) {
              arm.labels.push_back(
                  llvm_compat::DenseMapAt(ids, label->getDecl()));
              ++matched;
            }
            head = label->getSubStmt();
          } else if (auto *branch = clang::dyn_cast<clang::SwitchCase>(head);
                     branch && region.selection) {
            arm.cases.push_back(branch);
            head = branch->getSubStmt();
          } else {
            break;
          }
        }
        arm_begin = head->getBeginLoc();
      }
      if (auto entry = entries.find(*it); entry != entries.end()) {
        if (arm_begin != head->getBeginLoc())
          finish_arm(head->getBeginLoc());
        arm_begin = head->getBeginLoc();
        arm.entries = std::move(entry->second);
        for (const auto &target : arm.entries) {
          arm.labels.push_back(target.id);
          ++matched;
        }
      }
      if (const auto *group = clang::dyn_cast<clang::DeclStmt>(head))
        if (!HoistJumpDeclarations(*group, facts, region.hoisted))
          return false;
      if (!Exits(head, block, region, propagation, false, false))
        return false;
    }
    if (matched != targets.size())
      return Fail(
          begin, "[C2TC-UNSUPPORTED] jump targets require one enclosing block");
    auto end = block.getRBracLoc();
    finish_arm(end);
    for (auto *jump : jumps)
      if (!Add(clang::tooling::getExtendedRange(*jump, clang::tok::semi, ctx_),
               JumpTo{llvm_compat::DenseMapAt(ids, jump->getLabel()),
                      lifted.contains(jump->getLabel())},
               0))
        return false;
    for (auto [statement, change] : propagation)
      if (!Add(StatementRange(*statement), change, 0))
        return false;
    if (region.selection)
      jump_switches_.insert(region.selection);
    auto range = region.selection
                     ? StatementRange(*region.selection)
                     : clang::CharSourceRange::getCharRange(begin, end);
    return Add(range, std::move(region), 2);
  }

  const clang::Stmt *LoopBody(const clang::Stmt &loop) const {
    if (auto *node = clang::dyn_cast<clang::ForStmt>(&loop))
      return node->getBody();
    if (auto *node = clang::dyn_cast<clang::WhileStmt>(&loop))
      return node->getBody();
    return clang::cast<clang::DoStmt>(loop).getBody();
  }

  bool Globals() {
    // Consecutive file-scope declarators in one C declaration share a start.
    const clang::VarDecl *last = nullptr;
    GlobalDeclarations group;
    auto flush = [&] {
      if (!last)
        return true;
      auto range =
          clang::tooling::getExtendedRange(*last, clang::tok::semi, ctx_);
      return Add(range, std::exchange(group, {}), 0);
    };
    for (auto *decl : ctx_.getTranslationUnitDecl()->decls()) {
      auto *var = clang::dyn_cast<clang::VarDecl>(decl);
      if (!var || var->isImplicit() ||
          ctx_.getSourceManager().getFileID(var->getLocation()) != unit_.input)
        continue;
      auto object = unit_.globals.find(var->getCanonicalDecl());
      const auto *definition = object != unit_.globals.end() &&
                                       var == object->second.definition
                                   ? &object->second
                                   : nullptr;
      if (definition && !Expressions(definition->initializer))
        return false;
      // TrustC synchronizes native scalar atomics. Preserve their shared
      // storage and native access expression instead of using a TLS owner.
      if (var->getType()->isAtomicType()) {
        if (!flush())
          return false;
        last = nullptr;
        continue;
      }
      if (tag_begins_.contains(var->getTypeSpecStartLoc())) {
        auto element = ctx_.getBaseElementType(var->getType());
        auto *record = element->getAsRecordDecl();
        if (!element->isEnumeralType() &&
            (!record || !records_.contains(record)))
          return Fail(var->getBeginLoc(), "[C2TC-UNSUPPORTED] rewritten global "
                                          "declaration also defines a type");
      }
      if (last && last->getBeginLoc() != var->getBeginLoc() && !flush())
        return false;
      group.declarations.push_back({var, definition});
      last = var;
    }
    return flush();
  }

  bool FunctionPrototypes() {
    for (const auto &[_, group] : prototypes_) {
      std::vector<Signature> signatures;
      for (const auto *decl : group)
        signatures.push_back({.decl = decl, .rebuild_declarator = true});
      auto range = clang::tooling::getExtendedRange(*group.back(),
                                                    clang::tok::semi, ctx_);
      if (!Add(range, std::move(signatures), 0))
        return false;
    }
    return true;
  }

  llvm::DenseMap<clang::SourceLocation,
                 std::vector<const clang::FunctionDecl *>>
      prototypes_;

  clang::CharSourceRange StatementRange(const clang::Stmt &stmt) const {
    const clang::Stmt *tail = &stmt;
    while (true) {
      if (auto *nested = clang::dyn_cast<clang::ForStmt>(tail))
        tail = nested->getBody();
      else if (auto *nested = clang::dyn_cast<clang::WhileStmt>(tail))
        tail = nested->getBody();
      else if (auto *branch = clang::dyn_cast<clang::IfStmt>(tail))
        tail = branch->getElse() ? branch->getElse() : branch->getThen();
      else if (auto *selection = clang::dyn_cast<clang::SwitchStmt>(tail))
        tail = selection->getBody();
      else if (auto *label = clang::dyn_cast<clang::LabelStmt>(tail))
        tail = label->getSubStmt();
      else if (auto *branch = clang::dyn_cast<clang::SwitchCase>(tail))
        tail = branch->getSubStmt();
      else
        break;
    }
    if (clang::isa<clang::CompoundStmt, clang::DeclStmt, clang::NullStmt>(tail))
      return Tokens(stmt.getSourceRange());
    return clang::tooling::getExtendedRange(stmt, clang::tok::semi, ctx_);
  }

  bool Scopes(const FunctionAnalysis &body,
              llvm::DenseMap<const clang::Stmt *, ScopeStorage> scopes) {
    llvm::DenseSet<const clang::VarDecl *> cached;
    for (auto *use : body.cached_global_uses) {
      cached_global_uses_.insert(use);
      auto *decl = clang::cast<clang::VarDecl>(use->getDecl());
      if (cached.insert(decl->getCanonicalDecl()).second)
        scopes[body.function->getBody()].global_caches.push_back(decl);
    }
    if (body.owns_varargs)
      scopes[body.function->getBody()].owns_varargs = true;
    if (lowered_jumps_.contains(body.function))
      scopes[body.function->getBody()].owns_jump = true;
    if (nested_jump_functions_.contains(body.function))
      scopes[body.function->getBody()].owns_nested_jump = true;
    for (auto *param : body.function->parameters()) {
      if (body.FindObject(param)->storage == ObjectStorage::Managed)
        scopes[body.function->getBody()].managed.push_back(param);
      if (param->getType()->isPointerType() &&
          param->getType()->getPointeeType()->isVariableArrayType())
        scopes[body.function->getBody()].rows.push_back(param);
    }
    for (auto [literal, scope] : body.literal_slots)
      scopes[scope].literals.push_back(literal);
    for (const auto &object : body.objects)
      if (object.hoist && !jump_switches_.contains(object.hoist))
        if (!Hoist(object, scopes[object.hoist].hoisted))
          return false;
    // The target's switch scope also covers its selector. Keep any
    // temporary declarations from translated selector expressions outside it.
    for (const auto *selection : body.switches)
      if (!jump_switches_.contains(selection) &&
          !nested_case_switches_.contains(selection) &&
          HasScopedExpression(*selection->getCond(), body.expressions))
        scopes[selection].selector = selection->getCond();
    for (auto &[scope, storage] : scopes) {
      storage.block_preamble = clang::isa<clang::CompoundStmt>(scope);
      if (!storage.block_preamble &&
          std::ranges::any_of(storage.hoisted, [](const auto *object) {
            return object->storage == ObjectStorage::Managed;
          }))
        storage.selector = clang::cast<clang::SwitchStmt>(scope)->getCond();
      auto range = storage.block_preamble ? Tokens(scope->getBeginLoc())
                                          : StatementRange(*scope);
      if (!Add(range, std::move(storage), 1))
        return false;
    }
    return true;
  }

  bool Objects(const FunctionAnalysis &body) {
    llvm::DenseSet<const clang::DeclStmt *> groups;
    bool has_owned = body.owns_varargs || !body.literal_slots.empty();
    for (const auto &object : body.objects) {
      auto type = unit_.types.find(object.decl->getType());
      if (type == unit_.types.end())
        return Fail(
            object.decl->getLocation(),
            "[C2TC-INTERNAL] Missing type information for a managed object.");
      const bool owning = object.OwnsStorage(type->second);
      const bool initialize_only = hoisted_.contains(object.decl);
      if (initialize_only && object.decl->getType()->isVariableArrayType())
        return Fail(object.decl->getLocation(),
                    "[C2TC-UNSUPPORTED] variable-length array lifetime "
                    "requires its original scope");
      if (!owning && object.storage == ObjectStorage::Direct &&
          !initialize_only &&
          type->second != ValueRepresentation::FunctionPointer)
        continue;
      has_owned |= owning;
      auto *group = object.statement;
      if (!group)
        continue;
      if (!groups.insert(group).second)
        continue;
      auto parents = ctx_.getParents(*group);
      if (parents.size() != 1)
        return Fail(
            group->getBeginLoc(),
            "[C2TC-UNSUPPORTED] owned declaration requires a supported block");
      if (std::ranges::any_of(group->decls(), [](auto *decl) {
            return !clang::isa<clang::VarDecl, clang::RecordDecl>(decl);
          }))
        return Fail(
            group->getBeginLoc(),
            "[C2TC-UNSUPPORTED] rewritten object group also defines a type");
      ObjectDeclarations declarations;
      declarations.initialize_only = initialize_only;
      // Visit this declaration's siblings in source order, including native
      // variables that share the same type spelling with a managed object.
      for (const auto *decl : group->decls()) {
        const auto *var = clang::dyn_cast<clang::VarDecl>(decl);
        if (!var)
          continue;
        const auto *item = body.FindObject(var);
        if (!item)
          return Fail(var->getLocation(),
                      "[C2TC-INTERNAL] Missing object in declaration group.");
        if (const auto *init = var->getInit()) {
          const auto &sm = ctx_.getSourceManager();
          if (std::ranges::any_of(item->uses, [&](const auto *ref) {
                return !sm.isBeforeInTranslationUnit(ref->getLocation(),
                                                     init->getBeginLoc()) &&
                       !sm.isBeforeInTranslationUnit(init->getEndLoc(),
                                                     ref->getLocation());
              }))
            return Fail(init->getBeginLoc(),
                        "[C2TC-UNSUPPORTED] self reference in a rewritten "
                        "initializer");
        }
        declarations.objects.push_back(item);
      }
      if (auto *loop = parents[0].get<clang::ForStmt>())
        if (!Add(StatementRange(*loop), loop, 2))
          return false;
      if (!Add(Tokens(group->getSourceRange()), std::move(declarations), 0))
        return false;
    }
    for (auto *ret : body.returns) {
      if (!has_owned && !HasScopedExpression(*ret, body.expressions))
        continue;
      auto *block = clang::dyn_cast_or_null<clang::CompoundStmt>(Parent(*ret));
      const bool wrap =
          !block || clang::isa_and_nonnull<clang::SwitchStmt>(Parent(*block));
      auto range = wrap ? StatementRange(*ret) : Tokens(ret->getSourceRange());
      if (!Add(range, ReturnValue{ret, wrap}, 2))
        return false;
    }
    return true;
  }

  // TrustC checks cleanup of GNU expression temporaries before a direct return.
  // Evaluate a scoped update as its own statement before leaving the function.
  bool HasScopedExpression(const clang::Stmt &statement,
                           const ExpressionChanges &expressions) const {
    const auto &sm = ctx_.getSourceManager();
    auto contains = [&](const clang::Expr *expr) {
      return !sm.isBeforeInTranslationUnit(expr->getBeginLoc(),
                                           statement.getBeginLoc()) &&
             !sm.isBeforeInTranslationUnit(statement.getEndLoc(),
                                           expr->getEndLoc());
    };
    return std::ranges::any_of(
               expressions.owned_literals,
               [&](const auto *literal) { return contains(literal); }) ||
           std::ranges::any_of(
               expressions.mapped,
               [&](const auto &call) { return contains(call.operation); }) ||
           std::ranges::any_of(
               expressions.format_calls,
               [&](const auto &call) { return contains(call.operation); }) ||
           std::ranges::any_of(
               expressions.function_calls,
               [&](const auto &call) { return contains(call.operation); }) ||
           std::ranges::any_of(
               expressions.va_operations,
               [&](const auto &op) { return contains(op.cursor.operation); }) ||
           std::ranges::any_of(expressions.comma_values, contains) ||
           std::ranges::any_of(
               expressions.statement_expressions,
               [&](const auto &op) { return contains(op.operation); }) ||
           std::ranges::any_of(expressions.accesses, [&](const auto &access) {
             return contains(access.operation) &&
                    (access.bit_field || access.follow_pointer_field ||
                     access.path == AccessPath::TemporaryRecord ||
                     access.path == AccessPath::TemporaryObject ||
                     (access.path == AccessPath::FixedArrayElement &&
                      access.receiver == AccessReceiver::Slot) ||
                     (access.path != AccessPath::Direct &&
                      !access.projection.empty() &&
                      (access.path == AccessPath::StaticObject ||
                       access.ClassifyFieldAccess(unit_.types) ==
                           FieldAccessKind::None)) ||
                     (access.path != AccessPath::Direct &&
                      (access.kind == AccessKind::Write ||
                       access.kind == AccessKind::ReadWrite)));
           });
  }

  static clang::CharSourceRange Tokens(clang::SourceRange range) {
    return clang::CharSourceRange::getTokenRange(range);
  }
  bool Standalone(const clang::Stmt *expr) const {
    auto *parent = Parent(*expr);
    if (!parent)
      return false;
    if (auto *branch = clang::dyn_cast<clang::IfStmt>(parent))
      return expr == branch->getThen() || expr == branch->getElse();
    if (auto *loop = clang::dyn_cast<clang::ForStmt>(parent))
      return expr == loop->getBody();
    if (auto *loop = clang::dyn_cast<clang::WhileStmt>(parent))
      return expr == loop->getBody();
    if (auto *loop = clang::dyn_cast<clang::DoStmt>(parent))
      return expr == loop->getBody();
    if (auto *label = clang::dyn_cast<clang::LabelStmt>(parent))
      return expr == label->getSubStmt();
    if (auto *branch = clang::dyn_cast<clang::SwitchCase>(parent))
      return expr == branch->getSubStmt();
    return clang::isa<clang::CompoundStmt>(parent);
  }

  bool AccessChange(AccessInfo access) {
    if (!access.result_used &&
        (access.path != AccessPath::Direct ||
         access.place->getType()->isPointerType()) &&
        (access.kind == AccessKind::Write ||
         access.kind == AccessKind::ReadWrite)) {
      auto *expr = access.operation;
      access.standalone = Standalone(expr);
      if (access.standalone)
        return Add(
            clang::tooling::getExtendedRange(*expr, clang::tok::semi, ctx_),
            access, 2);
    }
    return Expression(access.operation, access);
  }
  bool Fail(clang::SourceLocation loc, const char *message) {
    error_ = llvm::createStringError(
        llvm::inconvertibleErrorCode(), "%s: %s",
        loc.printToString(ctx_.getSourceManager()).c_str(), message);
    return false;
  }
  bool Name(const clang::NamedDecl *decl, clang::SourceLocation loc) {
    if (ctx_.getSourceManager().getFileID(decl->getLocation()) != unit_.input)
      return Fail(
          loc,
          "[C2TC-UNSUPPORTED] name refers to a declaration outside the input");
    // A tag definition and the corresponding TypeLoc can share its name token.
    if (!name_locations_.insert(loc).second)
      return true;
    return Add(Tokens(loc),
               clang::cast<clang::NamedDecl>(decl->getCanonicalDecl()),
               UINT_MAX);
  }
  unsigned ExpressionDepth(const clang::DynTypedNode &node) {
    // Clang shares initializer expressions between the semantic and spelled
    // lists. The longest parent chain still orders every enclosing edit first.
    unsigned parent_depth = 0;
    for (const auto &parent : ctx_.getParents(node))
      parent_depth = std::max(parent_depth, ExpressionDepth(parent));
    return parent_depth + 2;
  }
  bool Expression(const clang::Expr *expr, Change change,
                  bool wraps_expression = false) {
    unsigned depth = ExpressionDepth(clang::DynTypedNode::create(*expr));
    return Add(Tokens(expr->getSourceRange()), change,
               depth - wraps_expression);
  }
  bool Add(clang::CharSourceRange range, Change change, unsigned depth) {
    auto located = source_.Locate(range);
    if (!located) {
      auto detail = llvm::toString(located.takeError());
      error_ = llvm::createStringError(
          llvm::inconvertibleErrorCode(), "%s: %s",
          range.getBegin().printToString(ctx_.getSourceManager()).c_str(),
          detail.c_str());
      return false;
    }
    if (located->file != unit_.input)
      return Fail(range.getBegin(),
                  "[C2TC-INTERNAL] edit is outside the input file");
    const auto begin = located->bytes.getOffset();
    entries_.push_back({begin,
                        begin + located->bytes.getLength(),
                        depth,
                        {range, change, {}}});
    return true;
  }
  Rewrite Take(size_t &i) {
    auto entry = std::move(entries_[i++]);
    while (i < entries_.size() && entries_[i].begin < entry.end &&
           entries_[i].end <= entry.end)
      entry.rewrite.children.push_back(Take(i));
    return std::move(entry.rewrite);
  }

  const UnitAnalysis &unit_;
  SharedHeaderUses *shared_ = nullptr;
  const Source &source_;
  clang::ASTContext &ctx_;
  llvm::DenseSet<clang::SourceLocation> name_locations_;
  llvm::DenseSet<const clang::EnumDecl *> enums_;
  llvm::DenseSet<const clang::Stmt *> unreachable_branches_;
  llvm::DenseSet<const clang::ContinueStmt *> routed_continues_;
  llvm::DenseSet<const clang::SwitchStmt *> jump_switches_;
  llvm::DenseSet<const clang::SwitchStmt *> nested_case_switches_;
  llvm::DenseSet<const clang::FunctionDecl *> lowered_jumps_;
  llvm::DenseSet<const clang::FunctionDecl *> routed_jumps_;
  llvm::DenseSet<const clang::FunctionDecl *> nested_jump_functions_;
  unsigned next_case_switch_ = 0;
  unsigned next_case_scope_ = 0;
  llvm::DenseSet<const clang::RecordDecl *> records_;
  llvm::DenseSet<const clang::RecordDecl *> required_records_;
  llvm::DenseSet<const clang::RecordDecl *> record_layouts_;
  llvm::DenseSet<const clang::RecordDecl *> byte_records_;
  llvm::DenseSet<const clang::DeclRefExpr *> cached_global_uses_;
  llvm::DenseSet<const clang::RecordDecl *> variadic_records_;
  std::vector<Entry> entries_;
  llvm::DenseSet<clang::SourceLocation> tag_begins_;
  llvm::DenseSet<clang::SourceLocation> embedded_record_begins_;
  llvm::DenseSet<clang::SourceLocation> array_extents_;
  llvm::DenseSet<clang::SourceLocation> function_fields_;
  llvm::DenseSet<clang::SourceLocation> pointer_typedefs_;
  llvm::DenseSet<const clang::VarDecl *> hoisted_;
  llvm::Error error_ = llvm::Error::success();
};
} // namespace

llvm::Expected<UnitPlan> BuildUnitPlan(const UnitAnalysis &unit,
                                       const Source &source,
                                       clang::ASTContext &context,
                                       SharedHeaderUses *shared) {
  return PlanBuilder(unit, source, context).Run(shared);
}

} // namespace cpp2rust::converter2
