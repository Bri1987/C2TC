// Copyright (c) 2022-present INESC-ID.
// Distributed under the MIT license that can be found in the LICENSE file.

#include "converter2/ast_helpers.h"
#include "llvm_compat.h"
#include <clang/AST/ASTContext.h>
#include <clang/AST/Attr.h>
#include <clang/AST/DeclFriend.h>
#include <clang/AST/DeclTemplate.h>
#include <clang/AST/ExprCXX.h>
#include <clang/Basic/Builtins.h>
#include <clang/Basic/SourceManager.h>
#include <clang/Basic/Version.h>
#include <clang/Sema/Sema.h>

#include <algorithm>
#include <filesystem>
#include <ranges>
#include <unordered_set>

namespace cpp2rust::converter2 {

bool SupportsBitFieldBytes(const clang::FieldDecl &field) {
  const auto &ctx = field.getASTContext();
  return field.isBitField() && field.getIdentifier() &&
         !field.getType().isVolatileQualified() &&
         llvm_compat::BitWidth(field) != 0 &&
         llvm_compat::BitWidth(field) <=
             ctx.getTypeSize(ctx.UnsignedLongLongTy);
}

std::optional<clang::CharUnits>
ManagedArrayAlignment(const clang::VarDecl &decl) {
  auto &ctx = decl.getASTContext();
  const auto *array = ctx.getAsConstantArrayType(decl.getType());
  if (!array)
    return std::nullopt;
  const auto alignment = ctx.getDeclAlign(&decl);
  if (alignment <= ctx.getTypeAlignInChars(ctx.VoidPtrTy))
    return clang::CharUnits::Zero();
  // The integer address interval also needs this alignment. Its start
  // is aligned according to the size of the source object.
  const auto size = ctx.getTypeSizeInChars(decl.getType());
  if (array->getElementType()->isIntegerType() && !size.isZero() &&
      size.getQuantity() % alignment.getQuantity() == 0)
    return alignment;
  return std::nullopt;
}

bool IsSourceOnlyFunctionAttribute(const clang::Attr *attr) {
  // Conversion changes the variadic ABI and pointer results, and can update
  // refcounts.
  return clang::isa<clang::FormatAttr, clang::SentinelAttr, clang::RestrictAttr,
                    clang::ConstAttr, clang::PureAttr, clang::NonNullAttr,
                    clang::ReturnsNonNullAttr>(attr);
}

namespace {
clang::FileID getMacroExpansion(const clang::SourceManager &sm,
                                clang::SourceLocation loc) {
  while (loc.isMacroID() && sm.isMacroArgExpansion(loc)) {
    loc = sm.getImmediateSpellingLoc(loc);
  }
  return loc.isMacroID() ? sm.getFileID(loc) : clang::FileID();
}
} // namespace

const clang::Expr *GetMacroMemberBase(const clang::SourceManager &sm,
                                      const clang::MemberExpr *member) {
  auto file = getMacroExpansion(sm, member->getMemberLoc());
  if (file.isInvalid() ||
      sm.getSLocEntry(file).getExpansion().isFunctionMacroExpansion()) {
    return nullptr;
  }
  const clang::Expr *base = member->getBase();
  while (true) {
    auto inner = llvm::dyn_cast<clang::MemberExpr>(base->IgnoreParenImpCasts());
    if (!inner || getMacroExpansion(sm, inner->getMemberLoc()) != file) {
      return base;
    }
    base = inner->getBase();
  }
}

bool IsGlobalVar(const clang::VarDecl *decl) {
  return decl->hasGlobalStorage();
}

bool IsUserDefinedDecl(const clang::Decl *decl) {
  const auto &ctx = decl->getASTContext();
  const auto &src_mgr = ctx.getSourceManager();
  // Look at the definition, if any; otherwise, a declaration in a system
  // header makes the entity a library one.
  auto use_definition = [&](auto *redeclarable, const clang::Decl *definition) {
    if (definition) {
      decl = definition;
      return true;
    }
    return llvm::none_of(redeclarable->redecls(), [&](auto redecl) {
      return src_mgr.isInSystemHeader(redecl->getLocation());
    });
  };
  if (auto fn = llvm::dyn_cast<clang::FunctionDecl>(decl)) {
    const clang::FunctionDecl *definition = nullptr;
    fn->isDefined(definition);
    if (!use_definition(fn, definition)) {
      return false;
    }
  } else if (auto var = llvm::dyn_cast<clang::VarDecl>(decl)) {
    if (!use_definition(var, var->getDefinition())) {
      return false;
    }
  } else if (auto tag = llvm::dyn_cast<clang::TagDecl>(decl)) {
    if (!use_definition(tag, tag->getDefinition())) {
      return false;
    }
  }
  auto src_loc = decl->getLocation();
  // For static_assert macros, the expansion determines whether the use is
  // local.
  if (clang::isa<clang::StaticAssertDecl>(decl))
    src_loc = src_mgr.getExpansionLoc(src_loc);
  if (auto *spec =
          clang::dyn_cast<clang::ClassTemplateSpecializationDecl>(decl);
      spec && (spec->getSpecializationKind() ==
                   clang::TSK_ExplicitInstantiationDeclaration ||
               spec->getSpecializationKind() ==
                   clang::TSK_ExplicitInstantiationDefinition)) {
    src_loc = spec->getSpecializedTemplate()->getLocation();
  }
  return !decl->getBeginLoc().isInvalid() && !decl->isImplicit() &&
         !src_mgr.isInSystemHeader(src_loc) &&
         !src_mgr.isInSystemMacro(src_loc);
}

bool ExprHasUserDefinedDecl(const clang::Expr *expr) {
  expr = expr->IgnoreParenImpCasts();
  const clang::Decl *decl = nullptr;
  if (const auto *call = llvm::dyn_cast<clang::CallExpr>(expr)) {
    decl = call->getDirectCallee();
  } else if (const auto *ref = llvm::dyn_cast<clang::DeclRefExpr>(expr)) {
    decl = ref->getDecl();
  } else if (const auto *member = llvm::dyn_cast<clang::MemberExpr>(expr)) {
    decl = member->getMemberDecl();
  } else if (const auto *ctor = llvm::dyn_cast<clang::CXXConstructExpr>(expr)) {
    decl = ctor->getConstructor();
  }
  return decl && IsUserDefinedDecl(decl);
}

const char *GetCopyOrMoveName(const clang::CXXMethodDecl *method) {
  if (auto *ctor = clang::dyn_cast<clang::CXXConstructorDecl>(method)) {
    if (ctor->isCopyConstructor()) {
      return "copy_from";
    }
    if (ctor->isMoveConstructor()) {
      return "move_from";
    }
    return nullptr;
  }
  if (method->isCopyAssignmentOperator()) {
    return "copy_assign";
  }
  if (method->isMoveAssignmentOperator()) {
    return "move_assign";
  }
  return nullptr;
}

bool CanUseCopyOrMoveName(const clang::CXXMethodDecl *decl,
                          const std::string &name) {
  const auto *record = decl->getParent();
  bool is_unique_member =
      std::count_if(record->method_begin(), record->method_end(),
                    [&name](const clang::CXXMethodDecl *method) {
                      const char *method_name = GetCopyOrMoveName(method);
                      return !method->isDeleted() && method_name &&
                             method_name == name;
                    }) == 1;
  return is_unique_member && !HasMethodNamed(record, name);
}

bool IsUserDefinedCopyConstructor(const clang::CXXConstructorDecl *ctor) {
  return ctor->isCopyConstructor() && ctor->isUserProvided() &&
         IsUserDefinedDecl(ctor);
}

static bool
IsConvertibleImplicitMemberParent(const clang::CXXRecordDecl *decl) {
  return IsUserDefinedDecl(decl) && !decl->isAbstract() &&
         decl->getNumBases() == 0;
}

// Whether moving a field of decl isn't a copy: the field is a record with a
// move_from method, or a library type that moves its contents (e.g.,
// std::vector).
static bool HasFieldWithMoveFrom(const clang::RecordDecl *decl) {
  return llvm::any_of(decl->fields(), [](const clang::FieldDecl *field) {
    auto *record =
        field->getType()->getBaseElementTypeUnsafe()->getAsCXXRecordDecl();
    if (!record) {
      return false;
    }
    if (!IsUserDefinedDecl(record)) {
      return !record->hasTrivialMoveConstructor();
    }
    return HasMoveFromConstructor(record);
  });
}

// Whether a defaulted move constructor of decl isn't a copy.
static bool NeedsDefaultedMoveConstructor(const clang::CXXRecordDecl *decl) {
  return !HasDefaultedCopyConstructor(decl) || HasFieldWithMoveFrom(decl);
}

bool IsConvertibleMoveConstructor(const clang::CXXConstructorDecl *ctor) {
  auto *parent = ctor->getParent();
  if (!ctor->isMoveConstructor() || ctor->isDeleted() || !ctor->hasBody() ||
      !IsConvertibleImplicitMemberParent(parent)) {
    return false;
  }
  return ctor->isUserProvided() || NeedsDefaultedMoveConstructor(parent);
}

bool HasMoveFromConstructor(const clang::RecordDecl *decl) {
  auto *cxx = clang::dyn_cast<clang::CXXRecordDecl>(decl);
  return cxx && llvm::any_of(cxx->ctors(), [](auto *ctor) {
           return IsConvertibleMoveConstructor(ctor) &&
                  CanUseCopyOrMoveName(ctor, "move_from");
         });
}

// Whether move assigning a field of decl isn't a copy: the field is a record
// with a move_assign method, or a library type that moves its contents.
static bool HasFieldWithMoveAssign(const clang::RecordDecl *decl) {
  return llvm::any_of(decl->fields(), [](const clang::FieldDecl *field) {
    auto *record =
        field->getType()->getBaseElementTypeUnsafe()->getAsCXXRecordDecl();
    if (!record) {
      return false;
    }
    if (!IsUserDefinedDecl(record)) {
      return !record->hasTrivialMoveAssignment();
    }
    return llvm::any_of(record->methods(), [](auto *method) {
      return IsConvertibleMoveAssignment(method);
    });
  });
}

// Whether a defaulted move assignment of decl isn't a copy assignment.
static bool NeedsDefaultedMoveAssignment(const clang::CXXRecordDecl *decl) {
  return !HasDefaultedCopyAssignment(decl) || HasFieldWithMoveAssign(decl);
}

bool IsConvertibleMoveAssignment(const clang::CXXMethodDecl *method) {
  auto *parent = method->getParent();
  if (!method->isMoveAssignmentOperator() || method->isDeleted() ||
      !method->hasBody() || !IsConvertibleImplicitMemberParent(parent)) {
    return false;
  }
  return method->isUserProvided() || NeedsDefaultedMoveAssignment(parent);
}

static bool IsTranslatedCopyAssignment(const clang::CXXMethodDecl *method) {
  if (!method->isCopyAssignmentOperator() || method->isDeleted() ||
      method->isVirtual()) {
    return false;
  }
  return (method->isUserProvided() && IsUserDefinedDecl(method) &&
          method->hasBody()) ||
         IsConvertibleCopyAssignment(method);
}

bool HasCopyAssignOperator(const clang::RecordDecl *decl) {
  auto *cxx = clang::dyn_cast<clang::CXXRecordDecl>(decl);
  return cxx && llvm::any_of(cxx->methods(), [](auto *method) {
           return IsTranslatedCopyAssignment(method) &&
                  CanUseCopyOrMoveName(method, "copy_assign");
         });
}

// Whether a defaulted copy assignment of decl isn't an assignment of a clone
// of the source, which runs the copy constructors of the record and of its
// fields: when the record has a copy constructor, or a field (or element of
// an array field) has a copy assignment operator.
static bool NeedsDefaultedCopyAssignment(const clang::CXXRecordDecl *decl) {
  return GetUserDefinedCopyConstructor(decl) ||
         llvm::any_of(decl->fields(), [](const clang::FieldDecl *field) {
           auto *record =
               field->getType()->getBaseElementTypeUnsafe()->getAsRecordDecl();
           return record && HasCopyAssignOperator(record);
         });
}

bool IsConvertibleCopyAssignment(const clang::CXXMethodDecl *method) {
  auto *parent = method->getParent();
  if (!method->isCopyAssignmentOperator() || method->isUserProvided() ||
      method->isDeleted() || !method->hasBody() ||
      !IsConvertibleImplicitMemberParent(parent)) {
    return false;
  }
  return NeedsDefaultedCopyAssignment(parent);
}

bool IsConvertibleImplicitMember(const clang::CXXMethodDecl *method) {
  if (auto *ctor = clang::dyn_cast<clang::CXXConstructorDecl>(method)) {
    return IsConvertibleMoveConstructor(ctor);
  }
  return IsConvertibleMoveAssignment(method) ||
         IsConvertibleCopyAssignment(method);
}

clang::CXXConstructorDecl *
GetUserDefinedCopyConstructor(const clang::RecordDecl *decl) {
  auto *cxx = clang::dyn_cast<clang::CXXRecordDecl>(decl);
  if (!cxx) {
    return nullptr;
  }
  for (auto *ctor : cxx->ctors()) {
    if (IsUserDefinedCopyConstructor(ctor) && ctor->getDefinition()) {
      return ctor;
    }
  }
  return nullptr;
}

bool HasDefaultedCopyConstructor(const clang::RecordDecl *decl) {
  auto *cxx = clang::dyn_cast<clang::CXXRecordDecl>(decl);
  if (!cxx) {
    return true;
  }
  for (const auto *ctor : cxx->ctors()) {
    if (ctor->isCopyConstructor() && ctor->isUserProvided()) {
      return false;
    }
  }
  return HasCallableCopyConstructor(cxx);
}

bool HasDefaultedCopyAssignment(const clang::RecordDecl *decl) {
  auto *cxx = clang::dyn_cast<clang::CXXRecordDecl>(decl);
  if (!cxx) {
    return true;
  }
  for (const auto *method : cxx->methods()) {
    if (method->isCopyAssignmentOperator()) {
      return !method->isUserProvided() && !method->isDeleted();
    }
  }
  return true;
}

bool HasCallableCopyConstructor(const clang::RecordDecl *decl) {
  auto *cxx = clang::dyn_cast<clang::CXXRecordDecl>(decl);
  if (!cxx) {
    return true;
  }
  if (cxx->hasUserDeclaredCopyConstructor()) {
    return std::ranges::any_of(cxx->ctors(), [](const auto *ctor) {
      return ctor->isCopyConstructor() && !ctor->isDeleted() &&
             ctor->getDefinition();
    });
  }
  if (cxx->defaultedCopyConstructorIsDeleted() ||
      std::ranges::any_of(cxx->ctors(), [](const auto *ctor) {
        return ctor->isCopyConstructor() && ctor->isDeleted();
      })) {
    return false;
  }
  auto &ctx = cxx->getASTContext();
  return std::ranges::all_of(cxx->fields(), [&](const clang::FieldDecl *f) {
    auto *record = ctx.getBaseElementType(f->getType())->getAsCXXRecordDecl();
    return !record || !IsUserDefinedDecl(record) ||
           HasCallableCopyConstructor(record);
  });
}

bool IsConvertibleCXXRecordDecl(const clang::CXXRecordDecl *decl) {
  return decl->isThisDeclarationADefinition() && !decl->isDependentContext();
}

std::string GetFileName(const clang::Decl *decl) {
  const auto &ctx = decl->getASTContext();
  const auto full_location = ctx.getFullLoc(decl->getBeginLoc());
  const auto file_name = ctx.getSourceManager().getFilename(full_location);
  const std::filesystem::path file_path(file_name.begin(), file_name.end());
  return std::filesystem::exists(file_path)
             ? std::filesystem::canonical(file_path).string()
             : file_path.string();
}

bool HasMethodNamed(const clang::CXXRecordDecl *record, llvm::StringRef name) {
  return llvm::any_of(record->methods(),
                      [&](const clang::CXXMethodDecl *method) {
                        return method->getDeclName().isIdentifier() &&
                               method->getName() == name;
                      });
}

bool IsComparisonOperator(const clang::FunctionDecl *fn) {
  switch (fn->getOverloadedOperator()) {
  case clang::OO_EqualEqual:
  case clang::OO_ExclaimEqual:
  case clang::OO_Less:
  case clang::OO_LessEqual:
  case clang::OO_Greater:
  case clang::OO_GreaterEqual:
  case clang::OO_Spaceship:
    return true;
  default:
    return false;
  }
}

void DefineImplicitMembers(clang::Sema &sema, clang::CXXRecordDecl *decl) {
  clang::Scope tu_scope(nullptr, clang::Scope::DeclScope,
                        sema.getDiagnostics());
  tu_scope.setEntity(sema.Context.getTranslationUnitDecl());
  auto *saved_tu_scope = std::exchange(sema.TUScope, &tu_scope);
  sema.ForceDeclarationOfImplicitMembers(decl);
  auto define = [&](clang::FunctionDecl *fn, auto &&definer) {
    SemaTrial trial(sema);
    clang::DiagnosticErrorTrap errors(sema.getDiagnostics());
    {
      clang::Sema::GlobalEagerInstantiationScope instantiations(
#if LLVM_VERSION_MAJOR == 15
          sema, /*Enabled=*/true);
#else
          sema, /*Enabled=*/true, /*AtEndOfTU=*/false);
#endif
      definer();
      instantiations.perform();
    }
    if (trial.failed() || errors.hasErrorOccurred()) {
      fn->setDeletedAsWritten(true);
    }
  };
  for (auto ctor : decl->ctors()) {
    if (ctor->isCopyConstructor() && ctor->isImplicit() &&
        !ctor->doesThisDeclarationHaveABody() && !ctor->isDeleted()) {
      define(ctor, [&] {
        sema.DefineImplicitCopyConstructor(decl->getLocation(), ctor);
      });
    }
    if (ctor->isMoveConstructor() && !ctor->isUserProvided() &&
        !ctor->doesThisDeclarationHaveABody() && !ctor->isDeleted() &&
        NeedsDefaultedMoveConstructor(decl)) {
      define(ctor, [&] {
        sema.DefineImplicitMoveConstructor(decl->getLocation(), ctor);
      });
    }
  }
  for (auto *method : decl->methods()) {
    if (method->isMoveAssignmentOperator() && !method->isUserProvided() &&
        !method->doesThisDeclarationHaveABody() && !method->isDeleted() &&
        NeedsDefaultedMoveAssignment(decl)) {
      define(method, [&] {
        sema.DefineImplicitMoveAssignment(decl->getLocation(), method);
      });
    }
    if (method->isCopyAssignmentOperator() && !method->isUserProvided() &&
        !method->doesThisDeclarationHaveABody() && !method->isDeleted() &&
        NeedsDefaultedCopyAssignment(decl)) {
      define(method, [&] {
        sema.DefineImplicitCopyAssignment(decl->getLocation(), method);
      });
    }
  }
  auto define_defaulted_comparison = [&](clang::FunctionDecl *fn) {
    if (!fn || !IsComparisonOperator(fn) || !fn->isDefaulted() ||
        fn->doesThisDeclarationHaveABody()) {
      return;
    }
#if CLANG_VERSION_MAJOR >= 24
    auto kind = fn->getDefaultedComparisonKind();
#else
    auto kind = sema.getDefaultedComparisonKind(fn);
#endif
    define(fn, [&] {
      sema.DefineDefaultedComparison(decl->getLocation(), fn, kind);
    });
  };
  for (auto *method : decl->methods()) {
    define_defaulted_comparison(method);
  }
  for (auto *friend_decl : decl->friends()) {
    define_defaulted_comparison(clang::dyn_cast_or_null<clang::FunctionDecl>(
        friend_decl->getFriendDecl()));
  }
  sema.TUScope = saved_tu_scope;
}

