#include <c2tc_external_types.h>

static int twice(int value) { return value * 2; }

int main(void) {
    int value = 7;
    ExternalPointer pointer = &value;
    ExternalAlias alias = pointer;
    *alias += 2;
    ExternalConstPointer view = alias;
    ExternalOperation operation = twice;
    return *view != 9 || operation(4) != 8;
}
