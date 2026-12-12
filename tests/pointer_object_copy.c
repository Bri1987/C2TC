#include <stdlib.h>
#include <string.h>

struct Item { int number; int *pointer; struct Item *next; };
struct Batch { struct Item rows[2]; int *links[2][2]; void *opaque; };

static int *expired(void) {
    int local = 11, *source = &local, *copy = 0;
    memcpy(&copy, &source, sizeof copy);
    return copy;
}

int main(int argc, char **argv) {
    int value = 19;
    struct Item source = {7, &value, 0}, dest = {0};
    source.next = &source;
    memcpy(&dest, &source, sizeof source);
    if (dest.number != 7 || dest.pointer != &value || *dest.pointer != 19 ||
        dest.next != &source) return 1;
    // Updating the scalar prefix must retain both pointer fields.
    memset((unsigned char *)&dest, 0, sizeof dest.number);
    if (dest.number != 0 || dest.pointer != &value || dest.next != &source) return 2;
    unsigned char *representation = (unsigned char *)&dest;
    struct Item *view = (struct Item *)representation;
    if (view->pointer != &value || view->next != &source) return 6;
    view->number = 9;
    if (dest.number != 9 || dest.pointer != &value || dest.next != &source) return 7;
    int *pointer = &value, *copy = 0;
    memcpy(&copy, &pointer, sizeof pointer);
    if (copy != &value || *copy != 19) return 3;
    int *slots[3] = {&value, 0, &source.number};
    memmove(slots + 1, slots, 2 * sizeof *slots);
    if (slots[0] != &value || slots[1] != &value || slots[2] != 0) return 4;
    struct Batch batch = {{{3, &value, &source}, {5, 0, 0}},
                          {{&value, 0}, {0, &source.number}}, &source};
    struct Batch saved = {0};
    memcpy(&saved, &batch, sizeof batch);
    if (saved.rows[0].number != 3 || saved.rows[0].pointer != &value ||
        saved.rows[0].next != &source || saved.rows[1].number != 5 ||
        saved.rows[1].pointer != 0 || saved.links[0][0] != &value ||
        saved.links[1][1] != &source.number || saved.opaque != &source) return 5;
    if (argc > 1) {
        if (argv[1][0] == 'o') memcpy(&dest, &source, sizeof source + 1);
        if (argv[1][0] == 's') return *expired();
        if (argv[1][0] == 'd') {
            int *heap = malloc(sizeof *heap);
            *heap = 23;
            memcpy(&copy, &heap, sizeof copy);
            free(heap);
            return *copy;
        }
        if (argv[1][0] == 'b') {
            memset(&dest, 255, sizeof dest);
            return *dest.pointer;
        }
        return 90;
    }
    memset(&dest, 0, sizeof dest);
    memset(&saved, 0, sizeof saved);
    return dest.number != 0 || dest.pointer != 0 || dest.next != 0 ||
           saved.rows[0].pointer != 0 || saved.links[1][1] != 0 || saved.opaque != 0;
}
