#pragma once

#include <clang/AST/ASTContext.h>
#include <clang/AST/Decl.h>
#include <clang/AST/NestedNameSpecifier.h>
#include <llvm/Config/llvm-config.h>

#include <cassert>

namespace cpp2rust::llvm_compat {

inline clang::CanQualType CanonicalTagType(const clang::ASTContext &ctx,
                                           const clang::TagDecl *decl) {
#if LLVM_VERSION_MAJOR == 15
  return ctx.getCanonicalType(ctx.getTagDeclType(decl));
#else
  return ctx.getCanonicalTagType(decl);
#endif
}

inline bool HasInternalLinkage(const clang::NamedDecl &decl) {
#if LLVM_VERSION_MAJOR == 15
  return decl.getFormalLinkage() == clang::InternalLinkage;
#else
  return decl.getFormalLinkage() == clang::Linkage::Internal;
#endif
}

inline unsigned BitWidth(const clang::FieldDecl &field) {
#if LLVM_VERSION_MAJOR == 15
  return field.getBitWidthValue(field.getASTContext());
#else
  return field.getBitWidthValue();
#endif
}

inline const clang::Type *QualifierType(
#if LLVM_VERSION_MAJOR == 15
    const clang::NestedNameSpecifier *qualifier
#else
    clang::NestedNameSpecifier qualifier
#endif
) {
#if LLVM_VERSION_MAJOR == 15
  return qualifier ? qualifier->getAsType() : nullptr;
#else
  return qualifier.getKind() == clang::NestedNameSpecifier::Kind::Type
             ? qualifier.getAsType()
             : nullptr;
#endif
}

template <typename Map, typename Key>
decltype(auto) DenseMapAt(Map &map, const Key &key) {
  const auto found = map.find(key);
  assert(found != map.end());
  return (found->second);
}

} // namespace cpp2rust::llvm_compat
