#include "record.h"

#include <algorithm>
#include <functional>

namespace cpp2rust::macros {
// 字段表按声明顺序构造，查找时倒序扫描。
// min_offset 使用已知源常量，保持超过四字段时的分组剪枝以及任意偏移顺序。
std::string EmitFields(const std::string &record,
                       const std::vector<Field> &fields) {
  const auto prefix = "__c2tc_" + record + "_fields";
  auto field_macro = [&](size_t index) {
    return "__c2tc_" + record + '_' + fields[index].name + "_field(F)";
  };
  std::string result = "\n";
  for (size_t i = 0; i < fields.size(); ++i) {
    const auto &f = fields[i];
    result += "#define " + field_macro(i) + " F((" + f.type + "), " + f.name +
              ", " + std::to_string(f.offset) + ", " + std::to_string(f.width) +
              ", (" + f.initial + "), (" + f.copy + "), " + f.kind + ", (" +
              f.repr + "))\n";
  }
  result += "#define " + prefix + "(F)";
  for (size_t i = 0; i < fields.size(); ++i)
    result += " " + field_macro(i);
  if (fields.size() < 2)
    return result + '\n';
  result += "\n#define " + prefix + "_search(F)";
  std::function<void(size_t, size_t)> search = [&](size_t first, size_t last) {
    if (last - first <= 4) {
      for (size_t i = last; i > first; --i)
        result += " " + field_macro(i - 1);
      return;
    }
    const auto middle = first + (last - first) / 2;
    auto minimum = fields[middle].offset;
    for (size_t i = middle + 1; i < last; ++i)
      minimum = std::min(minimum, fields[i].offset);
    result += " if (offset >= " + std::to_string(minimum) + ") {";
    search(middle, last);
    result += " }";
    search(first, middle);
  };
  search(0, fields.size());
  return result + '\n';
}
} // namespace cpp2rust::macros