static void GetAllVarsImpl(const clang::Stmt *stmt,
                           std::unordered_set<const clang::ValueDecl *> &vars) {
  if (!stmt) {
    return;
  }

  if (auto *decl_ref = clang::dyn_cast<clang::DeclRefExpr>(stmt)) {
    if (!clang::isa<clang::EnumConstantDecl>(decl_ref->getDecl())) {
      vars.insert(decl_ref->getDecl());
    }
  } else if (auto *member = clang::dyn_cast<clang::MemberExpr>(stmt)) {
    vars.insert(member->getMemberDecl());
  }

  for (auto *child : stmt->children()) {
    GetAllVarsImpl(child, vars);
  }
}

static std::unordered_set<const clang::ValueDecl *>
GetAllVars(const clang::Stmt *stmt) {
  std::unordered_set<const clang::ValueDecl *> vars;
  GetAllVarsImpl(stmt, vars);
  return vars;
}

bool ReferToCommonVar(const clang::Stmt *a, const clang::Stmt *b) {
  auto a_vars = GetAllVars(a);
  return std::ranges::any_of(GetAllVars(b), [&](const clang::ValueDecl *var) {
    return a_vars.contains(var);
  });
}

bool IsVaListType(clang::QualType type) {
  for (auto t = type; !t.isNull();) {
    if (auto *adjusted = t->getAs<clang::AdjustedType>()) {
      // Possibly decayed va_list
      t = adjusted->getOriginalType();
      continue;
    } else if (auto *typedef_type = t->getAs<clang::TypedefType>()) {
      // Typedef'ed va_list
      if (auto decl = typedef_type->getDecl()) {
        if (decl->getName() == "__builtin_va_list") {
          return true;
        }
        t = decl->getUnderlyingType();
        continue;
      }
    }
    break;
  }
  return false;
}

