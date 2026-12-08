#pragma once

// Copyright (c) 2022-present INESC-ID.
// Distributed under the MIT license that can be found in the LICENSE file.

#include <clang/AST/ASTContext.h>
#include <clang/AST/Decl.h>
#include <clang/AST/Expr.h>

#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace cpp2rust::converter2 {
class RuleRegistry;
// Identifies the C locals and parameters that need Value storage.
// A direct value can stay unboxed until its address is needed.
class BoxedVars {
public:
  explicit BoxedVars(const RuleRegistry &rules);

  bool contains(const clang::VarDecl *decl) const;
  bool IsReassigned(const clang::VarDecl *decl) const;
  bool RequiresOwnedArrayFields(const clang::RecordDecl *record) const;
  // Null entries correspond to ordinary value arguments in the call.
  const std::vector<const clang::DeclRefExpr *> *
  BorrowedArrays(const clang::CallExpr *call) const;

private:
  const RuleRegistry &rules_;
  std::unordered_set<const clang::VarDecl *> address_taken_;
  std::unordered_set<const clang::VarDecl *> reassigned_;
  std::unordered_set<const clang::TagDecl *> owned_array_fields_;
  std::unordered_map<const clang::CallExpr *,
                     std::vector<const clang::DeclRefExpr *>>
      borrowed_arrays_;
};

// The object that expr, a field or element of it, is stored in, if it is
// accessed without making a pointer to the object, or nullptr otherwise.
const clang::Expr *GetEnclosingObject(const clang::Expr *expr);

} // namespace cpp2rust::converter2
