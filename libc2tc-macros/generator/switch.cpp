#include "state_machine.h"

namespace cpp2rust::macros {
// 只在进入 switch 时派发，后续分支保留贯穿执行。
std::string EmitSwitch(const StateMachine &m,
                       const std::vector<DispatchCase> &cases) {
  const auto &entry = m.names.entry;
  std::string out =
      "int " + entry + " = " + std::to_string(m.arms.size()) + ";\n";
  bool first = true;
  for (const auto &branch : cases) {
    if (branch.target >= m.arms.size())
      return "_Static_assert(0, \"switch target must reference an arm\");";
    if (first)
      out += branch.condition.empty() ? "{" : "if (" + branch.condition + ") {";
    else
      out += branch.condition.empty() ? "else {"
                                      : "else if (" + branch.condition + ") {";
    out += entry + " = " + std::to_string(branch.target) + "; }\n";
    first = false;
    if (branch.condition.empty())
      break;
  }
  return out + EmitGotoBlock(m, entry);
}
} // namespace cpp2rust::macros