static bool IsBuiltinCall(const clang::CallExpr *expr, unsigned id) {
  auto *fn = expr->getDirectCallee();
  return fn && fn->getBuiltinID() == id;
}

bool IsBuiltinVaStart(const clang::CallExpr *expr) {
  return IsBuiltinCall(expr, clang::Builtin::BI__builtin_va_start);
}

bool IsBuiltinVaCopy(const clang::CallExpr *expr) {
  return IsBuiltinCall(expr, clang::Builtin::BI__builtin_va_copy);
}

bool IsBuiltinVaEnd(const clang::CallExpr *expr) {
  return IsBuiltinCall(expr, clang::Builtin::BI__builtin_va_end);
}

bool IsVaCursorType(clang::ASTContext &ctx, clang::QualType type) {
  if (IsVaListType(type))
    return true;
  if (!type->isArrayType() && !type->isRecordType() &&
      !(type->isPointerType() && type->getPointeeType()->isRecordType()))
    return false;
  auto builtin = ctx.getBuiltinVaListType();
  // An array-based va_list has its own tag, even after decay or desugaring.
  // A pointer-based va_list must retain its typedef to identify the cursor.
  if (builtin->isArrayType())
    return ctx.hasSameUnqualifiedType(type, builtin) ||
           ctx.hasSameUnqualifiedType(type, ctx.getArrayDecayedType(builtin));
  return builtin->isRecordType() && ctx.hasSameUnqualifiedType(type, builtin);
}

} // namespace cpp2rust::converter2
