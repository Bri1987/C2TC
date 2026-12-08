#include "union_shared.h"
union Number make_number(int value) { union Number result = {.integer = value}; return result; }
void bump_number(union Number *value) { value->integer += 2; }
