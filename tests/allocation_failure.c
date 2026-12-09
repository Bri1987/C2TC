#ifndef _GNU_SOURCE
#define _GNU_SOURCE
#endif
#include <stdint.h>
#include <stdlib.h>
#include <errno.h>
#include <string.h>

struct Item { int value; int *pointer; };

int main(void) {
    int *live = malloc(sizeof *live);
    if (!live) return 1;
    *live = 19;
    size_t widths[] = {2, 3, 16, SIZE_MAX};
    for (size_t i = 0; i < sizeof widths / sizeof widths[0]; ++i) {
        size_t count = SIZE_MAX / widths[i] + 1;
        errno = 0;
        void *failed = calloc(count, widths[i]);
        if (failed) { free(failed); free(live); return 2; }
        if (errno != ENOMEM) return 8;
        if (*live != 19) return 3;
    }
    size_t count = 2, width = 3;
    unsigned char *bytes = calloc(count++, width++);
    if (!bytes || count != 3 || width != 4) return 4;
    for (size_t i = 0; i < 6; ++i) if (bytes[i] != 0) return 5;
    free(bytes);
    struct Item *items = calloc(2, sizeof *items);
    if (!items || items[0].value != 0 || items[0].pointer != NULL ||
        items[1].value != 0 || items[1].pointer != NULL) return 6;
    items[1].pointer = live;
    if (*items[1].pointer != 19) return 7;
    items[1].value = 23;
    unsigned char saved[sizeof items[1].pointer];
    memcpy(saved, &items[1].pointer, sizeof saved);
    // Failure must leave both the original allocation and pointer bytes usable.
    volatile size_t impossible = SIZE_MAX;
    errno = 0;
    void *failed = malloc(impossible);
    if (failed) { free(failed); return 9; }
    if (errno != ENOMEM) return 10;
    errno = 0;
    failed = calloc(impossible, 1);
    if (failed) { free(failed); return 11; }
    if (errno != ENOMEM) return 12;
    errno = 0;
    struct Item *next = realloc(items, impossible);
    if (next) { free(next); return 13; }
    if (errno != ENOMEM || items[1].value != 23 ||
        items[1].pointer != live || *items[1].pointer != 19) return 14;
    items[1].pointer = NULL;
    memcpy(&items[1].pointer, saved, sizeof saved);
    *items[1].pointer = 29;
    if (*live != 29) return 15;
    next = realloc(items, 3 * sizeof *items);
    if (!next) { free(items); free(live); return 16; }
    if (next[1].value != 23 || next[1].pointer != live ||
        *next[1].pointer != 29) return 17;
#ifdef __GLIBC__
    errno = 0;
    struct Item *overflow = reallocarray(next, impossible, 2);
    if (overflow) { free(overflow); return 18; }
    if (errno != ENOMEM || next[1].pointer != live || *next[1].pointer != 29)
        return 19;
#endif
    free(next);
    // Either null or a distinct freeable allocation is valid for zero length.
    free(calloc(0, SIZE_MAX));
    free(calloc(SIZE_MAX, 0));
    free(live);
    return 0;
}
