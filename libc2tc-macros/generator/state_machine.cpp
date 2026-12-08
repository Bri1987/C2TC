#include "state_machine.h"

namespace cpp2rust::macros {
StateMachineNames StateMachineNames::Fresh(unsigned id) {
  const auto suffix = std::to_string(id);
  return {"__c2tc_state_" + suffix, "__c2tc_control_" + suffix,
          "__c2tc_entry_" + suffix};
}
// 使用原生块退出触发析构；各 arm 的临时值不跨越状态跳转，后继顺序流出。
std::string EmitGotoBlock(const StateMachine &m, const std::string &initial) {
  const auto &s = m.names.state;
  const auto &c = m.names.control;
  std::string out = c.empty() ? "" : "int " + c + " = 0;\n";
  std::string control_check = c.empty() ? "" : " || " + c;
  // 单一标签的回边是自然循环；前导块执行一次，复杂跳转仍由通用机器处理。
  bool natural_loop = initial == "0" && !m.jump.empty() &&
                      (m.arms.size() == 1 ||
                       (m.arms.size() == 2 && m.arms.front().labels.empty())) &&
                      m.arms.back().labels.size() == 1;
  if (natural_loop) {
    auto label = std::to_string(m.arms.back().labels.front());
    if (m.arms.size() == 2) {
      out += "do {\ndo { " + m.arms.front().body + "\n} while (0);\n";
      out += "if (" + m.jump + " == " + label + ") " + m.jump + " = 0;\n";
      out += "if (" + m.jump + " != 0" + control_check + ") break;\n";
    }
    out += "for (;;) { do { " + m.arms.back().body + "\n} while (0);\n";
    out += "if (" + m.jump + " != " + label + control_check + ") break;\n";
    out += m.jump + " = 0;\n}\n";
    if (m.arms.size() == 2)
      out += "} while (0);\n";
  } else {
    out += "int " + s + " = " + initial + ";\nfor (;;) {\ndo {\n";
    for (size_t i = 0; i < m.arms.size(); ++i)
      out += "if (" + s + " == " + std::to_string(i) + ") { " + m.arms[i].body +
             '\n' + s + " = " + std::to_string(i + 1) + "; }\n";
    out += "} while (0);\n";
    if (!m.jump.empty()) {
      out += "switch (" + m.jump + ") {\n";
      for (size_t i = 0; i < m.arms.size(); ++i)
        for (auto label : m.arms[i].labels)
          out += "case " + std::to_string(label) + ": { " + s + " = " +
                 std::to_string(i) + "; " + m.jump + " = 0; break; }\n";
      out += "default: { break; } }\n";
    }
    out += "if (" + s + " >= " + std::to_string(m.arms.size()) + control_check;
    if (!m.jump.empty())
      out += " || " + m.jump + " != 0";
    out += ") { break; } }\n";
  }
  if (!m.break_statement.empty())
    out += "if (" + c + " == 1) { " + m.break_statement + "; }\n";
  if (!m.continue_statement.empty())
    out += "if (" + c + " == 2) { " + m.continue_statement + "; }\n";
  return out;
}
} // namespace cpp2rust::macros
