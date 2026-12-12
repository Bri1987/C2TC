#include "record.h"

#include <algorithm>
#include <functional>

namespace cpp2rust::macros {
// 叶子只匹配自己的起点。嵌套记录还会向后递归探测，必须让后续字段优先。
bool NeedsFieldSearch(const std::vector<Field> &fields) {
  auto needs_priority = [](const Field &a, const Field &b) {
    return a.kind == "Record" || a.offset >= b.offset ||
           a.width > b.offset - a.offset;
  };
  return std::adjacent_find(fields.begin(), fields.end(), needs_priority) !=
         fields.end();
}

static std::string FieldRow(const Field &f) {
  auto layout = f.name + ", " + std::to_string(f.offset) + ", " +
                std::to_string(f.width);
  if (f.type.empty())
    return "F(" + f.kind + ", " + layout + ")";
  return "F((" + f.type + "), " + layout + ", (" + f.initial + "), (" +
         f.copy + "), " + f.kind + ", (" + f.repr + "))";
}

std::string EmitFields(const std::string &record,
                       const std::vector<Field> &fields, bool separate_search) {
  const auto prefix = "__c2tc_" + record + "_fields";
  auto field_macro = [&](size_t index) {
    return "__c2tc_" + record + '_' + fields[index].name + "_field(F)";
  };
  std::string result = "\n";
  if (separate_search)
    for (size_t i = 0; i < fields.size(); ++i)
      result += "#define " + field_macro(i) + " " + FieldRow(fields[i]) + "\n";
  result += "#define " + prefix + "(F)";
  for (size_t i = 0; i < fields.size(); ++i)
    result += " \\\n    " + (separate_search ? field_macro(i) : FieldRow(fields[i]));
  if (!separate_search)
    return result + '\n';

  // 保留任意偏移顺序下的倒序回退和分组剪枝。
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
