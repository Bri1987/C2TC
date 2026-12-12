#include <stdlib.h>
#include <string.h>

struct Pair { int *pointer; int count; };
union Choice {
    int *pointer;
    int **slot;
    void *erased;
    int scalar;
    struct Pair pair;
    int *items[2];
    unsigned char bytes[sizeof(struct Pair)];
};
struct Box { int tag; union Choice choice; };
static union Choice global = {.pointer = 0};
static union Choice copy(union Choice value) { return value; }
static union Choice make(int *pointer) { return (union Choice){.pointer = pointer}; }
static union Choice *once(union Choice *value, int *calls) { ++*calls; return value; }
static int *expired(void) {
    int value = 7;
    union Choice saved = {.pointer = &value};
    return saved.pointer;
}

int main(int argc, char **argv) {
    // A sentinel may be copied without ever dereferencing it.
    union Choice sentinel = {.pointer = (int *)1};
    if (copy(sentinel).pointer != (int *)1) return 7;
    int values[2] = {17, 23};
    union Choice choice = {.pointer = values};
    if (*choice.pointer != 17 || choice.erased != values || make(values).pointer != values) return 1;
    global = copy(choice);
    choice.pointer = values + 1;
    if (*global.pointer != 17 || *choice.pointer != 23) return 2;
    int **slot = &choice.pointer;
    *slot = values;
    int calls = 0;
    once(&choice, &calls)->pointer++;
    if (calls != 1 || *choice.pointer != 23) return 3;
    int *direct = values;
    union Choice slots = {.slot = &direct};
    *copy(slots).slot = values + 1;
    if (direct != values + 1) return 7;

    struct Box boxes[2] = {{0, {.pair = {values, 9}}}, {1, {.items = {values, values + 1}}}};
    boxes[0].choice.pair.count += 2;
    boxes[1].choice.items[0] = values + 1;
    if (boxes[0].choice.pair.count != 11 || *boxes[0].choice.pair.pointer != 17 ||
        *boxes[1].choice.items[0] != 23 || *boxes[1].choice.items[1] != 23) return 4;
    union Choice *heap = calloc(2, sizeof *heap);
    heap[0] = boxes[0].choice;
    memcpy(heap + 1, heap, sizeof *heap);
    unsigned char bytes[sizeof *heap];
    memcpy(bytes, heap + 1, sizeof bytes);
    memcpy(&choice, bytes, sizeof choice);
    if (choice.pair.pointer != values || choice.pair.count != 11) return 5;
    memset(heap, 0, 2 * sizeof *heap);
    if (heap[0].pointer != 0 || heap[1].pointer != 0) return 6;
    free(heap);

    if (argc > 1) {
        if (argv[1][0] == 's') return *expired();
        if (argv[1][0] == 'd') { heap = malloc(sizeof *heap); free(heap); return *heap->pointer; }
        if (argv[1][0] == 'o') { choice.pointer = values + 2; return *choice.pointer; }
        if (argv[1][0] == 'b') {
            memset(choice.bytes, 255, sizeof(int *));
            return *choice.pointer;
        }
        if (argv[1][0] == 'n') { choice.scalar = 1; return *choice.pointer; }
        return 90;
    }
    return 0;
}
