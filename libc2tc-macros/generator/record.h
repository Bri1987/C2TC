#pragma once
#include <cstdint>
#include <string>
#include <vector>

namespace cpp2rust::macros {
// converter 提供源布局和已有表达式，生成模块不依赖 Clang AST 或类型映射。
struct Field {
  std::string name;
  uint64_t offset, width;
  std::string kind;
  // 只有无法从成员声明恢复的字段才需要显式描述。
  std::string type = {}, initial = {}, copy = {}, repr = {};
};
bool NeedsFieldSearch(const std::vector<Field> &fields);
std::string EmitFields(const std::string &record,
                       const std::vector<Field> &fields, bool separate_search);
} // namespace cpp2rust::macros
