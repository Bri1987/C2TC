#pragma once

// L1：类型表示与 handle 类型表。不决定访问方式或所有权。

#include <clang/AST/Type.h>
#include <llvm/ADT/StringRef.h>

#include <string>
#include <unordered_map>
#include <vector>

namespace cpp2rust::protocols {

struct HandleTypeEntry {
  std::string source_type;    // C 里的原始类型, 如FILE *
  std::string representation; // 边界层包装类型, 如CFile
  std::string raw_field; // 从包装类型取原始指针的字段/方法, 如raw或raw_dir()
  std::string adopt =
      "aggregate"; // 用 raw 构造包装值; 自定义构造写"CDir::adopt"
};

// 去掉空白，方便 FILE* 与 "FILE *" 匹配。
std::string NormalizeTypeName(clang::QualType type);

// FILE*/DIR* 等固定句柄类型；用户 handle_types 可覆盖同类型条目。
const std::vector<HandleTypeEntry> &BuiltinHandleTypes();

class HandleRegistry {
public:
  explicit HandleRegistry(const std::vector<HandleTypeEntry> &entries);

  const HandleTypeEntry *Find(clang::QualType type) const;

private:
  std::unordered_map<std::string, std::size_t> index_;
  std::vector<HandleTypeEntry> entries_;
};

} // namespace cpp2rust::protocols
