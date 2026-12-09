#pragma once

// L2：读取用户契约、补默认/builtin 角色，最后产出 FunctionRoles。
// 本文件吸收原 contract/semantics/builtin_roles，不生成代码。

#include <clang/AST/Decl.h>
#include <llvm/ADT/StringRef.h>
#include <llvm/Support/Error.h>

#include <optional>
#include <string>
#include <unordered_map>
#include <vector>

#include "protocols/role.h"
#include "protocols/types.h"

namespace cpp2rust::protocols {

struct Binding {
  std::string symbol;              // C 函数名，如 custom_fill
  std::vector<ParamRole> params;   // 显式声明的参数角色，按 index 定位
  std::optional<Role> return_role; // 可省略；省略后由类型默认补齐
};

// 负责“保存和查询 JSON 里的配置”
class ContractTable {
public:
  // 读取 protocols.json；JSON/字段错误通过 Expected 返回。
  static llvm::Expected<ContractTable> LoadFile(llvm::StringRef path);
  static llvm::Expected<ContractTable> LoadConfigured();

  // 按函数名查找显式 contract；找不到返回 nullptr。
  const Binding *Find(llvm::StringRef symbol) const;

  // symbol 是否出现在某个 role 的 deallocator 字段中。
  // engine 据此生成额外的原生释放函数声明。
  bool HasDeallocator(llvm::StringRef symbol) const;

  // 同一个 JSON 中的 handle_types；PlanBoundary 用它构造 HandleRegistry。
  const std::vector<HandleTypeEntry> &handle_types() const {
    return handle_types_;
  }

private:
  std::unordered_map<std::string, std::size_t>
      index_;                                 // symbol -> entries_ 下标
  std::vector<Binding> entries_;              // 稳定存储，Find 返回指针
  std::vector<HandleTypeEntry> handle_types_; // handle source_type 注册项
};

struct BoundaryPlan {
  FunctionRoles roles; // 每个参数和返回值的最终角色
};

// 返回空且 error 为空：未分配，走 Tier 4。
// 返回空且 error 非空：用户契约错误，fail-closed。
std::optional<BoundaryPlan> PlanBoundary(const clang::FunctionDecl &decl,
                                         const ContractTable &table,
                                         std::string &error);

bool HasBoundaryShape(const clang::FunctionProtoType &proto);

struct NativeFormat {
  unsigned format_index;
  llvm::StringRef wrapper;
  bool managed_cursor = false;
  bool null_format_exits = false;
};

std::optional<NativeFormat> FindNativeFormat(const clang::FunctionDecl &decl);

// RULES_SRC_DIR/contracts/protocols.json；未定义宏时返回空。
llvm::StringRef DefaultContractPath();

} // namespace cpp2rust::protocols
