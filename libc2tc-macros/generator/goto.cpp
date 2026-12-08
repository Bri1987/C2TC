#include "state_machine.h"

namespace cpp2rust::macros {
// 指向外层标签的跳转交由外层状态机处理。
std::string EmitGoto(const std::string &jump_context, unsigned target) {
  if (jump_context.empty() || target == 0)
    return "_Static_assert(0, \"goto requires a goto_block context and a "
           "label\");";
  return jump_context + " = " + std::to_string(target) + "; break";
}
} // namespace cpp2rust::macros
