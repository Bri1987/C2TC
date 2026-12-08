#include <stddef.h>
#include <stdlib.h>
struct Zero { size_t length; int data[0]; };
struct One { size_t length; int data[1]; };
struct Arena { size_t used; unsigned char data[1]; };
struct Entry { int *value; };

static int arena_preserves_pointer(void) {
    struct Arena *arena = calloc(1, sizeof(*arena) + sizeof(struct Entry));
    if (!arena) return 1;

    int number = 42;
    struct Entry *entry = (struct Entry *)(void *)arena->data;
    entry->value = &number;
    /* The first entry occupies the header's trailing array and padding. */
    arena->used += sizeof(*entry);
    int failed = entry->value != &number || *entry->value != 42;
    free(arena);
    return failed;
}

int main(void) {
    struct Zero *zero = calloc(1, sizeof(struct Zero) + 4 * sizeof(int));
    struct One *one = calloc(1, sizeof(struct One) + 4 * sizeof(int));
    zero->length = one->length = 4;
    zero->data[3] = 13;
    one->data[3] = 23;
    if (zero->data[3] != 13 || one->data[3] != 23) return 1;
    int *last = &one->data[3];
    *last += zero->data[3];
    if (one->data[3] != 36) return 2;
    struct Zero header = *zero;
    if (header.length != 4) return 3;
    free(one);
    free(zero);
    return arena_preserves_pointer();
}
