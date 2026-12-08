#pragma once
#include <cstddef>
#include <string>
#include <vector>

namespace cpp2rust::macros {
// 状态机名称的计数按源函数隔离。
struct StateMachineNames {
  std::string state, control, entry;
  static StateMachineNames Fresh(unsigned id);
};
struct Arm {
  std::vector<unsigned> labels;
  std::string body;
};
struct StateMachine {
  StateMachineNames names;
  std::vector<Arm> arms;
  // 嵌套机器共享函数级跳转信号，局部标签映射各自消费；空串表示没有 goto。
  std::string jump;
  std::string break_statement, continue_statement;
};
struct DispatchCase {
  // 原匹配/guard 降为条件；空条件是捕获剩余情况的分支，匹配遵循输入顺序。
  std::string condition;
  size_t target;
};
std::string EmitGotoBlock(const StateMachine &machine,
                          const std::string &initial = "0");
std::string EmitSwitch(const StateMachine &machine,
                       const std::vector<DispatchCase> &cases);
std::string EmitGoto(const std::string &jump_context, unsigned target);
} // namespace cpp2rust::macros
