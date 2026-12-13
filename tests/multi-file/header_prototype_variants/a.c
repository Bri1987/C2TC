typedef int (*Transform)(int);
#define WITH_DEPRECATION
#include "api.h"

int first(int value) { return increment(value); }

int main(void) { return from_first_profile() != 42; }
