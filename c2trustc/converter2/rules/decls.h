#pragma once

// Copyright (c) 2022-present INESC-ID.
// Distributed under the MIT license that can be found in the LICENSE file.

#include <clang/AST/Decl.h>
#include <clang/AST/DeclTemplate.h>
#include <clang/AST/Expr.h>
#include <clang/AST/TemplateBase.h>
#include <clang/AST/Type.h>
#include <clang/Basic/Diagnostic.h>
#include <clang/Basic/SourceManager.h>
#include <clang/Sema/Sema.h>

#include <optional>
#include <vector>

namespace cpp2rust::converter2::RuleDecls {
const clang::Expr *SkipImplicit(const clang::Expr *expr);

const clang::Expr *GetReturned(const clang::FunctionDecl *rule);

std::optional<std::vector<clang::TemplateArgument>>
DeduceFromType(clang::Sema &sema, clang::TemplateParameterList *params,
               clang::QualType pattern, clang::QualType actual);

bool IsInternal(const clang::NamedDecl *decl);

clang::QualType PeelSugar(clang::ASTContext &ctx, clang::QualType type);

const clang::Type *GetSugar(clang::QualType type);

clang::QualType SkipInternalTypedefs(clang::ASTContext &ctx,
                                     clang::QualType use);

const clang::TypedefNameDecl *SpelledTypedef(clang::ASTContext &ctx,
                                             clang::QualType use);

} // namespace cpp2rust::converter2::RuleDecls
