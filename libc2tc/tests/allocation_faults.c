#include <errno.h>
#include <stddef.h>
#include <stdlib.h>

// Compile this helper without the allocator renaming used for the target.
static _Thread_local int active;
static _Thread_local size_t allowed, attempts;

void c2tc_test_fail_after(size_t count) {
    active = 1;
    allowed = count;
    attempts = 0;
}

size_t c2tc_test_end_failures(void) {
    active = 0;
    return attempts;
}

static int fail(void) {
    if (!active) return 0;
    if (attempts++ < allowed) return 0;
    errno = ENOMEM;
    return 1;
}

void *c2tc_test_malloc(size_t size) {
    return fail() ? NULL : malloc(size);
}
void *c2tc_test_calloc(size_t count, size_t size) {
    return fail() ? NULL : calloc(count, size);
}
void *c2tc_test_realloc(void *pointer, size_t size) {
    return fail() ? NULL : realloc(pointer, size);
}
