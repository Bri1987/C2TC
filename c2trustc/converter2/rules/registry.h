#pragma once

// Copyright (c) 2022-present INESC-ID.
// Distributed under the MIT license that can be found in the LICENSE file.

#include <clang/Sema/Sema.h>
#include <llvm/Support/JSON.h>

#include <filesystem>
#include <string>
#include <unordered_map>

#include "converter2/rules/matcher.h"
#include "converter2/rules/rule_keys.h"
#include "converter2/translation_rule.h"
#include "protocols/plan.h"

namespace cpp2rust::converter2 {
// One task's lazy file snapshot. Contains no AST pointers; may serve several
// TUs.
class RuleCatalog {
public:
  explicit RuleCatalog(std::filesystem::path index_dir = {},
                       std::filesystem::path target_dir = {});
  RuleCatalog(const RuleCatalog &) = delete;
  RuleCatalog &operator=(const RuleCatalog &) = delete;

  const llvm::json::Object &SourceIndex(bool cxx);
  const llvm::json::Object *Find(const std::string &dir,
                                 const std::string &name);
  llvm::Expected<const protocols::ContractTable *> BoundaryContracts();

private:
  const llvm::json::Object &Read(const std::filesystem::path &path,
                                 bool required);
  std::filesystem::path index_dir_, target_dir_;
  std::unordered_map<std::string, llvm::json::Object> files_;
  std::optional<protocols::ContractTable> boundary_contracts_;
};

// Bound to one live Sema. Construct after the TU and its rules have been
// parsed. The caller keeps Sema and the catalog alive for the lifetime of this
// registry.
class RuleRegistry {
public:
  RuleRegistry(clang::Sema &sema, RuleCatalog &catalog);
  RuleRegistry(const RuleRegistry &) = delete;
  RuleRegistry &operator=(const RuleRegistry &) = delete;

  clang::ASTContext &context() const { return sema_.Context; }
  llvm::Expected<const protocols::ContractTable *> BoundaryContracts() const {
    return catalog_.BoundaryContracts();
  }
  Matcher::Match<const TranslationRule::ExprRule>
  Search(const clang::Expr *expr) const;
  Matcher::Match<const TranslationRule::TypeRule>
  Search(clang::QualType type) const;
  bool Contains(clang::QualType type) const {
    return Search(type).first != nullptr;
  }
  bool Contains(const clang::Expr *expr) const {
    return GetExprRule(expr) != nullptr;
  }
  std::string MappedType(clang::QualType type) const;
  const TranslationRule::TypeRule *GetTypeRule(clang::QualType type) const;
  const TranslationRule::TypeRule *GetByteReprRule(clang::QualType type) const;
  bool IsNativePointer(clang::QualType type) const;
  const TranslationRule::TypeRule *
  GetNativeRecordRule(clang::QualType type) const;

  const TranslationRule::ExprRule *GetExprRule(const clang::Expr *expr) const;
  bool HasExprRule(const clang::FunctionDecl *decl) const;
  bool IsLibcPassthrough(const clang::Expr *expr) const;
  bool MapsToPointer(clang::QualType type) const;
  bool MapsToRefcountPointer(clang::QualType type) const;

private:
  struct ExprRuleDecl {
    const clang::NamedDecl *decl;
    TranslationRule::ExprRule rule;
  };
  struct TypeRuleDecl {
    const clang::NamedDecl *decl;
    TranslationRule::TypeRule rule;
  };
  struct ExprMatch;
  struct TypeRuleMatch;
  void addRule(const std::string &dir, const std::string &name,
               const clang::NamedDecl *decl);
  void addCxxRules(const clang::NamespaceDecl *rules);
  void addCRule(const clang::NamedDecl *decl);
  ExprMatch findExpr(const clang::Expr *use) const;
  TypeRuleMatch findType(clang::QualType use) const;

  clang::Sema &sema_;
  RuleCatalog &catalog_;
  std::unordered_multimap<RuleKeys::ExprKey, ExprRuleDecl> exprs_;
  std::unordered_multimap<RuleKeys::TypeKey, TypeRuleDecl> types_;
};
} // namespace cpp2rust::converter2
