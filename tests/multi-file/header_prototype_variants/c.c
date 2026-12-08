#define WITH_DEFAULT_VISIBILITY
#define WITH_EXTRA
#include "api.h"

int from_first_profile(void) {
    Box box = { .value = starting_value };
    return second(&box);
}
