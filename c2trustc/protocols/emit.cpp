#include "protocols/emit.h"

#include <clang/AST/ASTContext.h>
#include <clang/AST/Decl.h>
#include <clang/Basic/SourceManager.h>

#include <algorithm>
#include <limits>
#include <set>

namespace cpp2rust::protocols {
namespace {

// 统一 wrapper 参数名：__c2tc_arg0、__c2tc_arg1...
std::string ArgName(unsigned index) {
  return "__c2tc_arg" + std::to_string(index);
}

std::string WriteConditionExpr(const Role &role) {
  if (!role.write_if)
    return "true";
  const auto &condition = *role.write_if;
  const auto value = condition.value == std::numeric_limits<int64_t>::min()
                         ? "(-9223372036854775807LL - 1LL)"
                         : std::to_string(condition.value) + "LL";
  return "(__c2tc_result " + condition.op + " " + value + ")";
}

// borrowed 所有权策略：建立 strong root + borrow guard，返回 raw 表达式。
// 具体 raw 形状由 representation 的 raw_from_deref 决定。
struct BorrowAccess {
  std::vector<std::string> setup;
  std::string raw;
};

BorrowAccess BuildBorrowAccess(
    const std::string &elem, const std::string &arg, unsigned index,
    bool mutable_access,
    const std::function<std::string(const std::string &)> &raw_from_deref) {
  const std::string idx = std::to_string(index);
  BorrowAccess access;
  access.setup.push_back("if(" + arg +
                         ".is_null()) c2tc_fail(\"ub: null boundary "
                         "argument\");");
  access.setup.push_back("StrongPtr<" + elem + "> __c2tc_root" + idx + "= " +
                         arg + ".upgrade();");
  const std::string guard = "__c2tc_guard" + idx;
  if (mutable_access) {
    access.setup.push_back("BorrowMut<" + elem + "> " + guard +
                           "= __c2tc_root" + idx + ".borrow_mut();");
  } else {
    access.setup.push_back("BorrowRef<" + elem + "> " + guard +
                           "= __c2tc_root" + idx + ".borrow();");
  }
  access.raw = raw_from_deref(guard + ".deref()");
  return access;
}

// scalar 按值传递，不需要 guard。
std::optional<ParamOps> BuildScalarOps(const TypeNameFn &name,
                                       clang::QualType type, unsigned index) {
  ParamOps ops;
  ops.declaration = name(type) + " " + ArgName(index);
  ops.raw = ArgName(index);
  return ops;
}

std::optional<ParamOps> BuildSizedParam(const Role &, const TypeNameFn &,
                                        clang::QualType, unsigned);

// 字符串输入复制为有界的 NUL 视图；可写字符串复用字节切片及原根写回。
std::optional<ParamOps> BuildCStringOps(const Role &role,
                                        const TypeNameFn &name,
                                        clang::QualType type, unsigned index) {
  if (!type->isPointerType() || role.ownership != Ownership::Borrowed)
    return std::nullopt;
  const auto pointee = type->getPointeeType();
  const auto idx = std::to_string(index), arg = ArgName(index);
  const auto elem = name(pointee.getUnqualifiedType());
  if (role.access == Access::In) {
    ParamOps ops;
    ops.declaration = "Ptr<" + elem + "> " + arg;
    ops.setup = {"Vec<" + elem + "> __c2tc_str" + idx + " = " + arg +
                     ".to_c_bytes();",
                 "c2tc_discard(" + arg +
                     ".read_at((ptrdiff_t)__c2tc_str" + idx + ".length()));",
                 "__c2tc_str" + idx + ".push((" + elem + ")0);"};
    ops.raw = "(" + std::string(pointee.isConstQualified() ? "const " : "") +
              elem + " *)" + "__c2tc_str" + idx +
              (pointee.isConstQualified() ? ".get(0)" : ".get_mut(0)");
    ops.extent = "__c2tc_str" + idx + ".length()";
    return ops;
  }
  if (pointee.isConstQualified())
    return std::nullopt;
  if (role.length_index || role.fixed_length) {
    auto ops = BuildSizedParam(role, name, pointee, index);
    if (ops && role.access == Access::InOut) {
      ops->setup.insert(ops->setup.begin(), "size_t __c2tc_text" + idx + " = " +
                                                arg + ".c_str_length();");
      ops->setup.push_back(
          "if (__c2tc_text" + idx + " >= __c2tc_count" + idx +
          ") c2tc_fail(\"ub: boundary string exceeds capacity\");");
    }
    return ops;
  }
  if (role.access != Access::InOut)
    return std::nullopt;
  ParamOps ops;
  ops.declaration = "Ptr<" + elem + "> " + arg;
  ops.setup = {
      "size_t __c2tc_count" + idx + " = " + arg + ".c_str_length() + 1;",
      "StrongPtr<" + elem + "> __c2tc_root" + idx + " = " + arg + ".upgrade();",
      "ByteSliceBorrow<" + elem + "> __c2tc_guard" + idx +
          " = ByteSliceBorrow<" + elem + ">::new(&_Const __c2tc_root" + idx +
          ", __c2tc_count" + idx + ", true, false);"};
  ops.raw = "(" + elem + " *)__c2tc_guard" + idx + ".write_data()";
  ops.extent = "__c2tc_count" + idx;
  return ops;
}

// void* byte buffer representation.
std::optional<ParamOps> BuildSizedParam(const Role &role,
                                        const TypeNameFn &name,
                                        clang::QualType pointee,
                                        unsigned index) {
  if (role.ownership != Ownership::Borrowed || role.optional ||
      (role.access != Access::In && pointee.isConstQualified()))
    return std::nullopt;
  const std::string idx = std::to_string(index);
  const std::string arg = ArgName(index);
  const bool erased = pointee->isVoidType();
  const bool bytes = erased || IsCChar(pointee);
  const bool writable =
      role.access != Access::In || !pointee.isConstQualified();
  const std::string element =
      erased ? "unsigned char" : name(pointee.getUnqualifiedType());
  const std::string count = "__c2tc_count" + idx;
  const std::string guard = "__c2tc_guard" + idx;
  ParamOps ops;
  ops.declaration = (erased ? "AnyPtr" : "Ptr<" + element + ">") + " " + arg;
  if (role.length_index) {
    const auto length = ArgName(*role.length_index);
    const auto length_type = "__typeof__(" + length + ")";
    ops.setup.push_back("size_t " + count + " = (size_t)" + length + ";");
    ops.setup.push_back("if (" + length + " < (" + length_type + ")0 || (" +
                        length_type + ")" + count + " != " + length +
                        ") c2tc_fail(\"ub: invalid boundary buffer length\");");
  } else {
    ops.setup.push_back("size_t " + count + " = " +
                        std::to_string(*role.fixed_length) + ";");
  }
  ops.extent = "c2tc_checked_byte_len(" + count + ", sizeof(" + element + "))";
  const auto mut = writable ? "true" : "false";
  const auto raw_type =
      std::string(writable ? "" : "const ") + (erased ? "void" : element);
  if (bytes) {
    auto pointer = arg;
    if (erased) {
      pointer = "__c2tc_bytes" + idx;
      ops.setup.push_back("Ptr<unsigned char> " + pointer + " = " + arg +
                          ".as_bytes();");
    }
    const auto root = "__c2tc_root" + idx;
    const auto guard_type = "ByteSliceBorrow<" + element + ">";
    ops.setup.push_back("StrongPtr<" + element + "> " + root + " = " + pointer +
                        ".upgrade();");
    ops.setup.push_back(guard_type + " " + guard + " = " + guard_type +
                        "::new(&_Const " + root + ", " + count + ", " + mut +
                        ", false);");
    ops.raw = "(" + raw_type + " *)" + guard +
              (writable ? ".write_data()" : ".read_data()");
  } else {
    const auto guard_type = "PtrSliceBorrow<" + element + ">";
    const auto slice = "__c2tc_slice" + idx;
    ops.setup.push_back(guard_type + " " + guard + " = " + guard_type +
                        "::new(&_Const " + arg + ", " + count + ", " + mut +
                        ");");
    ops.setup.push_back(std::string(writable ? "SliceMut<" : "Slice<") +
                        element + "> " + slice + " = " + guard +
                        (writable ? ".slice_mut();" : ".slice();"));
    ops.raw = slice + (writable ? ".as_mut_ptr()" : ".as_ptr()");
  }
  return ops;
}

// T** 出参由 raw 临时变量承接；owned/copy 仍只允许 char。
std::optional<ParamOps> BuildTStarStarParam(const Role &role,
                                            const TypeNameFn &name,
                                            clang::QualType type,
                                            unsigned index) {
  if (role.kind != Kind::Pointer || !IsTStarStarRole(role) ||
      !type->isPointerType() || !type->getPointeeType()->isPointerType())
    return std::nullopt;
  const clang::QualType element =
      type->getPointeeType()->getPointeeType().getUnqualifiedType();
  if (role.ownership != Ownership::Interior && !protocols::IsCChar(element))
    return std::nullopt;
  const std::string idx = std::to_string(index);
  ParamOps ops;
  ops.declaration = name(type) + " " + ArgName(index);
  ops.setup.push_back(type->getPointeeType().getAsString() + " __c2tc_raw" +
                      idx + "= nullptr;");
  ops.raw = "&__c2tc_raw" + idx;
  return ops;
}

std::string BoundaryGuardDeclaration(const std::string &element, unsigned index,
                                     bool const_read) {
  return "C2TCBoundaryArgument<" + element + "> __c2tc_guard" +
         std::to_string(index) + " = C2TCBoundaryArgument<" + element +
         ">::new(&_Const __c2tc_borrows, &_Const " + ArgName(index) + ", " +
         (const_read ? "false" : "true") + ");";
}

// Pointer/Buffer 的普通 Ptr<T> 表示。
std::optional<ParamOps> BuildPtrParam(const Role &role, const TypeNameFn &name,
                                      clang::QualType type, unsigned index) {
  clang::QualType pointee = type->getPointeeType();
  if (pointee->isPointerType())
    return std::nullopt;
  if (role.access == Access::In && role.ownership != Ownership::Borrowed)
    return std::nullopt;
  if (role.access != Access::In && pointee.isConstQualified())
    return std::nullopt;
  const std::string arg = ArgName(index);
  const std::string elem = name(pointee.getUnqualifiedType());
  ParamOps ops;
  ops.declaration = "Ptr<" + elem + "> " + arg;
  ops.extent = "sizeof(" + elem + ")";
  const bool const_read =
      role.access == Access::In && pointee.isConstQualified();
  ops.prepare.push_back("c2tc_boundary_require<" + elem +
                        ">(&_Mut __c2tc_borrows, &_Const " + arg + ", " +
                        (const_read ? "false" : "true") + ");");
  if (role.optional) {
    ops.optional_elem = elem;
    ops.optional_const =
        role.access == Access::In && pointee.isConstQualified();
    return ops;
  }
  const auto guard = "__c2tc_guard" + std::to_string(index);
  ops.setup.push_back(BoundaryGuardDeclaration(elem, index, const_read));
  ops.raw = (const_read ? "(const " + elem + " *)" : "(" + elem + " *)") +
            guard + ".address()";
  return ops;
}

// Buffer/Array/Pointer 的 representation 分派。
std::optional<ParamOps> BuildPointerLikeOps(const TypeNameFn &name,
                                            const Role &role,
                                            clang::QualType type,
                                            unsigned index) {
  if (!type->isPointerType())
    return std::nullopt;
  const clang::QualType pointee = type->getPointeeType();
  if (role.kind == Kind::Buffer || role.kind == Kind::Array)
    return BuildSizedParam(role, name, pointee, index);
  if (pointee->isVoidType())
    return std::nullopt;
  if (role.kind == Kind::Pointer && IsTStarStarRole(role))
    return BuildTStarStarParam(role, name, type, index);
  return BuildPtrParam(role, name, type, index);
}

// Handle 输入借用 raw；owned out 生成 raw 临时变量并等待 writeback。
std::optional<ParamOps> BuildHandleOps(const HandleRegistry &handles,
                                       const Role &role, clang::QualType type,
                                       unsigned index) {
  const std::string idx = std::to_string(index);
  const std::string arg = ArgName(index);

  if (role.access == Access::Out && role.ownership == Ownership::Owned) {
    auto ops = FindHandleOutOps(handles, type);
    if (!ops)
      return std::nullopt;
    ParamOps plan;
    plan.declaration = "Ptr<Ptr<" + ops->representation + ">> " + arg;
    plan.setup.push_back(ops->raw_type + " __c2tc_raw" + idx + "= nullptr;");
    plan.raw = "&__c2tc_raw" + idx;
    return plan;
  }

  if (role.access != Access::In || (role.ownership != Ownership::Borrowed &&
                                    role.ownership != Ownership::TransferIn))
    return std::nullopt;
  auto ops = FindHandleOps(handles, type);
  if (!ops)
    return std::nullopt;
  ParamOps plan;
  plan.declaration = "Ptr<" + ops->representation + "> " + arg;
  auto access = BuildBorrowAccess(
      ops->representation, arg, index, false,
      [&](const std::string &deref) { return ops->BorrowRaw(deref); });
  plan.setup = std::move(access.setup);
  plan.raw = std::move(access.raw);
  return plan;
}

// 输出和返回值共用恢复代码；结果暂存为受检值，结束输入借用后才提交槽位。
std::optional<std::vector<std::string>>
RecoverPointer(const HandleRegistry &handles, const Role &role,
               clang::QualType type, const TypeNameFn &name,
               const std::string &raw, const std::string &value,
               const std::vector<ParamOps> &params) {
  if (role.kind == Kind::Handle) {
    auto handle = FindHandleOps(handles, type);
    return handle ? handle->OwnedValue(raw, value) : std::nullopt;
  }
  std::vector<std::string> lines;
  if (role.ownership == Ownership::Interior) {
    if (!role.tied_to || *role.tied_to >= params.size() ||
        params[*role.tied_to].extent.empty())
      return std::nullopt;
    const auto tied = std::to_string(*role.tied_to);
    const auto offset = value + "_offset";
    lines.push_back("ptrdiff_t " + offset + " = -1;");
    lines.push_back(
        "_Unsafe { " + offset + " = c2tc_boundary_offset((const void *)" + raw +
        ", __c2tc_base" + tied + ", __c2tc_extent" + tied + ", sizeof(" +
        type->getPointeeType().getAsString() + ")); }");
    lines.push_back("if (" + offset + " >= 0) " + value + " = __c2tc_arg" +
                    tied + ".offset_by(" + offset + ");");
  } else if (role.ownership == Ownership::Copy ||
             role.ownership == Ownership::Owned) {
    if (!IsCChar(type->getPointeeType()))
      return std::nullopt;
    const auto elem = name(type->getPointeeType().getUnqualifiedType());
    lines.push_back("if (" + raw + " != nullptr) {");
    lines.push_back("_Unsafe { " + value + " = c2tc_copy_native_c_str<" + elem +
                    ">(" + raw + "); }");
    if (role.ownership == Ownership::Owned)
      lines.push_back("_Unsafe { " + role.deallocator + "((void *)" + raw +
                      "); }");
    lines.push_back("}");
  } else
    return std::nullopt;
  return lines;
}

// Each output group uses one raw slot and commits/adopts its value once.
std::vector<unsigned> PrepareOutputSlots(const clang::FunctionProtoType &proto,
                                         llvm::ArrayRef<const Role *> by_index,
                                         std::vector<ParamOps> &param_plans,
                                         const TypeNameFn &name) {
  std::vector<unsigned> output_slots;
  for (unsigned i = 0; i < proto.getNumParams(); ++i) {
    const auto &role = *by_index[i];
    if (!IsTStarStarRole(role) &&
        !(role.kind == Kind::Handle && role.access == Access::Out))
      continue;
    auto &plan = param_plans[i];
    const auto idx = std::to_string(i);
    const auto arg = ArgName(i);
    const auto slot = "__c2tc_slot" + idx;
    if (!role.optional)
      plan.setup.push_back(
          "if(" + arg +
          ".is_null()) c2tc_fail(\"ub: null boundary argument\");");
    plan.setup.push_back("_Bool __c2tc_commit" + idx + "= !" + arg +
                         ".is_null();");
    plan.setup.push_back("size_t __c2tc_location" + idx +
                         "= c2tc_ptr_storage_address(&_Const " + arg + ");");
    plan.setup.push_back(proto.getParamType(i).getAsString() + " " + slot +
                         "= nullptr;");
    plan.setup.push_back("_Unsafe { if(__c2tc_commit" + idx + ") " + slot +
                         "= " + plan.raw + "; }");
    for (unsigned j : output_slots) {
      const auto &previous = *by_index[j];
      const bool compatible = proto.getParamType(i).getCanonicalType() ==
                                  proto.getParamType(j).getCanonicalType() &&
                              role.kind == previous.kind &&
                              role.ownership == previous.ownership &&
                              role.tied_to == previous.tied_to &&
                              role.deallocator == previous.deallocator;
      plan.setup.push_back("if(__c2tc_location" + idx +
                           " != 0 && __c2tc_location" + idx +
                           " == __c2tc_location" + std::to_string(j) + ") {");
      if (compatible)
        plan.setup.push_back("_Unsafe { " + slot + "= __c2tc_slot" +
                             std::to_string(j) + "; } __c2tc_commit" + idx +
                             "= false;");
      else
        plan.setup.push_back(
            "c2tc_fail(\"ub: incompatible boundary output aliases\");");
      plan.setup.push_back("}");
    }
    plan.raw = slot;
    if (role.access == Access::InOut) {
      const auto value = "__c2tc_before" + idx;
      // read() 返回槽里的 Ptr；坐标检查结束后立即释放它，再建立输入视图。
      plan.setup.push_back("struct C2TCPointerPosition " + value + " = {0};");
      plan.setup.push_back("if (!" + arg + ".is_null()) {");
      plan.setup.push_back(name(proto.getParamType(i)->getPointeeType()) + " " +
                           value + "_value = " + arg + ".read();");
      plan.setup.push_back(value + " = c2tc_boundary_input(&_Const " + value +
                           "_value);");
      plan.setup.push_back("}");
    }
    output_slots.push_back(i);
  }

  return output_slots;
}

} // namespace

// 按 kind 分派具体参数生成器；未实现 kind 返回 nullopt。
std::optional<ParamOps> BuildParamOps(const HandleRegistry &handles,
                                      const Role &role, clang::QualType type,
                                      unsigned index, const TypeNameFn &name) {
  switch (role.kind) {
  case Kind::Scalar:
    return BuildScalarOps(name, type, index);
  case Kind::CString:
    return BuildCStringOps(role, name, type, index);
  case Kind::Buffer:
  case Kind::Array:
  case Kind::Pointer:
    return BuildPointerLikeOps(name, role, type, index);
  case Kind::Handle:
    return BuildHandleOps(handles, role, type, index);
  default:
    return std::nullopt;
  }
}

std::optional<ReturnOps> BuildReturnOps(const HandleRegistry &handles,
                                        const Role &role,
                                        clang::QualType return_type,
                                        const TypeNameFn &name,
                                        const std::vector<ParamOps> &params) {
  ReturnOps ops;
  ops.declaration_type = name(return_type);
  if (role.kind == Kind::Scalar) {
    if (return_type->isVoidType())
      ops.call_kind = ReturnOps::CallKind::None;
    else {
      ops.call_kind = ReturnOps::CallKind::Scalar;
      ops.result_declaration = ops.declaration_type + " __c2tc_result;";
    }
    return ops;
  }
  if (!return_type->isPointerType())
    return std::nullopt;
  auto recovered = RecoverPointer(handles, role, return_type, name,
                                  "__c2tc_raw_result", "__c2tc_return", params);
  if (!recovered)
    return std::nullopt;
  ops.call_kind = ReturnOps::CallKind::Raw;
  ops.result_declaration =
      return_type.getAsString() + " __c2tc_raw_result = nullptr; " +
      ops.declaration_type + " __c2tc_return = " + ops.declaration_type +
      "::null();";
  ops.post = std::move(*recovered);
  return ops;
}

std::string WrapperName(const clang::FunctionDecl &decl) {
  return "__c2tc_boundary_" + decl.getCanonicalDecl()->getNameAsString();
}

std::optional<BoundaryWrapper> EmitWrapper(const clang::FunctionDecl &function,
                                           const FunctionRoles &roles,
                                           const HandleRegistry &handles,
                                           const TypeNameFn &type_name) {
  const auto *canonical = function.getCanonicalDecl();
  const auto *proto = function.getType()->getAs<clang::FunctionProtoType>();
  if (!proto)
    return std::nullopt;
  std::string error;
  if (!protocols::ValidateRoles(*proto, roles, error))
    return std::nullopt;

  const unsigned count = proto->getNumParams();
  if (roles.params.size() != count)
    return std::nullopt;
  std::vector<const Role *> by_index(count, nullptr);
  for (const auto &param : roles.params)
    by_index[param.index] = &param.role;
  for (unsigned i = 0; i < count; ++i)
    if (!by_index[i])
      return std::nullopt;

  const auto &ret = roles.return_role;
  const bool owned_return =
      ret.kind == Kind::CString && ret.ownership == Ownership::Owned;
  std::vector<protocols::ParamOps> param_plans;
  param_plans.reserve(count);
  for (unsigned i = 0; i < count; ++i) {
    auto plan = protocols::BuildParamOps(handles, *by_index[i],
                                         proto->getParamType(i), i, type_name);
    if (!plan)
      return std::nullopt;
    param_plans.push_back(std::move(*plan));
  }

  const auto output_slots =
      PrepareOutputSlots(*proto, by_index, param_plans, type_name);

  std::vector<std::string> raw_exprs(count);
  for (unsigned i = 0; i < count; ++i)
    raw_exprs[i] = param_plans[i].raw;

  auto return_ops = protocols::BuildReturnOps(
      handles, ret, proto->getReturnType(), type_name, param_plans);
  if (!return_ops)
    return std::nullopt;

  std::string name = WrapperName(function);
  std::string guard = "C2TC_BOUNDARY_DEFINED_" +
                      name.substr(std::string("__c2tc_boundary_").size());
  std::string text;
  auto append = [&](const auto &...parts) {
    ((text += parts), ...);
    text += ' ';
  };
  {
    std::set<std::string> deallocators;
    for (const auto *role : by_index)
      if (role->kind != Kind::Handle && role->ownership == Ownership::Owned &&
          !role->deallocator.empty() && role->deallocator != "free")
        deallocators.insert(role->deallocator);
    if (owned_return && ret.deallocator != "free")
      deallocators.insert(ret.deallocator);
    for (const auto &deallocator : deallocators)
      append("_Unsafe void " + deallocator + "(void *);\n");
  }
  append("\n#ifndef ", guard, "\n#define ", guard, "\n");

  std::string declaration = "__attribute__((weak)) _Safe ";
  if (function.isNoReturn() && function.getReturnType()->isVoidType())
    declaration += "_Noreturn ";
  declaration += return_ops->declaration_type + " " + name + "(";
  for (unsigned i = 0; i < count; ++i) {
    if (i)
      declaration += ',';
    declaration += param_plans[i].declaration;
  }
  if (count == 0)
    declaration += "void";
  declaration += ")";
  append(declaration, "{");
  // The translated errno slot is independent of libc. Preserve it across
  // argument conversion and snapshot the native value before guard cleanup.
  const bool sync_errno = !function.isNoReturn() &&
      function.getASTContext().getSourceManager().isInSystemHeader(
          canonical->getLocation());
  if (sync_errno) {
    append("Ptr<int> __c2tc_errno = cpp2rust_errno();");
    append("int __c2tc_previous = __c2tc_errno.read(), __c2tc_failure;");
  }

  for (unsigned i : output_slots) {
    for (const auto &line : param_plans[i].setup)
      append(line);
    const auto type = type_name(proto->getParamType(i)->getPointeeType());
    append(type, " __c2tc_ready", std::to_string(i), " = ", type, "::null();");
  }
  if (!return_ops->result_declaration.empty())
    append(return_ops->result_declaration);
  append("{");
  const bool shared_borrows =
      std::any_of(param_plans.begin(), param_plans.end(),
                  [](const auto &plan) { return !plan.prepare.empty(); });
  if (shared_borrows) {
    append("C2TCBoundaryBorrows __c2tc_borrows = C2TCBoundaryBorrows::new();");
    for (const auto &plan : param_plans)
      for (const auto &line : plan.prepare)
        append(line);
    append("__c2tc_borrows.begin();");
  }
  for (unsigned i = 0; i < count; ++i) {
    if (std::find(output_slots.begin(), output_slots.end(), i) !=
        output_slots.end())
      continue;
    for (const auto &line : param_plans[i].setup)
      append(line);
  }
  bool supported = true;
  std::set<unsigned> sources;
  if (ret.tied_to)
    sources.insert(*ret.tied_to);
  for (const auto *role : by_index)
    if (role->tied_to)
      sources.insert(*role->tied_to);
  auto emit_native_call = [&] {
    for (unsigned i : sources) {
      const auto idx = std::to_string(i);
      append("const void *__c2tc_base", idx, " = nullptr;");
      append("_Unsafe { __c2tc_base", idx, " = (const void *)", raw_exprs[i],
             "; }");
      append("size_t __c2tc_extent", idx, " = ",
             param_plans[i].optional_elem.empty()
                 ? param_plans[i].extent
                 : "(" + ArgName(i) +
                       ".is_null() ? 0 : " + param_plans[i].extent + ")",
             ";");
    }
    for (unsigned i : output_slots) {
      const auto &role = *by_index[i];
      if (role.access != Access::InOut)
        continue;
      const auto idx = std::to_string(i), tied = std::to_string(*role.tied_to);
      const auto element = proto->getParamType(i)
                               ->getPointeeType()
                               ->getPointeeType()
                               .getAsString();
      append("ptrdiff_t __c2tc_offset", idx,
             " = c2tc_boundary_input_offset(__c2tc_before", idx, ", __c2tc_arg",
             tied, ".position(), __c2tc_extent", tied, ", sizeof(", element,
             "));");
      append("_Unsafe { if (__c2tc_offset", idx, " >= 0) *__c2tc_slot", idx,
             " = (", element, " *)__c2tc_base", tied, " + __c2tc_offset", idx,
             "; }");
    }
    std::string call = canonical->getNameAsString() + "(";
    for (unsigned i = 0; i < count; ++i) {
      if (i)
        call += ',';
      call += raw_exprs[i];
    }
    call += ")";
    append("_Unsafe {");
    if (sync_errno)
      append("errno = __c2tc_previous;");
    switch (return_ops->call_kind) {
    case protocols::ReturnOps::CallKind::None:
      append(call + ";");
      break;
    case protocols::ReturnOps::CallKind::Scalar:
      append("__c2tc_result= " + call + ";");
      break;
    case protocols::ReturnOps::CallKind::Raw:
      append("__c2tc_raw_result= " + call + ";");
      break;
    }
    if (sync_errno)
      append("__c2tc_failure = errno;");
    append("}");
    // 一个槽可由多个有不同条件的参数写入；组内任意条件成立就提交一次。
    for (unsigned i : output_slots) {
      if (!by_index[i]->write_if)
        continue;
      auto condition = WriteConditionExpr(*by_index[i]);
      const auto idx = std::to_string(i);
      for (unsigned j : output_slots) {
        const auto other = WriteConditionExpr(*by_index[j]);
        if (j == i || other == WriteConditionExpr(*by_index[i]))
          continue;
        condition += " || (__c2tc_location" + idx + " == __c2tc_location" +
                     std::to_string(j) + " && " + other + ")";
      }
      append("__c2tc_commit", idx, " = __c2tc_commit", idx, " && (", condition,
             ");");
    }
    for (unsigned i : output_slots) {
      auto lines = RecoverPointer(
          handles, *by_index[i], proto->getParamType(i)->getPointeeType(),
          type_name, "__c2tc_raw" + std::to_string(i),
          "__c2tc_ready" + std::to_string(i), param_plans);
      if (!lines) {
        supported = false;
        continue;
      }
      append("if (__c2tc_commit", std::to_string(i), ") {");
      for (const auto &line : *lines)
        append(line);
      append("}");
    }
    for (const auto &line : return_ops->post)
      append(line);
  };

  std::function<void(unsigned)> emit_level = [&](unsigned pos) {
    while (pos < count && param_plans[pos].optional_elem.empty())
      ++pos;
    if (pos == count) {
      emit_native_call();
      return;
    }
    const std::string index = std::to_string(pos);
    const std::string arg = "__c2tc_arg" + index;
    const std::string &elem = param_plans[pos].optional_elem;
    append("if(" + arg + ".is_null()) {");
    raw_exprs[pos] = "(" + elem + " *)nullptr";
    emit_level(pos + 1);
    append("} else {");
    append(
        BoundaryGuardDeclaration(elem, pos, param_plans[pos].optional_const));
    raw_exprs[pos] = (param_plans[pos].optional_const ? "(const " : "(") +
                     elem + " *)__c2tc_guard" + index + ".address()";
    emit_level(pos + 1);
    append("}");
  };
  emit_level(0);

  if (!supported)
    return std::nullopt;
  append("}"); // End every input borrow before writing any output slot.
  if (sync_errno)
    append("if (__c2tc_failure != __c2tc_previous) __c2tc_errno.write(__c2tc_failure);");
  for (unsigned i : output_slots) {
    const auto idx = std::to_string(i);
    append("if (__c2tc_commit", idx, ") __c2tc_arg", idx, ".write(__c2tc_ready",
           idx, ");");
  }
  if (return_ops->call_kind == ReturnOps::CallKind::Scalar)
    append("return __c2tc_result;");
  if (return_ops->call_kind == ReturnOps::CallKind::Raw)
    append("return __c2tc_return;");
  append("}");
  append("\n#endif\n");

  return BoundaryWrapper{std::move(name), std::move(text)};
}

} // namespace cpp2rust::protocols
