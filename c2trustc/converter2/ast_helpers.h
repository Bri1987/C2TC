#pragma once

// Copyright (c) 2022-present INESC-ID.
// Distributed under the MIT license that can be found in the LICENSE file.

#include <clang/AST/Decl.h>
#include <clang/AST/DeclCXX.h>
#include <clang/AST/Expr.h>
#include <clang/AST/StmtCXX.h>
#include <clang/AST/Type.h>
#include <clang/Sema/Sema.h>

#include <optional>
#include <string>

namespace cpp2rust::converter2 {
// Probe Sema during rule matching and restore diagnostics on scope exit.
class SemaTrial {
public:
  explicit SemaTrial(clang::Sema &sema)
      : diagnostics_(sema.getDiagnostics()),
        suppressed_(diagnostics_.getSuppressAllDiagnostics()),
        trap_(sema, /*ForValidityCheck=*/true) {
    diagnostics_.setSuppressAllDiagnostics(true);
  }

  ~SemaTrial() { diagnostics_.setSuppressAllDiagnostics(suppressed_); }
  SemaTrial(const SemaTrial &) = delete;
  SemaTrial &operator=(const SemaTrial &) = delete;

  bool failed() const { return trap_.hasErrorOccurred(); }

private:
  clang::DiagnosticsEngine &diagnostics_;
  bool suppressed_;
  clang::Sema::SFINAETrap trap_;
};

// Return the base outside an object-like macro's member chain, if present.
const clang::Expr *GetMacroMemberBase(const clang::SourceManager &sm,
                                      const clang::MemberExpr *member);

bool IsSourceOnlyFunctionAttribute(const clang::Attr *attr);
bool SupportsBitFieldBytes(const clang::FieldDecl &field);
std::optional<clang::CharUnits>
ManagedArrayAlignment(const clang::VarDecl &decl);

bool IsGlobalVar(const clang::VarDecl *decl);

bool IsUserDefinedDecl(const clang::Decl *decl);

bool ExprHasUserDefinedDecl(const clang::Expr *expr);

const char *GetCopyOrMoveName(const clang::CXXMethodDecl *method);

bool CanUseCopyOrMoveName(const clang::CXXMethodDecl *decl,
                          const std::string &name);

bool IsUserDefinedCopyConstructor(const clang::CXXConstructorDecl *ctor);

bool IsConvertibleMoveConstructor(const clang::CXXConstructorDecl *ctor);

// Whether decl has a move constructor converted to a move_from method.
bool HasMoveFromConstructor(const clang::RecordDecl *decl);

bool IsConvertibleMoveAssignment(const clang::CXXMethodDecl *method);

bool IsConvertibleCopyAssignment(const clang::CXXMethodDecl *method);

// Whether decl has a copy assignment operator converted to a copy_assign
// method.
bool HasCopyAssignOperator(const clang::RecordDecl *decl);

bool IsConvertibleImplicitMember(const clang::CXXMethodDecl *method);

clang::CXXConstructorDecl *
GetUserDefinedCopyConstructor(const clang::RecordDecl *decl);

bool HasCallableCopyConstructor(const clang::RecordDecl *decl);

bool HasDefaultedCopyConstructor(const clang::RecordDecl *decl);

bool HasDefaultedCopyAssignment(const clang::RecordDecl *decl);

bool IsConvertibleCXXRecordDecl(const clang::CXXRecordDecl *decl);

bool IsComparisonOperator(const clang::FunctionDecl *fn);

void DefineImplicitMembers(clang::Sema &sema, clang::CXXRecordDecl *decl);

std::string GetFileName(const clang::Decl *decl);

// Whether record has a method with the given identifier.
bool HasMethodNamed(const clang::CXXRecordDecl *record, llvm::StringRef name);

// Whether a and b refer to a common variable or field.
bool ReferToCommonVar(const clang::Stmt *a, const clang::Stmt *b);

bool IsVaListType(clang::QualType type);
bool IsVaCursorType(clang::ASTContext &ctx, clang::QualType type);

bool IsBuiltinVaStart(const clang::CallExpr *expr);
bool IsBuiltinVaCopy(const clang::CallExpr *expr);
bool IsBuiltinVaEnd(const clang::CallExpr *expr);

inline bool HasArgvEntry(const clang::FunctionDecl &decl) {
  return decl.isMain() && decl.getNumParams() == 2;
}

} // namespace cpp2rust::converter2
