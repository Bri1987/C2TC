#pragma once

// Copyright (c) 2022-present INESC-ID.
// Distributed under the MIT license that can be found in the LICENSE file.

#include <clang/AST/ASTContext.h>

#include <set>
#include <span>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace cpp2rust::converter2 {
// Task-owned symbol identities. No AST references survive a translation unit.
class SymbolTable {
public:
  void Reserve(std::string name);
  std::string Allocate(std::string key, std::string preferred,
                       std::span<const std::string_view> suffixes = {});

private:
  std::unordered_map<std::string, std::string> spellings_;
  std::set<std::string> occupied_;
};

// TU-owned naming context; the caller keeps ctx and symbols alive.
class Names {
public:
  Names(clang::ASTContext &ctx, SymbolTable &symbols);
  clang::ASTContext &context() const { return ctx_; }
  std::string GetID(const clang::Decl *decl) const;
  std::string GetName(const clang::NamedDecl *decl);
  std::string Helper(std::string stem, std::string identity,
                     std::span<const std::string_view> suffixes = {});
  std::string TypeStem(clang::QualType type);
  std::string FunctionPointerName(clang::QualType type);

private:
  std::string ComputeName(const clang::NamedDecl *decl);
  std::string AnonymousName(const clang::TagDecl *decl);
  std::string ScopedName(const clang::NamedDecl *decl, std::string name);
  clang::ASTContext &ctx_;
  SymbolTable &symbols_;
  std::vector<const clang::NamedDecl *> declarations_;
  std::unordered_map<const clang::NamedDecl *, std::string> names_;
};

bool IsRuntimeFunction(std::string_view name);
void EscapeTargetIdentifier(std::string &name, bool member_or_type = false);
std::string TargetIdentifier(std::string name);
std::string IdentifierStem(llvm::StringRef text);
} // namespace cpp2rust::converter2
