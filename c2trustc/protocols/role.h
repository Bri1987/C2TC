#pragma once

// 最小角色模型：Role 只描述单个参数或返回值，不描述协议。
// endptr/owned_out 等形状是 Role 组合，不是 Role 类型。
// 边界类型：生成的 __c2tc_boundary_* 包装函数签名中使用的安全类型；
// 不是 C 源类型，也不是函数体内部的临时缓冲类型。

#include <clang/AST/Type.h>
#include <llvm/ADT/StringRef.h>

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace cpp2rust::protocols {

enum class Kind {
  Scalar,   // 标量/void，按值传递
  CString,  // C 字符串，边界表示为 Ptr<char>
  Buffer,   // 指针 + 独立长度参数，如 custom_sum(const int *values, size_t
            // count)； 参数 0 是 buffer，length_index=1，边界类型为 Ptr<int> +
            // size_t。 void* 的窄版本支持字节 buffer 的 in/out/inout。
  Array,    // 长度在类型或属性里的数组，如 set_pair(int values[2])；
            // fixed_length=2，边界类型为 SliceMut<int>
  Pointer,  // 单元素指针，边界表示为 Ptr<T>
  Handle,   // 不透明句柄，如 FILE*/DIR*
  Callback, // 函数指针（当前未实现）
  Opaque,   // 不透明记录（当前未实现）
  VaList,   // va_list（当前未实现）
};

enum class Access {
  In,     // 调用者传入，被调只读
  Out,    // 被调写入调用者提供的存储
  InOut,  // 被调既读又写
  Return, // 作为返回值
};

enum class Ownership {
  None,       // 标量等无所有权概念
  Borrowed,   // 仅在调用/借用范围内有效
  Interior,   // 指向输入内部的偏移，使用 tied_to 指定来源参数
  Owned,      // 调用者拥有，需要 deallocator 释放
  Copy,       // 复制数据，不接管原指针
  TransferIn, // 所有权交给被调，调用后原值不应再使用
  Retained,   // 被调保存到调用之后（当前未实现）
};

struct WriteCondition {
  std::string op; // 整数返回值与 value 的六种比较之一；解析时校验。
  int64_t value;
};

struct Role {
  Kind kind = Kind::Scalar;              // 参数/返回值的边界种类
  Access access = Access::In;            // 数据流动方向
  Ownership ownership = Ownership::None; // 生命周期/所有权语义
  std::optional<unsigned> length_index;  // buffer 的长度参数下标
  std::optional<unsigned>
      fixed_length; // 数组固定长度；运行时长度用 Buffer.length_index
  std::optional<unsigned> tied_to; // interior 结果依附的参数下标
  std::optional<unsigned>
      context_for;         // callback context 关联的参数下标（未实现）
  std::string deallocator; // owned 的释放函数名
  bool optional = false;   // pointer 输入/出参或返回可为 null
  std::optional<WriteCondition>
      write_if; // 条件不成立时不接管结果、不改原输出槽
};

struct ParamRole {
  unsigned index = 0; // C 参数下标，从 0 开始
  Role role;          // 该参数的边界角色
};

struct FunctionRoles {
  std::vector<ParamRole> params; // 每个参数一项，index 必须唯一
  Role return_role;              // 返回值角色，默认 scalar(return)
};

bool IsBaseKind(Kind kind);
bool IsSpecialKind(Kind kind);
bool IsCChar(clang::QualType type);
bool IsScalar(clang::QualType type);
bool IsTStarStarRole(const Role &role);
std::string_view ToString(Kind kind);
std::string_view ToString(Access access);
std::string_view ToString(Ownership ownership);
std::optional<Kind> ParseKind(llvm::StringRef text);
std::optional<Access> ParseAccess(llvm::StringRef text);
std::optional<Ownership> ParseOwnership(llvm::StringRef text);

// 检查参数/返回值类型、access/ownership 组合和当前能力是否一致。
bool ValidateRoles(const clang::FunctionProtoType &proto,
                   const FunctionRoles &roles, std::string &error);

} // namespace cpp2rust::protocols
