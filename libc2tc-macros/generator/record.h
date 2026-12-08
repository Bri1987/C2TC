#pragma once
#include <cstdint>
#include <string>
#include <vector>

namespace cpp2rust::macros {
// converter 提供源布局和已有表达式，生成模块不依赖 Clang AST 或类型映射。
struct Field {
  std::string type, name;
  uint64_t offset, width;
  std::string initial, copy, kind, repr;
};
std::string EmitFields(const std::string &record,
                       const std::vector<Field> &fields);
} // namespace cpp2rust::macros
