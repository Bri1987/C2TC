#ifdef C2TC_TEST_INNER
#include <string.h>

static size_t checked_length(const char *text) { return strlen(text); }

#else
#define C2TC_TEST_INNER
#include "self_include.c"
#undef C2TC_TEST_INNER

int main(void) { return checked_length("text") != 4; }
#endif
