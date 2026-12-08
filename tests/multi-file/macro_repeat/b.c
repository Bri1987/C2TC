#include "value.h"

#define ELEMENT (REPEAT_VALUE / 2 - 1)
static const int third[] = {
#include "values.h"
};

int check(void) {
    return third[1];
}
