#include "protocols/role.h"

#include <clang/AST/Decl.h>

#include <cstddef>
#include <string>

namespace cpp2rust::protocols {
namespace {

bool IsEightBitChar(clang::QualType type) {
  const auto *builtin = type.getUnqualifiedType()->getAs<clang::BuiltinType>();
  if (!builtin)
    return false;
  switch (builtin->getKind()) {
  case clang::BuiltinType::Char_S:
  case clang::BuiltinType::Char_U:
  case clang::BuiltinType::SChar:
  case clang::BuiltinType::UChar:
    return true;
  default:
    return false;
  }
}

bool IsPointerToScalarOrVoid(clang::QualType type) {
  type = type.getUnqualifiedType();
  if (!type->isPointerType())
    return false;
  clang::QualType pointee = type->getPointeeType().getUnqualifiedType();
  return pointee->isVoidType() || IsScalar(pointee);
}

bool IsPointerToPointerToChar(clang::QualType type) {
  type = type.getUnqualifiedType();
  return type->isPointerType() && type->getPointeeType()->isPointerType() &&
         IsCChar(type->getPointeeType()->getPointeeType());
}

bool IsPointerToPointer(clang::QualType type) {
  type = type.getUnqualifiedType();
  return type->isPointerType() && type->getPointeeType()->isPointerType();
}

clang::QualType InElement(clang::QualType type) {
  return type->isPointerType() ? type->getPointeeType().getUnqualifiedType()
                               : clang::QualType();
}

clang::QualType OutElement(clang::QualType type, Access access) {
  if (!type->isPointerType())
    return clang::QualType();
  clang::QualType pointee = type->getPointeeType();
  if ((access == Access::Out || access == Access::InOut) &&
      pointee->isPointerType())
    return pointee->getPointeeType().getUnqualifiedType();
  return pointee.getUnqualifiedType();
}

bool FitsKind(Kind kind, clang::QualType type, bool is_return) {
  type = type.getUnqualifiedType();
  switch (kind) {
  case Kind::Scalar:
    return is_return ? (type->isVoidType() || IsScalar(type)) : IsScalar(type);
  case Kind::CString:
    return type->isPointerType() && IsCChar(type->getPointeeType());
  case Kind::Buffer:
  case Kind::Array:
    return type->isPointerType() &&
           (IsCChar(type->getPointeeType()) ||
            IsScalar(type->getPointeeType().getUnqualifiedType()) ||
            type->getPointeeType()->isVoidType());
  case Kind::Pointer:
    return type->isPointerType() &&
           (IsPointerToScalarOrVoid(type) || IsPointerToPointerToChar(type) ||
            IsPointerToPointer(type) ||
            (!is_return && type->getPointeeType()->isRecordType()));
  case Kind::Handle:
  case Kind::Opaque:
    return type->isPointerType();
  case Kind::Callback:
    return type->isFunctionPointerType();
  case Kind::VaList:
    return true;
  }
  return false;
}

bool ValidateOwnership(Kind kind, Access access, Ownership ownership,
                       std::string &error) {
  if (kind == Kind::Scalar) {
    if (ownership != Ownership::None) {
      error = "scalar role cannot own a value";
      return false;
    }
    return true;
  }
  if (kind == Kind::Handle || kind == Kind::Callback || kind == Kind::Opaque ||
      kind == Kind::VaList)
    return true;
  if (kind == Kind::Buffer || kind == Kind::Array) {
    if (ownership != Ownership::Borrowed) {
      error = "buffer/array roles must be borrowed";
      return false;
    }
    return true;
  }
  if (kind == Kind::CString) {
    if (access == Access::In) {
      if (ownership != Ownership::Borrowed &&
          ownership != Ownership::TransferIn &&
          ownership != Ownership::Retained) {
        error = "input cstring ownership must be borrowed/transfer_in/retained";
        return false;
      }
      return true;
    }
    if (access == Access::InOut || access == Access::Out) {
      if (ownership != Ownership::Borrowed) {
        error = "writable cstring must be borrowed";
        return false;
      }
      return true;
    }
    if (access == Access::Return) {
      if (ownership != Ownership::Copy && ownership != Ownership::Owned) {
        error = "cstring return supports copy or owned only";
        return false;
      }
      return true;
    }
    error = "cstring out is not supported";
    return false;
  }
  // Pointer.
  if (access == Access::In) {
    if (ownership != Ownership::Borrowed &&
        ownership != Ownership::TransferIn &&
        ownership != Ownership::Retained) {
      error = "input pointer ownership must be borrowed/transfer_in/retained";
      return false;
    }
    return true;
  }
  if (access == Access::InOut) {
    if (ownership != Ownership::Borrowed && ownership != Ownership::Interior) {
      error = "inout pointer must be borrowed or interior";
      return false;
    }
    return true;
  }
  if (access == Access::Out) {
    if (ownership != Ownership::Borrowed && ownership != Ownership::Interior &&
        ownership != Ownership::Owned && ownership != Ownership::Copy) {
      error = "out pointer ownership must be borrowed/interior/owned/copy";
      return false;
    }
    return true;
  }
  if (access == Access::Return) {
    if (ownership != Ownership::Interior) {
      error = "return pointer ownership must be interior with tied_to";
      return false;
    }
    return true;
  }
  error = "invalid pointer access";
  return false;
}

// tied_to 指向的是本次原生调用实际借出的视图，不是任意相同类型的参数。
bool ValidateInterior(const clang::FunctionProtoType &proto,
                      const FunctionRoles &roles, const Role &role,
                      clang::QualType type, std::string &error) {
  if (!role.tied_to || *role.tied_to >= proto.getNumParams()) {
    error = "interior role needs a valid tied_to";
    return false;
  }
  const auto tied_type = proto.getParamType(*role.tied_to);
  const auto element = OutElement(type, role.access);
  if (!tied_type->isPointerType() || element.isNull() || !IsScalar(element) ||
      element.getCanonicalType() != InElement(tied_type).getCanonicalType()) {
    error = "interior role needs a matching scalar pointer source";
    return false;
  }
  if (role.access != Access::Return &&
      !type->getPointeeType()->isPointerType()) {
    error = "interior output role requires T**";
    return false;
  }
  for (const auto &param : roles.params) {
    if (param.index != *role.tied_to)
      continue;
    const auto &source = param.role;
    if (source.ownership == Ownership::Borrowed &&
        (source.kind == Kind::Pointer || source.kind == Kind::Buffer ||
         source.kind == Kind::CString || source.kind == Kind::Array))
      return true;
  }
  error =
      "interior tied_to must have a borrowed pointer/string/buffer/array view";
  return false;
}

} // namespace

bool IsBaseKind(Kind kind) {
  return kind == Kind::Scalar || kind == Kind::CString ||
         kind == Kind::Buffer || kind == Kind::Array || kind == Kind::Pointer;
}

bool IsSpecialKind(Kind kind) {
  return kind == Kind::Handle || kind == Kind::Callback ||
         kind == Kind::Opaque || kind == Kind::VaList;
}

bool IsCChar(clang::QualType type) { return IsEightBitChar(type); }

bool IsTStarStarRole(const Role &role) {
  return role.kind == Kind::Pointer &&
         (role.access == Access::Out || role.access == Access::InOut ||
          role.access == Access::Return) &&
         (role.ownership == Ownership::Interior ||
          role.ownership == Ownership::Owned ||
          role.ownership == Ownership::Copy);
}

bool IsScalar(clang::QualType type) {
  type = type.getUnqualifiedType();
  return type->isArithmeticType() || type->isEnumeralType();
}

std::string_view ToString(Kind kind) {
  switch (kind) {
  case Kind::Scalar:
    return "scalar";
  case Kind::CString:
    return "cstring";
  case Kind::Buffer:
    return "buffer";
  case Kind::Array:
    return "array";
  case Kind::Pointer:
    return "pointer";
  case Kind::Handle:
    return "handle";
  case Kind::Callback:
    return "callback";
  case Kind::Opaque:
    return "opaque";
  case Kind::VaList:
    return "va_list";
  }
  return "scalar";
}

std::string_view ToString(Access access) {
  switch (access) {
  case Access::In:
    return "in";
  case Access::Out:
    return "out";
  case Access::InOut:
    return "inout";
  case Access::Return:
    return "return";
  }
  return "in";
}

std::string_view ToString(Ownership ownership) {
  switch (ownership) {
  case Ownership::None:
    return "none";
  case Ownership::Borrowed:
    return "borrowed";
  case Ownership::Interior:
    return "interior";
  case Ownership::Owned:
    return "owned";
  case Ownership::Copy:
    return "copy";
  case Ownership::TransferIn:
    return "transfer_in";
  case Ownership::Retained:
    return "retained";
  }
  return "none";
}

std::optional<Kind> ParseKind(llvm::StringRef text) {
  if (text == "scalar")
    return Kind::Scalar;
  if (text == "cstring")
    return Kind::CString;
  if (text == "buffer")
    return Kind::Buffer;
  if (text == "array")
    return Kind::Array;
  if (text == "pointer")
    return Kind::Pointer;
  if (text == "handle")
    return Kind::Handle;
  if (text == "callback")
    return Kind::Callback;
  if (text == "opaque")
    return Kind::Opaque;
  if (text == "va_list")
    return Kind::VaList;
  return std::nullopt;
}

std::optional<Access> ParseAccess(llvm::StringRef text) {
  if (text == "in")
    return Access::In;
  if (text == "out")
    return Access::Out;
  if (text == "inout")
    return Access::InOut;
  if (text == "return")
    return Access::Return;
  return std::nullopt;
}

std::optional<Ownership> ParseOwnership(llvm::StringRef text) {
  if (text == "none")
    return Ownership::None;
  if (text == "borrowed")
    return Ownership::Borrowed;
  if (text == "interior")
    return Ownership::Interior;
  if (text == "owned")
    return Ownership::Owned;
  if (text == "copy")
    return Ownership::Copy;
  if (text == "transfer_in")
    return Ownership::TransferIn;
  if (text == "retained")
    return Ownership::Retained;
  return std::nullopt;
}

bool ValidateCapabilities(const Role &role, std::string &error) {
  if (role.ownership == Ownership::Retained) {
    error = "[C2TC-UNSUPPORTED] retained ownership is not supported yet";
    return false;
  }
  switch (role.kind) {
  case Kind::Scalar:
    return true;
  case Kind::CString:
    if (role.access == Access::In || role.access == Access::InOut ||
        role.access == Access::Out) {
      if (role.ownership == Ownership::Borrowed)
        return true;
      error = "[C2TC-UNSUPPORTED] cstring input supports borrowed only";
      return false;
    }
    if (role.access == Access::Return) {
      if (role.ownership == Ownership::Copy ||
          role.ownership == Ownership::Owned)
        return true;
      error = "[C2TC-UNSUPPORTED] cstring return supports copy or owned";
      return false;
    }
    error = "[C2TC-UNSUPPORTED] cstring output is not supported";
    return false;
  case Kind::Buffer:
  case Kind::Array:
    if (role.ownership != Ownership::Borrowed) {
      error =
          "[C2TC-UNSUPPORTED] buffer/array currently supports borrowed only";
      return false;
    }
    return true;
  case Kind::Pointer:
    if (role.access == Access::In || role.access == Access::InOut) {
      if (role.ownership == Ownership::Borrowed ||
          (role.access == Access::InOut &&
           role.ownership == Ownership::Interior))
        return true;
      error = "[C2TC-UNSUPPORTED] pointer input supports borrowed only";
      return false;
    }
    if (role.access == Access::Out) {
      if (role.ownership == Ownership::Borrowed ||
          role.ownership == Ownership::Interior ||
          role.ownership == Ownership::Owned ||
          role.ownership == Ownership::Copy)
        return true;
      error = "[C2TC-UNSUPPORTED] pointer out supports "
              "borrowed/interior/owned/copy";
      return false;
    }
    if (role.access == Access::Return) {
      if (role.ownership == Ownership::Interior)
        return true;
      error =
          "[C2TC-UNSUPPORTED] pointer return currently supports interior only";
      return false;
    }
    error = "[C2TC-UNSUPPORTED] pointer return is not supported yet";
    return false;
  case Kind::Handle:
    if (role.access == Access::In) {
      if (role.ownership == Ownership::Borrowed ||
          role.ownership == Ownership::TransferIn)
        return true;
      error =
          "[C2TC-UNSUPPORTED] handle input supports borrowed or transfer_in";
      return false;
    }
    if (role.access == Access::Out) {
      if (role.ownership == Ownership::Owned)
        return true;
      error = "[C2TC-UNSUPPORTED] handle output supports owned only";
      return false;
    }
    if (role.access == Access::Return) {
      if (role.optional) {
        error =
            "[C2TC-UNSUPPORTED] optional handle return is not supported yet";
        return false;
      }
      if (role.ownership == Ownership::Owned)
        return true;
      error = "[C2TC-UNSUPPORTED] handle return supports owned only";
      return false;
    }
    return false;
  default:
    error = "[C2TC-UNSUPPORTED] special role handler is not implemented";
    return false;
  }
}

bool ValidateRoles(const clang::FunctionProtoType &proto,
                   const FunctionRoles &roles, std::string &error) {
  const unsigned count = proto.getNumParams();
  std::vector<bool> seen(count, false);
  for (const auto &param : roles.params) {
    if (param.index >= count) {
      error = "role index out of range";
      return false;
    }
    if (seen[param.index]) {
      error = "duplicate role for parameter";
      return false;
    }
    seen[param.index] = true;
    clang::QualType type = proto.getParamType(param.index);
    const Role &role = param.role;
    if (role.tied_to && role.ownership != Ownership::Interior) {
      error = "tied_to requires interior ownership";
      return false;
    }
    if (role.write_if &&
        (!proto.getReturnType()->isIntegralOrEnumerationType() ||
         (!IsTStarStarRole(role) &&
          !(role.kind == Kind::Handle && role.access == Access::Out)))) {
      error = "write_if requires an integer result and a pointer/handle output "
              "slot";
      return false;
    }
    if (!FitsKind(role.kind, type, false)) {
      error = std::string("parameter type does not match role ") +
              std::string(ToString(role.kind));
      return false;
    }
    if (!ValidateOwnership(role.kind, role.access, role.ownership, error))
      return false;
    if (role.kind == Kind::Pointer && type->isPointerType() &&
        type->getPointeeType()->isRecordType() &&
        role.ownership != Ownership::Borrowed) {
      error =
          "[C2TC-UNSUPPORTED] record pointer currently supports borrowed only";
      return false;
    }
    if (role.access == Access::Return) {
      error = "parameter role cannot use access=return";
      return false;
    }
    if (role.length_index &&
        (role.fixed_length || *role.length_index >= count ||
         !proto.getParamType(*role.length_index)->isIntegerType())) {
      error = "length_index needs an integer parameter and cannot combine with "
              "fixed_length";
      return false;
    }
    if (role.kind == Kind::CString) {
      if (role.access == Access::Out && !role.length_index &&
          !role.fixed_length) {
        error = "output cstring needs length_index or fixed_length capacity";
        return false;
      }
      if (role.access == Access::In &&
          (role.length_index || role.fixed_length)) {
        error = "input cstring uses its NUL terminator; use buffer for a "
                "bounded input";
        return false;
      }
    }
    if (role.kind == Kind::Buffer) {
      if (!role.length_index || *role.length_index >= count ||
          !proto.getParamType(*role.length_index)->isIntegerType()) {
        error = "buffer role needs a valid integer length_index";
        return false;
      }
    }
    if (role.kind == Kind::Array && !role.fixed_length.has_value()) {
      error = "array role needs fixed_length";
      return false;
    }
    if (role.ownership == Ownership::Interior &&
        !ValidateInterior(proto, roles, role, type, error))
      return false;
    if ((role.ownership == Ownership::Owned ||
         role.ownership == Ownership::Copy) &&
        role.access == Access::Out &&
        !(type->isPointerType() && type->getPointeeType()->isPointerType())) {
      error = "owned/copy out role requires T**";
      return false;
    }
    if (!ValidateCapabilities(role, error))
      return false;
    if (role.ownership == Ownership::Owned && role.deallocator.empty()) {
      error = "owned role needs a deallocator";
      return false;
    }
    if ((role.access == Access::In || role.access == Access::InOut) &&
        type->isPointerType() && type->getPointeeType()->isPointerType() &&
        !IsTStarStarRole(role)) {
      error = "[C2TC-UNSUPPORTED] pointer-to-pointer input is not supported";
      return false;
    }
    if (role.access != Access::In && type->isPointerType() &&
        type->getPointeeType().isConstQualified()) {
      error = "writable pointer has const pointee";
      return false;
    }
    if (role.optional && role.kind != Kind::Pointer &&
        role.kind != Kind::Handle) {
      error = "optional is only supported on pointer/handle roles";
      return false;
    }
    if (role.optional && role.kind == Kind::Handle &&
        role.access == Access::In) {
      error = "[C2TC-UNSUPPORTED] optional handle input is not supported yet";
      return false;
    }
  }
  if (roles.params.size() != count) {
    error = "every parameter needs exactly one role";
    return false;
  }

  const Role &ret = roles.return_role;
  if (ret.write_if) {
    error = "write_if belongs to an output parameter, not the return role";
    return false;
  }
  if (ret.tied_to && ret.ownership != Ownership::Interior) {
    error = "tied_to requires interior ownership";
    return false;
  }
  if (!FitsKind(ret.kind, proto.getReturnType(), true)) {
    error = std::string("return type does not match role ") +
            std::string(ToString(ret.kind));
    return false;
  }
  if (!ValidateOwnership(ret.kind, Access::Return, ret.ownership, error))
    return false;
  if (ret.kind == Kind::Buffer || ret.kind == Kind::Array) {
    error = "buffer/array cannot be a return role";
    return false;
  }
  if (ret.ownership == Ownership::Owned && ret.deallocator.empty()) {
    error = "owned return needs a deallocator";
    return false;
  }
  if (ret.ownership == Ownership::Interior &&
      !ValidateInterior(proto, roles, ret, proto.getReturnType(), error))
    return false;
  if (!ValidateCapabilities(ret, error))
    return false;
  return true;
}

} // namespace cpp2rust::protocols
