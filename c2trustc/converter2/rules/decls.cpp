// Copyright (c) 2022-present INESC-ID.
// Distributed under the MIT license that can be found in the LICENSE file.

#include "converter2/rules/decls.h"

#include <clang/AST/DeclTemplate.h>
#include <clang/AST/ExprCXX.h>
#include <clang/Sema/Template.h>
#include <clang/Sema/TemplateDeduction.h>
#include <llvm/ADT/SmallVector.h>
#include <llvm/Config/llvm-config.h>

#include <cassert>
#include <optional>
#include <vector>

#include "converter2/ast_helpers.h"

namespace cpp2rust::converter2::RuleDecls {

const clang::Expr *SkipImplicit(const clang::Expr *expr) {
  while (true) {
    expr = expr->IgnoreParens();
    if (auto full = llvm::dyn_cast<clang::FullExpr>(expr)) {
      expr = full->getSubExpr();
    } else if (auto temporary =
                   llvm::dyn_cast<clang::MaterializeTemporaryExpr>(expr)) {
      expr = temporary->getSubExpr();
    } else if (auto bind = llvm::dyn_cast<clang::CXXBindTemporaryExpr>(expr)) {
      expr = bind->getSubExpr();
    } else if (auto cast = llvm::dyn_cast<clang::ImplicitCastExpr>(expr)) {
      expr = cast->getSubExpr();
    } else if (auto construct = llvm::dyn_cast<clang::CXXConstructExpr>(expr);
               construct && construct->isElidable()) {
      expr = construct->getArg(0);
    } else {
      return expr;
    }
  }
}

const clang::Expr *GetReturned(const clang::FunctionDecl *rule) {
  auto body = llvm::dyn_cast_or_null<clang::CompoundStmt>(rule->getBody());
  if (!body || body->size() != 1)
    return nullptr;
  const auto *stmt = *body->body_begin();
  const auto *ret = llvm::dyn_cast<clang::ReturnStmt>(stmt);
  if (!ret)
    return rule->getReturnType()->isVoidType()
               ? llvm::dyn_cast<clang::Expr>(stmt)
               : nullptr;
  const auto *returned = ret->getRetValue();
  if (!returned)
    return nullptr;
  auto construct =
      llvm::dyn_cast<clang::CXXConstructExpr>(SkipImplicit(returned));
  if (construct && construct->getConstructor()->isCopyOrMoveConstructor() &&
      construct->getConstructor()->isTrivial()) {
    return construct->getArg(0);
  }
  return returned;
}

std::optional<std::vector<clang::TemplateArgument>>
DeduceFromType(clang::Sema &sema, clang::TemplateParameterList *params,
               clang::QualType pattern, clang::QualType actual) {
  SemaTrial trial(sema);
#if LLVM_VERSION_MAJOR == 15
  auto &ctx = sema.Context;
  if (!pattern->isDependentType()) {
    if (!ctx.hasSameType(pattern, actual))
      return std::nullopt;
    return std::vector<clang::TemplateArgument>(params->size());
  }

  // Clang 15 exposes deduction from a type through partial specializations.
  // Model template<class> struct Matcher and Matcher<Pattern> off the AST.
  auto loc = params->getTemplateLoc();
  auto *scope = ctx.getTranslationUnitDecl();
  clang::LocalInstantiationScope instantiation(sema);
  const clang::MultiLevelTemplateArgumentList substitutions;
  auto *copied = sema.SubstTemplateParams(params, scope, substitutions);
  if (!copied || trial.failed())
    return std::nullopt;
  constexpr auto tag = clang::TTK_Struct;
  auto *name = &ctx.Idents.get("__c2tc_type_pattern");
  auto *record = clang::CXXRecordDecl::Create(ctx, tag, scope, loc, loc, name);
  clang::NamedDecl *param = clang::TemplateTypeParmDecl::Create(
      ctx, record, loc, loc, 0, 0, nullptr, true, false);
  auto *primary_params =
      clang::TemplateParameterList::Create(ctx, loc, loc, param, loc, nullptr);
  auto *primary = clang::ClassTemplateDecl::Create(ctx, scope, loc, name,
                                                   primary_params, record);
  record->setDescribedClassTemplate(primary);

  const clang::TemplateArgument argument(pattern.getCanonicalType());
  clang::TemplateArgumentListInfo written(loc, loc);
  written.addArgument({clang::TemplateArgument(pattern),
                       ctx.getTrivialTypeSourceInfo(pattern, loc)});
  const auto injected = ctx.getCanonicalTemplateSpecializationType(
      clang::TemplateName(primary), argument);
  auto *partial = clang::ClassTemplatePartialSpecializationDecl::Create(
      ctx, tag, scope, loc, loc, copied, primary, argument, written, injected,
      nullptr);
  const clang::TemplateArgument target(actual.getCanonicalType());
  const clang::TemplateArgumentList arguments(
      clang::TemplateArgumentList::OnStack, target);
  clang::sema::TemplateDeductionInfo info(loc);
  if (sema.DeduceTemplateArguments(partial, arguments, info) !=
          clang::Sema::TDK_Success ||
      trial.failed())
    return std::nullopt;
  const auto deduced = info.take()->asArray();
  return std::vector<clang::TemplateArgument>(deduced.begin(), deduced.end());
#else
  llvm::SmallVector<clang::DeducedTemplateArgument, 4> deduced(params->size());
  clang::sema::TemplateDeductionInfo info(params->getTemplateLoc());
  if (sema.DeduceTemplateArguments(params, clang::TemplateArgument(pattern),
                                   clang::TemplateArgument(actual), info,
                                   deduced, /*NumberOfArgumentsMustMatch=*/
                                   true) !=
          clang::TemplateDeductionResult::Success ||
      trial.failed()) {
    return std::nullopt;
  }
  for (unsigned i = 0; i < deduced.size(); ++i) {
    auto nttp =
        llvm::dyn_cast<clang::NonTypeTemplateParmDecl>(params->getParam(i));
    if (nttp && !nttp->getType()->isDependentType() &&
        deduced[i].getKind() == clang::TemplateArgument::Integral) {
      deduced[i] = clang::TemplateArgument(
          sema.Context, deduced[i].getAsIntegral(), nttp->getType());
    }
  }
  return std::vector<clang::TemplateArgument>(deduced.begin(), deduced.end());
#endif
}

bool IsInternal(const clang::NamedDecl *decl) {
  if (decl->getAccess() == clang::AS_private ||
      decl->getAccess() == clang::AS_protected) {
    return true;
  }
  auto &opts = decl->getASTContext().getLangOpts();
  if (decl->isReserved(opts) != clang::ReservedIdentifierStatus::NotReserved) {
    return true;
  }
  for (auto context = decl->getDeclContext(); context;
       context = context->getParent()) {
    if (context->isInlineNamespace()) {
      continue;
    }
    auto named = llvm::dyn_cast<clang::NamedDecl>(context);
    if (named && named->getIdentifier() &&
        named->isReserved(opts) !=
            clang::ReservedIdentifierStatus::NotReserved) {
      return true;
    }
  }
  return false;
}

static bool IsRuleSugar(const clang::Type *type) {
#if LLVM_VERSION_MAJOR == 15
  return llvm::isa<clang::TypedefType>(type);
#else
  return llvm::isa<clang::TypedefType, clang::PredefinedSugarType>(type);
#endif
}

clang::QualType PeelSugar(clang::ASTContext &ctx, clang::QualType type) {
  while (!IsRuleSugar(type.getTypePtr()) &&
         type != type.getSingleStepDesugaredType(ctx)) {
    type = type.getSingleStepDesugaredType(ctx);
  }
  return type;
}

const clang::Type *GetSugar(clang::QualType type) {
  if (auto typeof_type =
          llvm::dyn_cast<clang::TypeOfExprType>(type.getTypePtr())) {
    type = typeof_type->getUnderlyingExpr()->getType();
  }
  if (IsRuleSugar(type.getTypePtr())) {
    return type.getTypePtr();
  }
  return nullptr;
}

clang::QualType SkipInternalTypedefs(clang::ASTContext &ctx,
                                     clang::QualType use) {
  auto cvr = use.getLocalCVRQualifiers();
  auto type = PeelSugar(ctx, use);
  while (auto typedef_type =
             llvm::dyn_cast<clang::TypedefType>(type.getTypePtr())) {
    auto decl = typedef_type->getDecl();
    if (!IsInternal(decl) && !IsUserDefinedDecl(decl)) {
      break;
    }
    type = PeelSugar(ctx, typedef_type->desugar());
    cvr |= type.getLocalCVRQualifiers();
  }
  return type.withCVRQualifiers(cvr);
}

const clang::TypedefNameDecl *SpelledTypedef(clang::ASTContext &ctx,
                                             clang::QualType use) {
  auto sugar = GetSugar(PeelSugar(ctx, use));
  auto typedef_type = llvm::dyn_cast_or_null<clang::TypedefType>(sugar);
  return typedef_type ? typedef_type->getDecl() : nullptr;
}

} // namespace cpp2rust::converter2::RuleDecls
