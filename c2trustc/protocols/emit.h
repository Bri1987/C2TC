#pragma once

// kind adapter：把 kind 的表示、borrow 投影、owned adopt 和写回代码
// 收在一起。engine 只组合 access/ownership，不直接写 kind 特例。

#include <clang/AST/Type.h>
#include <llvm/ADT/ArrayRef.h>

#include <functional>
#include <optional>
#include <string>
#include <vector>

#include "protocols/handle.h"
#include "protocols/role.h"
#include "protocols/types.h"

namespace cpp2rust::protocols {

// 由 engine 提供的 C 类型名函数，例如 int* -> "Ptr<int>"。
using TypeNameFn = std::function<std::string(clang::QualType)>;

struct BoundaryWrapper {
  std::string name;
  std::string text;
};

std::string WrapperName(const clang::FunctionDecl &decl);
std::optional<BoundaryWrapper> EmitWrapper(const clang::FunctionDecl &decl,
                                           const FunctionRoles &roles,
                                           const HandleRegistry &handles,
                                           const TypeNameFn &type_name);

// 一个参数进入 C 调用所需的代码片段。
struct ParamOps {
  // wrapper 参数声明，例如 "Ptr<int> __c2tc_arg0"。
  std::string declaration;
  // 实际传给 C 的 raw 表达式，例如 "(int *)__c2tc_guard0.deref()"。
  std::string raw;
  // 该原生视图的字节范围；用于恢复 tied_to 结果，不能用原对象的更大范围代替。
  std::string extent;
  // 调用前要插入的语句，例如 null 检查、StrongPtr、BorrowMut。
  std::vector<std::string> setup;
  // Root access modes collected before any native argument is borrowed.
  std::vector<std::string> prepare;
  // 非空表示这是可选指针参数；engine 会生成 null/非 null 两个分支。
  std::string optional_elem;
  // 可选输入 const 指针使用 BorrowRef；否则使用 BorrowMut。
  bool optional_const = false;
};

// 返回值所需的代码片段。
struct ReturnOps {
  // wrapper 的返回类型，例如 "Ptr<char>"、"int"、"void"。
  std::string declaration_type;
  // 调用前声明的结果变量，例如 "int __c2tc_result;"。
  std::string result_declaration;
  // 调用结果如何接收：
  // None = 只调用；Scalar = 赋给 __c2tc_result；Raw = 赋给 __c2tc_raw_result。
  enum class CallKind {
    None,
    Scalar,
    Raw,
  } call_kind = CallKind::None;
  // 原生视图仍存活时恢复到 __c2tc_return；返回和输出提交由 wrapper 统一完成。
  std::vector<std::string> post;
};

// 输入参数角色和 C 类型，输出参数声明、setup 和 raw 表达式。
// nullopt 表示该 kind/access/ownership 组合当前不支持。
std::optional<ParamOps> BuildParamOps(const HandleRegistry &handles,
                                      const Role &role, clang::QualType type,
                                      unsigned index, const TypeNameFn &name);

// 输入返回值角色，输出 wrapper 返回类型、结果变量和调用后处理。
// nullopt 表示该返回组合当前不支持。
std::optional<ReturnOps> BuildReturnOps(const HandleRegistry &handles,
                                        const Role &role,
                                        clang::QualType return_type,
                                        const TypeNameFn &name,
                                        const std::vector<ParamOps> &params);

} // namespace cpp2rust::protocols
