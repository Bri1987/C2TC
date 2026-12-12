#include <stdint.h>
#include <stddef.h>
#include <stdlib.h>
#include <string.h>

struct Item { int number; int *pointer; int values[3]; };
static uintptr_t saved;
static int calls;
static void *once(void *pointer) { ++calls; return pointer; }
static uintptr_t identity(uintptr_t value) { return value; }
static uintptr_t expired(void) { int local = 7; return (uintptr_t)&local; }

static void *align_word(void *p) {
    uintptr_t bits;
    memcpy(&bits, &p, sizeof bits);
    bits = (bits + sizeof(uintptr_t) - 1) & ~(uintptr_t)(sizeof(uintptr_t) - 1);
    memcpy(&p, &bits, sizeof p);
    return p;
}

int main(int argc, char **argv) {
    uintptr_t words[3] = {0};
    uintptr_t *aligned = align_word((unsigned char *)words + 1);
    if (aligned != words + 1 || align_word(NULL)) return 30;
    *aligned = 42;
    if (words[1] != 42) return 31;

    int x = 17, y = 23;
    uintptr_t a = (uintptr_t)once(&x), b = (uintptr_t)&y;
    if (calls != 1 || a == 0 || a == b || a != (uintptr_t)&x) return 1;
    saved = identity(a);
    int *restored = (int *)saved;
    *restored = 19;
    if (x != 19 || restored != &x) return 2;
    uintptr_t zero = 0;
    if ((int *)zero != NULL || (uintptr_t)(void *)0 != 0) return 3;

    int values[4] = {1, 2, 3, 4};
    uintptr_t base = (uintptr_t)values;
    if ((uintptr_t)(values + 3) - base != 3 * sizeof(int)) return 4;
    if (*(int *)(base + 2 * sizeof(int)) != 3) return 5;
    int *end = (int *)(base + sizeof(values));
    if (end != values + 4 || end[-1] != 4) return 6;
    uintptr_t tagged = base | 1;
    if ((int *)(tagged & ~(uintptr_t)1) != values) return 7;
    int backward[2] = {43, 47};
    uintptr_t tail = (uintptr_t)(backward + 2);
    if (*(int *)(tail - sizeof(int)) != 47 || *(int *)(tail - sizeof backward) != 43) return 14;
    struct Item last = {53, NULL, {0}};
    uintptr_t field_end = (uintptr_t)(&last.number + 1);
    unsigned char last_bytes[sizeof(int)];
    memcpy(last_bytes, &last.number, sizeof(int));
    if (*(unsigned char *)(field_end - 1) != last_bytes[sizeof(int) - 1]) return 15;

    struct Item item = {5, &x, {6, 7, 8}};
    uintptr_t field = (uintptr_t)&item.values[1];
    uintptr_t object = (uintptr_t)&item;
    if (field - object != offsetof(struct Item, values) + sizeof(int)) return 8;
    struct Item *same = (struct Item *)object;
    if (same->pointer != &x || *(int *)field != 7) return 9;
    unsigned char original[sizeof x];
    memcpy(original, &x, sizeof x);
    if (*(unsigned char *)(a + 1) != original[1]) return 10;

    int *matrix[2][3] = {{&x, &y, 0}, {0, &x, &y}};
    uintptr_t rows = (uintptr_t)matrix;
    int *(*row)[3] = (int *(*)[3])(rows + sizeof matrix[0]);
    int **slot = (int **)(uintptr_t)&matrix[1][1];
    void **erased_slot = (void **)(uintptr_t)slot;
    *erased_slot = &y;
    if ((*row)[1] != &y || *slot != &y || **slot != 23) return 11;

    struct Item *heap = malloc(2 * sizeof *heap);
    heap[0] = item; heap[1] = item;
    uintptr_t heap_address = (uintptr_t)heap;
    struct Item *second = (struct Item *)(heap_address + sizeof *heap);
    second->number = 31;
    if (heap[1].number != 31 || second->pointer != &x) return 12;
    unsigned char stored[sizeof saved];
    memcpy(stored, &saved, sizeof saved);
    saved = 0;
    memcpy(&saved, stored, sizeof saved);
    if (*(int *)saved != 19) return 13;
    free(heap);

    // Only the target executes these safety negatives.
    if (argc > 1) {
        if (argv[1][0] == 'u') return ((struct Item *)heap_address)->number;
        if (argv[1][0] == 's') return *(int *)expired();
        if (argv[1][0] == 'o') return *end;
        if (argv[1][0] == 'f') return *(int *)(uintptr_t)1;
        if (argv[1][0] == 'r') {
            struct Item local = {0};
            uintptr_t only_field = (uintptr_t)&local.values[0];
            return *(int *)(only_field - offsetof(struct Item, values));
        }
        return 90;
    }
    return 0;
}
