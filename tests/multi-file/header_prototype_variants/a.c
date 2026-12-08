#define WITH_DEPRECATION
#include "api.h"

int first(int value) { return value + 1; }

int main(void) { return from_first_profile() != 42; }
