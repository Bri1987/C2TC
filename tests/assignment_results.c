#include <stdlib.h>

struct Link { int value; struct Link *next; struct Link *prev; };
struct Pair { int *pointer; int values[2]; };
static int *global_pointer;
static int calls;
static int rhs_calls;
static int order;

static int **locate(int **slot) { ++calls; return slot; }
static int *counted(int *pointer) { ++rhs_calls; return pointer; }
static struct Pair assign_pair(struct Pair *target, struct Pair source) {
    return (*target = source);
}
static int *set_static(int *next) {
    static int *pointer;
    return (pointer = next);
}
static int *set_global(int *next) { return (global_pointer = next); }
static struct Link *step(struct Link *link, int digit) {
    order = order * 10 + digit;
    return link->next;
}
static int sequences(void) {
    struct Link last = {3, 0, 0}, middle = {2, &last, 0}, first = {1, &middle, 0};
    struct Link *a = 0, *b = 0;
    int count = 0;
    for ((void)(a = &first), b = &first; a && b;
         (void)(a = step(a, 1)), b = step(b, 2)) {
        ++count;
        if (count == 1) continue;
        if (a != b) return 1;
    }
    if (count != 3 || order != 121212 || a || b) return 2;
    int index = 0;
    for (a = &first, b = &first; a && b; a = a->next, b = b->next) {
        ++index;
        if (index == 2) break;
    }
    if (index != 2 || a != &middle || b != &middle) return 3;
    /* Mixed and value-returning comma expressions keep their own boundaries. */
    index = 0;
    for (a = &first; a; ++index, a = a->next) {}
    if (index != 3) return 4;
    b = (a = &middle, a);
    return a != &middle || b != &middle;
}
int main(void) {
    int x = 4, y = 7;
    int *a = 0, *b = 0, *result = 0;
    result = a = b = &x;
    if (result != &x || a != &x || b != &x) return 1;
    int **slot = &a;
    result = (b = (*slot = &y));
    if (result != &y || a != &y || b != &y) return 2;
    result = (*locate(&a) = counted(&x));
    if (calls != 1 || rhs_calls != 1 || result != &x || a != &x) return 3;
    int *items[2] = {0, 0};
    int index = 0;
    result = (items[index++] = counted(&y));
    if (index != 1 || rhs_calls != 2 || result != &y || items[0] != &y) return 4;
    result = set_static(&x);
    if (result != &x || set_global(&y) != &y || global_pointer != &y) return 5;
    void *erased = 0;
    void *erased_result = (erased = &x);
    if (erased != &x || erased_result != &x) return 6;
    int choose = 0;
    result = choose ? (b = &x) : (b = &y);
    if (result != &y || b != &y) return 7;
    if ((choose && (b = &x)) || b != &y) return 8;
    choose = 1;
    result = choose ? (b = &x) : (b = &y);
    if (result != &x || b != &x) return 9;
    struct Pair source = {&x, {3, 5}}, target = {&y, {7, 9}}, copy = {0};
    copy = (target = source);
    target.values[0] = 11;
    if (copy.pointer != &x || copy.values[0] != 3 || source.values[0] != 3) return 10;
    copy = assign_pair(&target, source);
    target.values[1] = 13;
    if (copy.pointer != &x || copy.values[1] != 5 || source.values[1] != 5) return 14;
    struct Link *heap = calloc(1, sizeof(*heap));
    if (!heap) return 11;
    struct Link leaf = {9, 0, 0};
    heap->next = &leaf;
    result = 0;
    struct Link *assigned = (heap->prev = heap->next = 0);
    if (assigned || heap->next || heap->prev) return 12;
    free(heap);
    return sequences() ? 13 : 0;
}
