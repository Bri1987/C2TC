#include <stdlib.h>
#include <string.h>

struct Slots { int prefix; unsigned char *items[2]; unsigned char *tail; };
static int calls;
static char **as_chars(unsigned char **slots) { ++calls; return (char **)slots; }
static int copy_slots(char **view, char **out, size_t count) {
    memcpy(out, view, count * sizeof *view);
    return 0;
}
static char *expired(void) {
    unsigned char local = 9, *slot = &local;
    char **view = (char **)&slot, *saved = 0;
    memcpy(&saved, view, sizeof saved);
    return saved;
}
int main(int argc, char **argv) {
    unsigned char a = 65, b = 66, *slots[3] = {&a, &b, 0};
    char **view = (char **)slots, *out[3] = {0};
    copy_slots(as_chars(slots), out, 3);
    if (calls != 1 || out[0] != (char *)&a || out[1] != (char *)&b || out[2]) return 1;
    unsigned char *bytes = (unsigned char *)view;
    slots[0] = &b;
    memcpy(out, bytes, sizeof out);
    if (*out[0] != 66) return 2;
    memmove(view + 1, view, 2 * sizeof *view);
    if (slots[0] != &b || slots[1] != &b || slots[2] != &b) return 3;
    unsigned char saved[sizeof slots];
    memcpy(saved, bytes, sizeof saved / 2);
    memcpy(saved + sizeof saved / 2, bytes + sizeof saved / 2, sizeof saved - sizeof saved / 2);
    memset(view, 0, sizeof slots);
    if (slots[0] || slots[1] || slots[2]) return 4;
    memcpy(view, saved, sizeof saved);
    if (slots[0] != &b || slots[1] != &b || slots[2] != &b) return 5;
    signed char **twice = (signed char **)view, *next = (signed char *)&a;
    memcpy(twice + 1, &next, sizeof next);
    if (slots[0] != &b || slots[1] != &a || slots[2] != &b) return 6;
    char *copy = 0;
    memcpy(&copy, view++, sizeof copy);
    if (copy != (char *)&b || view != (char **)(slots + 1)) return 7;
    void **erased_slots = (void **)view;
    void *erased = 0;
    memcpy(&erased, erased_slots, sizeof erased);
    if (erased != &a) return 8;

    struct Slots record = {1, {&a, &b}, &b};
    char **field = (char **)record.items;
    copy_slots(field, out, 2);
    if (out[0] != (char *)&a || out[1] != (char *)&b) return 9;
    memset((char **)&record.tail, 0, sizeof record.tail);
    if (record.tail || record.prefix != 1) return 10;
    struct Slots rows[2] = {{1, {&a, 0}, 0}, {2, {&b, &a}, 0}};
    char **nested = (char **)rows[1].items;
    memcpy(nested, out, sizeof rows[1].items);
    if (rows[1].items[0] != &a || rows[1].items[1] != &b || rows[0].items[0] != &a) return 11;

    if (argc > 1) {
        if (argv[1][0] == 'o') memcpy(out, view + 1, 2 * sizeof *view);
        if (argv[1][0] == 'b') memset(view, 255, sizeof *view);
        if (argv[1][0] == 's') return *expired();
        if (argv[1][0] == 'd') {
            unsigned char *heap = malloc(1);
            *heap = 77;
            char **alias = (char **)&heap;
            memcpy(&copy, alias, sizeof copy);
            free(heap);
            return *copy;
        }
        return 90;
    }
    return 0;
}
