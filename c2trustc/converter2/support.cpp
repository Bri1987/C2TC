// Copyright (c) 2022-present INESC-ID.
// Distributed under the MIT license that can be found in the LICENSE file.

#include "converter2/support.h"
#include <clang/AST/RecursiveASTVisitor.h>
#include <clang/Basic/Builtins.h>
#include <clang/Basic/SourceManager.h>
#include <llvm/Support/ErrorHandling.h>

#include <algorithm>
#include <cctype>
#include <ranges>

#include "converter2/ast_helpers.h"
#include "llvm_compat.h"

namespace cpp2rust::converter2 {
namespace {

// 对应目标编译器 TokenKinds.def 的 KEYTC；这些词在源 C11 中可能是普通名字。
static constexpr std::string_view target_keywords[] = {"operator",
                                                       "constexpr",
                                                       "nullptr",
                                                       "_Async",
                                                       "_Await",
                                                       "_Owned",
                                                       "_Borrow",
                                                       "_Trait",
                                                       "_Impl",
                                                       "_Safe",
                                                       "_Unsafe",
                                                       "_Public",
                                                       "_Private",
                                                       "__conditional",
                                                       "_Requires",
                                                       "__is_enum",
                                                       "__is_union",
                                                       "__is_floating_point",
                                                       "__is_integral",
                                                       "__is_void",
                                                       "__is_array",
                                                       "__is_function",
                                                       "__is_pointer",
                                                       "__is_const",
                                                       "__is_volatile",
                                                       "__is_signed",
                                                       "__is_unsigned",
                                                       "__is_struct",
                                                       "__is_move_semantic",
                                                       "__is_owned_pointer",
                                                       "__is_owned_struct",
                                                       "__is_trivial_data",
                                                       "__is_send",
                                                       "__is_sync",
                                                       "__is_same",
                                                       "__is_convertible",
                                                       "__array_rank",
                                                       "__array_extent"};

// Reserve individual runtime identifiers so other names can keep their
// spelling.
static constexpr std::string_view target_runtime_types[] = {
    "Ptr",
    "Value",
    "Box",
    "Rc",
    "Weak",
    "RefCell",
    "Cell",
    "RefImmut",
    "RefMut",
    "Vec",
    "Option",
    "Result",
    "Slice",
    "FixedArray",
    "StrongPtr",
    "BorrowRef",
    "BorrowMut",
    "AnyPtr",
    "VaArg",
    "OriginalAlloc",
    "OriginalAllocOps",
    "FieldPlace",
    "ElemPlace",
    "AnyPtrState",
    "C2TCAnyOps",
    "C2TCTypeToken",
    "c2tc_any_ops",
    "PtrKind",
    "PtrSlotTag",
    "PtrSlot",
    "ErasedPtrKind",
    "ErasedPtr",
    "PtrStorage",
    "StrongPtrStorage",
    "PtrParentRequest",
    "NativeContainer",
    "PtrAccessTarget",
    "ProjectionBorrow",
    "BorrowGuard",
    "GuardProjection",
    "PtrAccessCallback",
    "AccessResult",
    "FieldAccess",
    "PtrOrdering",
    "PtrTag",
    "C2TCPlaceRoot",
    "C2TCNativeBorrow",
    "C2TCBorrowAnchor",
    "C2TCBoundaryLease",
    "C2TCBoundaryBorrows",
    "C2TCBoundaryArgument",
    "ReinterpretedView",
    "ByteSliceBorrow",
    "CStringIterator",
    "SliceMut",
    "This",
    "CDir",
    "CFile",
    "Dirent",
    "Ifaddrs",
    "InAddr",
    "In6Addr",
    "Addrinfo",
    "Pollfd",
    "Passwd",
    "Sockaddr",
    "SockaddrIn",
    "SockaddrIn6",
    "SockaddrUn",
    "SockaddrStorage",
    "Stat",
    "Termios",
    "Winsize",
    "Tm",
    "Timeval",
    "Timespec",
    "int8_t",
    "uint8_t",
    "int16_t",
    "uint16_t",
    "int32_t",
    "uint32_t",
    "int64_t",
    "uint64_t",
    "intptr_t",
    "uintptr_t",
    "size_t",
    "ptrdiff_t",
    "ssize_t",
    "time_t",
    "clockid_t",
    "mode_t",
    "off_t",
    "in_addr_t",
    "in_port_t",
    "sa_family_t",
    "sig_t",
    "socklen_t",
    "uid_t",
    "va_list",
    "FILE",
    "DIR",
    "fd_set",
    "option_unwrap",
    "safe_swap",
    "c2tc_store",
    "c2tc_field_write",
    "c2tc_field_write_at",
    "c2tc_discard",
    "c2tc_clone",
    "c2tc_elem_place",
    "c2tc_place_read_pointer",
    "c2tc_pointer_copy_into",
    "c2tc_value_from_pointer",
    "c2tc_value_read",
    "c2tc_ptr_indirect_read",
    "c2tc_free_typed",
    "c2tc_fixed_array",
    "c2tc_align_array",
    "c2tc_option_insert",
    "c2tc_static_store",
    "c2tc_static_initialize",
    "c2tc_postfix_inc",
    "c2tc_postfix_dec",
    "c2tc_prefix_inc",
    "c2tc_prefix_dec",
    "c2tc_ptr_read_owned",
    "c2tc_ptr_read_at_owned",
    "c2tc_ptr_storage_address",
    "c2tc_ptr_to_any_owned",
    "c2tc_ptr_to_any_default_owned",
    "c2tc_ptr_from_any",
    "c2tc_ptr_from_any_owned",
    "c2tc_ptr_from_any_default_owned",
    "c2tc_ptr_to_any_with_slots",
    "c2tc_ptr_to_any_with_slots_owned",
    "c2tc_ptr_from_any_with_slots",
    "c2tc_ptr_from_any_with_slots_owned",
    "c2tc_ptr_from_any_slot",
    "c2tc_function_to_any",
    "c2tc_ptr_with_source_size",
    "c2tc_ptr_offset_by_owned",
    "c2tc_ptr_eq_owned",
    "c2tc_ptr_partial_cmp_owned",
    "c2tc_ptr_difference_owned",
    "c2tc_ptr_is_null_owned",
    "c2tc_ptr_from_value_owned",
    "c2tc_ptr_from_stack_array",
    "c2tc_ptr_from_stack_array_owned",
    "c2tc_reinterpret_cast_owned",
    "c2tc_value_view_cast_owned",
    "refcount_strlen_borrowed",
    "refcount_strlen_array",
    "refcount_strcmp_borrowed",
    "refcount_memset_array",
    "refcount_memcmp_array",
    "c2tc_native_sprintf",
    "c2tc_native_fprintf_direct",
    "c2tc_native_dprintf",
    "c2tc_native_asprintf",
    "c2tc_value_ptr_read",
    "c2tc_value_ptr_read_owned",
    "c2tc_value_ptr_read_at",
    "c2tc_value_ptr_read_at_owned",
    "C2TCStaticGetter",
    "c2tc_cached_global",
    "c2tc_value_read_owned",
    "c2tc_value_postfix_inc",
    "c2tc_value_postfix_dec",
    "c2tc_value_prefix_inc",
    "c2tc_value_prefix_dec",
    "c2tc_value_postfix_inc_owned",
    "c2tc_value_postfix_dec_owned",
    "c2tc_value_prefix_inc_owned",
    "c2tc_value_prefix_dec_owned",
    "c2tc_value_ptr_advance",
    "c2tc_value_ptr_advance_owned",
    "c2tc_value_read_at_owned",
    "c2tc_value_write_at",
    "c2tc_value_write_at_owned",
    "c2tc_union_read",
    "c2tc_union_write",
    "c2tc_reinterpret_cast_with_repr",
    "c2tc_reinterpret_cast_with_repr_owned",
    "c2tc_project_record_field",
    "c2tc_project_owned_record_field",
    "c2tc_slice_codec_access",
    "c2tc_apply_field_access",
    "c2tc_read_context",
    "c2tc_heap_delete_at",
    "c2tc_alloc_delete",
    "C2TC_READ_VALUE_FIELD",
    "C2TC_READ_VALUE_ELEM",
    "C2TC_WITH_READ_AT",
    "C2TC_WRITE_VALUE_FIELD",
    "C2TC_REPLACE_VALUE_FIELD",
    "C2TC_WRITE_VALUE_FIELD_OWNED",
    "C2TC_WITH_VALUE_PTR",
    "C2TC_WITH_VALUE_PTR_OWNED",
    "C2TC_WRITE_VALUE_PTR",
    "C2TC_WRITE_VALUE_PTR_OWNED",
    "C2TC_EXPR_SCOPE"};

// 对应 libc2tc-macros 的记录派生方法。成员不能重名；同名源类型也会
// 干扰 TrustC 对 T::record() 等调用的解析，沿用同一套转义。
static constexpr std::string_view target_record_methods[] = {
    "clone",
    "default_value",
    "byte_repr",
    "record",
    "locate",
    "locate_mut",
    "len_at",
    "to_repr",
    "from_repr",
    "to_va_arg",
    "get_va_arg",
    "c2tc_encode",
    "c2tc_decode",
    "c2tc_va_clone",
    "c2tc_encode_object",
    "c2tc_decode_object"};

} // namespace

Names::Names(clang::ASTContext &ctx, SymbolTable &symbols)
    : ctx_(ctx), symbols_(symbols) {
  struct Collector : clang::RecursiveASTVisitor<Collector> {
    const clang::SourceManager &sm;
    std::vector<const clang::NamedDecl *> &declarations;
    Collector(const clang::SourceManager &sm,
              std::vector<const clang::NamedDecl *> &declarations)
        : sm(sm), declarations(declarations) {}
    bool TraverseDecl(clang::Decl *decl) {
      if (!decl || decl->isImplicit() ||
          sm.isInSystemHeader(decl->getLocation()))
        return true;
      return clang::RecursiveASTVisitor<Collector>::TraverseDecl(decl);
    }
    bool VisitNamedDecl(clang::NamedDecl *decl) {
      declarations.push_back(decl);
      return true;
    }
  };
  Collector(ctx.getSourceManager(), declarations_)
      .TraverseDecl(ctx.getTranslationUnitDecl());
  for (const auto *decl : declarations_)
    if (decl->getIdentifier()) {
      symbols_.Reserve(decl->getNameAsString());
      auto escaped = decl->getNameAsString();
      EscapeTargetIdentifier(
          escaped,
          clang::isa<clang::FieldDecl, clang::TagDecl, clang::TypedefNameDecl>(
              decl));
      symbols_.Reserve(std::move(escaped));
    }
}

std::string Names::GetID(const clang::Decl *decl) const {
  const auto &sm = ctx_.getSourceManager();
  auto loc = sm.getExpansionLoc(decl->getLocation());
  std::string id = ctx_.getLangOpts().CPlusPlus ? "c++:" : "c:";
  id += GetFileName(decl) + ':' + std::to_string(sm.getFileOffset(loc));
  id += ':' + std::string(decl->getDeclKindName());
  if (const auto *named = clang::dyn_cast<clang::NamedDecl>(decl))
    id += ':' + named->getQualifiedNameAsString();
  if (decl->getLocation().isMacroID())
    id += ':' + std::to_string(
                    sm.getFileOffset(sm.getSpellingLoc(decl->getLocation())));
  return id;
}

void SymbolTable::Reserve(std::string name) {
  occupied_.insert(std::move(name));
}

std::string SymbolTable::Allocate(std::string key, std::string preferred,
                                  std::span<const std::string_view> suffixes) {
  if (auto it = spellings_.find(key); it != spellings_.end())
    return it->second;
  const auto occupied = [&](const std::string &name) {
    return occupied_.contains(name) ||
           std::ranges::any_of(suffixes, [&](std::string_view suffix) {
             return occupied_.contains(std::string(name).append(suffix));
           });
  };
  auto name = preferred;
  for (unsigned suffix = 2; occupied(name); ++suffix)
    name = preferred + '_' + std::to_string(suffix);
  occupied_.insert(name);
  for (auto suffix : suffixes)
    occupied_.insert(std::string(name).append(suffix));
  spellings_.emplace(std::move(key), name);
  return name;
}

std::string IdentifierStem(llvm::StringRef text) {
  std::string result;
  for (unsigned char c : text)
    if (std::isalnum(c) || c == '_')
      result += c;
    else if (result.empty() || result.back() != '_')
      result += '_';
  if (result.empty())
    result = "anonymous";
  if (std::isdigit(static_cast<unsigned char>(result.front())))
    result.insert(0, "type_");
  return result;
}

std::string Names::Helper(std::string stem, std::string identity,
                          std::span<const std::string_view> suffixes) {
  if (stem.starts_with("__c2tc_"))
    stem.erase(0, 7);
  return symbols_.Allocate("helper:" + identity,
                           "__c2tc_" + IdentifierStem(stem), suffixes);
}

std::string Names::ScopedName(const clang::NamedDecl *decl, std::string name) {
  for (auto *scope = decl->getDeclContext(); scope; scope = scope->getParent())
    if (const auto *fn = clang::dyn_cast<clang::FunctionDecl>(scope)) {
      name = GetName(fn->getCanonicalDecl()) + '_' + name;
      break;
    }
  EscapeTargetIdentifier(name, clang::isa<clang::TagDecl>(decl));
  return symbols_.Allocate("source:" + GetID(decl), std::move(name));
}

std::string Names::AnonymousName(const clang::TagDecl *decl) {
  if (auto *alias = decl->getTypedefNameForAnonDecl())
    return GetName(alias);
  const auto type = llvm_compat::CanonicalTagType(ctx_, decl);
  for (const auto *candidate : declarations_)
    if (const auto *value = clang::dyn_cast<clang::ValueDecl>(candidate)) {
      auto stored = ctx_.getBaseElementType(value->getType());
      if (!ctx_.hasSameUnqualifiedType(stored, type))
        continue;
      if (const auto *field = clang::dyn_cast<clang::FieldDecl>(value))
        return symbols_.Allocate("source:" + GetID(decl),
                                 GetName(field->getParent()) + '_' +
                                     GetName(field));
      if (value->getIdentifier())
        return ScopedName(decl, value->getNameAsString() + "_type");
    }
  if (const auto *parent =
          clang::dyn_cast<clang::RecordDecl>(decl->getDeclContext()))
    return symbols_.Allocate("source:" + GetID(decl),
                             GetName(parent) + '_' + decl->getKindName().str());
  return ScopedName(decl,
                    std::string("anonymous_") + decl->getKindName().str());
}

std::string Names::TypeStem(clang::QualType type) {
  type = type.getCanonicalType().getUnqualifiedType();
  if (type->isFunctionPointerType())
    return "callback";
  if (type->isPointerType())
    return TypeStem(type->getPointeeType()) + "_ptr";
  if (auto *array = ctx_.getAsArrayType(type))
    return TypeStem(array->getElementType()) + "_array";
  if (const auto *tag = type->getAsTagDecl())
    return GetName(tag);
  return IdentifierStem(type.getAsString());
}

std::string Names::FunctionPointerName(clang::QualType type) {
  type = type.getCanonicalType().getUnqualifiedType();
  std::string stem;
  for (const auto *decl : declarations_)
    if (const auto *alias = clang::dyn_cast<clang::TypedefNameDecl>(decl);
        alias &&
        ctx_.hasSameUnqualifiedType(alias->getUnderlyingType(), type)) {
      stem = GetName(alias);
      break;
    }
  if (stem.empty())
    for (const auto *decl : declarations_)
      if (const auto *field = clang::dyn_cast<clang::FieldDecl>(decl);
          field && ctx_.hasSameUnqualifiedType(field->getType(), type)) {
        stem = GetName(field->getParent()) + '_' + GetName(field);
        break;
      }
  if (stem.empty())
    for (const auto *decl : declarations_)
      if (const auto *value = clang::dyn_cast<clang::VarDecl>(decl);
          value && value->getIdentifier() &&
          ctx_.hasSameUnqualifiedType(value->getType(), type)) {
        stem = GetName(value);
        break;
      }
  if (stem.empty())
    stem = "callback";
  if (!stem.ends_with("_fn"))
    stem += "_fn";
  return Helper(stem, "function-type:" + type.getAsString());
}

bool IsRuntimeFunction(std::string_view name) {
  if (name == "option_unwrap" || name == "safe_swap")
    return true;
  return name.starts_with("c2tc_") &&
         std::ranges::find(target_runtime_types, name) !=
             std::end(target_runtime_types);
}

void EscapeTargetIdentifier(std::string &name, bool member_or_type) {
  if (!name.empty() &&
      std::ranges::all_of(name, [](char c) { return c == '_'; })) {
    name += '_';
  }
  auto escape = [&](auto &reserved) {
    for (auto keyword : reserved) {
      if (!name.starts_with(keyword))
        continue;
      auto suffix = std::string_view(name).substr(keyword.size());
      if (std::ranges::all_of(suffix, [](char c) { return c == '_'; })) {
        name += '_';
        return true;
      }
    }
    return false;
  };
  if (escape(target_keywords) || escape(target_runtime_types))
    return;

  if (member_or_type)
    escape(target_record_methods);
}

std::string Names::GetName(const clang::NamedDecl *decl) {
  decl = clang::cast<clang::NamedDecl>(decl->getCanonicalDecl());
  if (auto it = names_.find(decl); it != names_.end())
    return it->second;
  auto name = ComputeName(decl);
  names_.emplace(decl, name);
  return name;
}

std::string Names::ComputeName(const clang::NamedDecl *decl) {
  if ((clang::isa<clang::TypedefNameDecl>(decl) &&
       decl->getDeclContext()->isFunctionOrMethod() &&
       clang::cast<clang::TypedefNameDecl>(decl)
           ->getUnderlyingType()
           ->getAsTagDecl()) ||
      (clang::isa<clang::EnumConstantDecl>(decl) &&
       decl->getDeclContext()->getParent()->isFunctionOrMethod()))
    return ScopedName(decl, decl->getNameAsString());
  if (clang::isa<clang::FieldDecl>(decl) && !decl->getIdentifier())
    return symbols_.Allocate("source:" + GetID(decl), "anonymous");
  if (const auto *tag = clang::dyn_cast<clang::TagDecl>(decl)) {
    if (!tag->getIdentifier())
      return AnonymousName(tag);
    auto name = tag->getNameAsString();
    if (tag->getDeclContext()->isFunctionOrMethod())
      return ScopedName(tag, std::move(name));
    for (const auto *other : declarations_) {
      if (!other->getIdentifier() || other->getName() != tag->getName() ||
          other->getDeclContext() != tag->getDeclContext() ||
          clang::isa<clang::TagDecl>(other))
        continue;
      if (const auto *alias = clang::dyn_cast<clang::TypedefNameDecl>(other);
          alias && ctx_.hasSameType(alias->getUnderlyingType(),
                                    llvm_compat::CanonicalTagType(ctx_, tag)))
        continue;
      return ScopedName(tag, name + '_' + tag->getKindName().str());
    }
    EscapeTargetIdentifier(name, true);
    return name;
  }
  if (const auto *var = clang::dyn_cast<clang::VarDecl>(decl)) {
    if (var->isStaticLocal())
      return ScopedName(var, var->getNameAsString());
    if (var->hasLocalStorage() && var->getIdentifier())
      for (const auto *other : declarations_)
        if (const auto *tag = clang::dyn_cast<clang::TagDecl>(other)) {
          const auto *alias = tag->getTypedefNameForAnonDecl();
          if ((tag->getIdentifier() && tag->getName() == var->getName()) ||
              (alias && alias->getName() == var->getName()))
            return ScopedName(var, var->getNameAsString() + "_value");
        }
  }
  auto name = decl->getNameAsString();
  if (const auto *fn = clang::dyn_cast<clang::FunctionDecl>(decl);
      fn && !ctx_.getLangOpts().CPlusPlus && fn->hasExternalFormalLinkage() &&
      IsUserDefinedDecl(fn) &&
      (clang::Builtin::Context::isBuiltinFunc(fn->getName()) ||
       ctx_.getSourceManager().isInSystemHeader(fn->getLocation())))
    name = symbols_.Allocate("source:" + GetID(fn), "__c2tc_user_" + name);
  if (name.empty()) {
    if (const auto *param = clang::dyn_cast<clang::ParmVarDecl>(decl))
      return "_a" + std::to_string(param->getFunctionScopeIndex());
    llvm::report_fatal_error("[C2TC-INTERNAL] unexpected unnamed declaration");
  }
  EscapeTargetIdentifier(
      name, clang::isa<clang::FieldDecl, clang::TypedefNameDecl>(decl));
  return name;
}

std::string TargetIdentifier(std::string name) {
  EscapeTargetIdentifier(name);
  return name;
}
} // namespace cpp2rust::converter2
