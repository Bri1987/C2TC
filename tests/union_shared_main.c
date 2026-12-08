#include "union_shared.h"
int main(void) {
    union Number value = make_number(7);
    int *alias = &value.integer;
    bump_number(&value);
    return *alias != 9;
}
