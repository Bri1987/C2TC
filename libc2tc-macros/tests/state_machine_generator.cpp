#include "generator/state_machine.h"
#include <iostream>

using namespace cpp2rust::macros;
int main(int argc, char **) {
  std::cout << "#include \"libc2tc.th\"\n";
  StateMachine invalid{StateMachineNames::Fresh(90), {{{}, ""}}, "", "", "continue"};
  if (argc == 2) {
    std::cout << "_Safe int main(void) { " << EmitGoto("", 1) << " return 0; }\n";
    return 0;
  }
  if (argc == 3) {
    std::cout << "_Safe int main(void) {" << EmitSwitch(invalid, {{"", 0}}) << "return 0; }\n";
    return 0;
  }
  auto machine = [](unsigned id) { StateMachine m; m.names = StateMachineNames::Fresh(id); return m; };
  auto linear = machine(0);
  linear.arms = {{{}, "v += 1;"}, {{}, "v += 10;"}, {{}, "v += 100;"}};
  std::cout << "_Safe int linear(void) { int v=0;" << EmitGotoBlock(linear) << "return v; }\n";

  auto retry = machine(1);
  retry.jump = "jump";
  retry.arms = {{{7}, "int local = i; sum += local; ++i; if (i < 4) {" + EmitGoto("jump", 7) + ";}"}};
  std::cout << "_Safe int retry(void) {int sum=0, i=0, jump=0;" << EmitGotoBlock(retry) << "return sum; }\n";

  auto inner = machine(2);
  inner.jump = "jump";
  inner.arms = {{{2}, "v=1; if (mode > 0) {" + EmitGoto("jump", 99) + ";} v=2;"}};
  auto outer = machine(3);
  outer.jump = "jump";
  outer.arms = {{{1}, EmitGotoBlock(inner) + "if (jump != 0) {break;} v+=10;"}, {{99}, "return v;"}};
  std::cout << "_Safe int nested(int mode) {int v=0, jump=0;" << EmitGotoBlock(outer) << "return -1; }\n";

  auto guarded = machine(4);
  guarded.arms = {{{}, "v+=1;"}, {{}, "v+=10; " + guarded.names.control + "=1; break;"}, {{}, "v=-1;"}};
  std::cout << "_Safe int guarded(void) {int v=0, selector=1, guards=0;"
            << EmitSwitch(guarded, {{"(++guards, selector <= 1)", 0}, {"(++guards, selector == 2)", 1}, {"", 2}})
            << "return v==11 && guards==1 ? 0 : 1; }\n";

  auto range = machine(5);
  for (unsigned i=1; i<=3; ++i)
    range.arms.push_back({{}, "v=" + std::to_string(i) + ";" + range.names.control + "=1; break;"});
  std::cout << "_Safe int ranges(int selector) {int v=0;"
            << EmitSwitch(range, {{"selector>=1 && selector<=3", 0}, {"selector==5 || selector==8", 1}, {"", 2}})
            << "return v; }\n";

  auto continuing = machine(6);
  continuing.continue_statement = "continue";
  continuing.arms = {{{}, continuing.names.control + "=2; break;"}, {{}, "++v;"}};
  std::cout << "_Safe int continuing(void) {int v=0; for(int i=0;i<5;++i) {"
            << EmitSwitch(continuing, {{"i==0 || i==2", 0}, {"", 1}})
            << "} return v; }\n";

  auto breaking = machine(7);
  breaking.break_statement = "break";
  breaking.arms = {{{}, breaking.names.control + "=1; break;"}};
  std::cout << "_Safe int breaking(void) {int v=0; while(1) {" << EmitGotoBlock(breaking)
            << "++v;} return v; }\n";

  auto returning = machine(8);
  returning.arms = {{{}, "return 7;"}, {{}, "return 9;"}};
  std::cout << "_Safe int returning(int selector) {" << EmitSwitch(returning, {{"selector==0",0},{"",1}})
            << "return -1; }\n";

  std::cout << "static int drops=0; _Owned struct Dropper { _Public: ~Dropper(Dropper this) { _Unsafe ++drops; } };\n";
  auto owned = machine(9);
  owned.jump = "jump";
  owned.arms = {{{7}, "Dropper local={}; ++i; if(i<4) {" + EmitGoto("jump",7) + ";}"}};
  std::cout << "_Safe int owned(void) {int i=0, jump=0;" << EmitGotoBlock(owned)
            << "return drops==4 ? 0 : 1; }\n";
  std::cout << R"(
_Safe int main(void) {
  return linear()!=111 || retry()!=6 || nested(1)!=1 || nested(-1)!=12 || guarded()!=0 ||
    ranges(2)!=1 || ranges(5)!=2 || ranges(10)!=3 || continuing()!=3 || breaking()!=0 ||
    returning(0)!=7 || returning(1)!=9 || owned()!=0;
}
)";
}
