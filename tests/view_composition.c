#include <stdlib.h>
#include <string.h>

struct Row { int number; unsigned char *items[2]; };
static void *allocate(size_t size) { return malloc(size); }

int main(int argc, char **argv) {
    unsigned char a = 65, b = 66;
    void *(*allocator)(size_t) = allocate;
    unsigned char **slots = allocator(3 * sizeof *slots);
    slots[0] = &a; slots[1] = &b; slots[2] = 0;
    char **view = (char **)slots, *out[3] = {0};
    memcpy(out, view, sizeof out);
    if (out[0] != (char *)&a || out[1] != (char *)&b || out[2]) return 1;
    unsigned char *bytes = (unsigned char *)view;
    char **restored = (char **)bytes;
    signed char **twice = (signed char **)restored;
    signed char *next = (signed char *)&b;
    memcpy(twice, &next, sizeof next);
    if (slots[0] != &b || slots[1] != &b || slots[2]) return 2;
    memmove(view + 1, view, 2 * sizeof *view);
    if (slots[2] != &b) return 3;

    // Invalid pointer bytes can be completely overwritten without decoding them.
    memset((unsigned char *)slots, 255, 3 * sizeof *slots);
    memcpy(view, out, sizeof *view);
    if (slots[0] != &a) return 4;
    memcpy(view + 1, out + 1, 2 * sizeof *view);
    if (slots[1] != &b || slots[2]) return 5;

    unsigned char ***roots = malloc(2 * sizeof *roots);
    roots[0] = slots; roots[1] = 0;
    char ***root_view = (char ***)roots, **recovered = 0;
    memcpy(&recovered, root_view, sizeof recovered);
    if (recovered != view || recovered[1] != (char *)&b) return 6;
    memset(root_view + 1, 0, sizeof *root_view);
    free(roots);

    struct Row *rows = calloc(2, sizeof *rows);
    rows[1].number = 9;
    rows[1].items[0] = &a;
    char **field = (char **)rows[1].items;
    memcpy(field, out, 2 * sizeof *field);
    if (rows[0].number || rows[1].number != 9 || rows[1].items[1] != &b) return 7;
    free(rows);

    if (argc > 1) {
        if (argv[1][0] == 'o') memcpy(out, view + 2, 2 * sizeof *view);
        if (argv[1][0] == 'd') {
            free(slots);
            memcpy(out, twice, sizeof *twice);
        }
        if (argv[1][0] == 'b') {
            memset((unsigned char *)slots, 255, sizeof *slots);
            memcpy(out, view, sizeof *view);
        }
        if (argv[1][0] == 'p') {
            unsigned char *target = malloc(1);
            slots[0] = target;
            memcpy(out, view, sizeof *view);
            free(target);
            return *out[0];
        }
        return 90;
    }
    free(slots);
    return 0;
}
