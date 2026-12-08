#define _GNU_SOURCE
#include "cstring_shim.h"
#include <string.h>

const char c2tc_test_static_error[] = "\xffraw-message";
const char c2tc_test_buffer_error[] = "b\xfeuffer-message";
char *__real_strerror_r(int, char *, size_t);
int __real_tolower(int);
static int casefold_active;
static unsigned int casefold_seen;

void c2tc_test_casefold_begin(void) { casefold_active = 1; casefold_seen = 0; }
unsigned int c2tc_test_casefold_end(void) { casefold_active = 0; return casefold_seen; }

int __wrap_tolower(int value) {
    if (casefold_active) {
        casefold_seen |= 1;
        if (value == 255) casefold_seen |= 2;
        if (value < 0 || value > 255) casefold_seen |= 4;
        if (value == 0xc4) return 0xe4;
    }
    return __real_tolower(value);
}

char *__wrap_strerror_r(int error, char *buffer, size_t count) {
    if (error == C2TC_TEST_ERROR_STATIC) return (char *)c2tc_test_static_error;
    if (error != C2TC_TEST_ERROR_BUFFER) return __real_strerror_r(error, buffer, count);
    if (count) {
        size_t length = strlen(c2tc_test_buffer_error);
        if (length >= count) length = count - 1;
        memcpy(buffer, c2tc_test_buffer_error, length);
        buffer[length] = 0;
    }
    return buffer;
}
