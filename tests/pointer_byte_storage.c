#include <stdlib.h>
#include <string.h>

struct Item { int number; int *pointer; struct Item *next; };
struct Bytes { unsigned char data[sizeof(struct Item)]; int tag; };
static void *allocate(size_t size) { return malloc(size); }
static void *(*allocator)(size_t) = allocate;

static int *stack_pointer(void) {
    int value = 13, *pointer = &value, *copy = 0;
    unsigned char bytes[sizeof pointer];
    memcpy(bytes, &pointer, sizeof pointer);
    memcpy(&copy, bytes, sizeof copy);
    return copy;
}

int main(int argc, char **argv) {
    int value = 19;
    struct Item *heap = allocator(2 * sizeof *heap);
    heap[0].number = 7;
    heap[0].pointer = &value;
    heap[0].next = heap;
    memcpy(heap + 1, heap, sizeof *heap);
    if (heap[1].number != 7 || heap[1].pointer != &value || heap[1].next != heap) return 1;

    unsigned char bytes[sizeof *heap], copied[sizeof *heap];
    memcpy(bytes, heap, sizeof *heap);
    memcpy(copied, bytes, sizeof bytes);
    struct Item saved = {0};
    memcpy(&saved, copied, sizeof saved);
    if (saved.pointer != &value || saved.next != heap) return 2;
    // A scalar write or a short writable slice must leave later slots intact.
    copied[0] = 0;
    memset(copied, 0, sizeof saved.number);
    unsigned char prefix[sizeof saved.number] = {0};
    memcpy(copied, prefix, sizeof prefix);
    memcpy(&saved, copied, sizeof saved);
    if (saved.number != 0 || saved.pointer != &value || saved.next != heap) return 3;

    struct Bytes buffers[2] = {0};
    memcpy(buffers[1].data, bytes, sizeof bytes);
    struct Bytes clone = buffers[1], duplicate = {0};
    memcpy(&duplicate, &clone, sizeof clone);
    memcpy(&saved, duplicate.data, sizeof saved);
    if (saved.number != 7 || saved.pointer != &value || saved.next != heap) return 4;
    unsigned char rows[2][sizeof saved];
    memcpy(rows[0], clone.data, sizeof saved);
    memcpy(rows[1], rows[0], sizeof saved);
    memcpy(&saved, rows[1], sizeof saved);
    if (saved.pointer != &value || saved.next != heap) return 5;
    unsigned long words[(sizeof saved + sizeof(unsigned long) - 1) / sizeof(unsigned long)];
    memcpy(words, &saved, sizeof saved);
    memcpy(&saved, words, sizeof saved);
    if (saved.pointer != &value || saved.next != heap) return 9;

    // Fragmented copies reassemble in storage before decoding a pointer value.
    int *pointer = &value, *result = 0;
    unsigned char fragments[sizeof pointer];
    size_t half = sizeof pointer / 2;
    memcpy(fragments + half, (unsigned char *)&pointer + half, sizeof pointer - half);
    memcpy(fragments, &pointer, half);
    memcpy(&result, fragments, sizeof result);
    if (result != &value || *result != 19) return 6;
    // Realloc copies provenance and then invalidates pointers to the old block.
    heap[0].next = 0;
    heap = realloc(heap, 3 * sizeof *heap);
    if (heap[0].number != 7 || heap[0].pointer != &value || heap[0].next != 0) return 7;

    if (argc > 1) {
        if (argv[1][0] == 'd') { free(heap); return heap[0].number; }
        if (argv[1][0] == 's') return *stack_pointer();
        if (argv[1][0] == 'r') return heap[1].next->number;
        if (argv[1][0] == 'w') {
            fragments[0] = 255;
            memcpy(&result, fragments, sizeof result);
        }
        if (argv[1][0] == 'm') {
            memset(fragments, 255, sizeof fragments);
            memcpy(&result, fragments, sizeof result);
        }
        free(heap);
        return 90;
    }
    memset(heap, 0, 3 * sizeof *heap);
    if (heap[0].pointer != 0 || heap[1].next != 0) return 8;
    free(heap);
    return 0;
}
