#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>

struct Leaf { int key, value; };
struct Other { int key, value; };
struct Outer { int head; struct Leaf direct, rows[2]; int tail; };

static int calls;
static int *value_address(struct Leaf *p) { ++calls; return &p->value; }
static struct Leaf *leaf_of(int *value) {
    return (struct Leaf *)((unsigned char *)value - offsetof(struct Leaf, value));
}
static void *pass(void *p) { return p; }

int main(int argc, char **argv) {
    struct Outer object = {3, {7, 11}, {{13, 17}, {19, 23}}, 29};
    struct Leaf pair[2] = {{31, 37}, {41, 43}};
    struct Leaf *first = (struct Leaf *)&object.direct.key;
    if (first->value != 11) return 1;
    struct Leaf *direct = leaf_of(value_address(&object.direct));
    if (calls != 1 || direct->key != 7) return 2;
    direct->value = 47;
    if (object.direct.value != 47) return 3;
    struct Outer *outer = (struct Outer *)((char *)pass(&object.direct.value)
        - offsetof(struct Outer, direct) - offsetof(struct Leaf, value));
    if (outer->head != 3 || outer->tail != 29) return 4;
    struct Leaf *second = leaf_of(&pair[1].value);
    if (second->key != 41) return 5;
    struct Leaf *row = leaf_of(&object.rows[1].value);
    if (row->key != 19) return 6;
    struct Outer *from_row = (struct Outer *)((char *)&object.rows[1].value
        - offsetof(struct Outer, rows) - sizeof(struct Leaf) - offsetof(struct Leaf, value));
    from_row->tail = 53;
    if (object.tail != 53) return 7;
    uintptr_t address = (uintptr_t)&object.rows[0].value;
    struct Leaf *roundtrip = leaf_of((int *)address);
    if (roundtrip->key != 13) return 10;
    object.direct = (struct Leaf){59, 61};
    if (direct->value != 61 || first->key != 59) return 8;

    struct Outer *heap = malloc(sizeof(struct Outer));
    *heap = object;
    struct Leaf *heap_row = leaf_of(&heap->rows[1].value);
    heap_row->key = 67;
    if (heap->rows[1].key != 67) return 9;
    free(heap);

    /* Safety branches run only in the checked target. */
    if (argc > 1 && argv[1][0] == 't') return ((struct Other *)&object.direct.key)->value;
    if (argc > 1 && argv[1][0] == 'o') return ((struct Leaf *)((char *)&object.direct.value - 3))->value;
    if (argc > 1 && argv[1][0] == 'n') return ((struct Leaf *)((char *)&pair[0].value
        + sizeof(struct Leaf) - offsetof(struct Leaf, value)))->key;
    if (argc > 1 && argv[1][0] == 'd') return heap_row->key;
    if (argc > 1 && argv[1][0] == 'b') return *((unsigned char *)&object.direct.key + sizeof(int));
    return 0;
}
