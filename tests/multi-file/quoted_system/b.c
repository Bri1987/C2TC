#include "assert.h"
#define SYSTEM_HEADER(name) <name.h>
#include SYSTEM_HEADER(\
time)

int checked_value(int value) {
    clock_t ticks = value;
    assert(value > 0);
    return (int)ticks + 1;
}
