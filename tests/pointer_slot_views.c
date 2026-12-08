#include <stdlib.h>

struct Fields { unsigned char *array[2]; unsigned char *tail; };
struct Item { int x, y; };
static int calls;
static unsigned char **counted(unsigned char **p) { ++calls; return p; }
static char **convert(unsigned char **p) { return (char **)p; }
static void store(char **out, char *value) { *out = value; }
static int local_record_view(void) {
    struct Local { int x; } item = {19};
    struct Local *pointer = &item;
    unsigned char **view = (unsigned char **)&pointer;
    *view = (unsigned char *)&item;
    return pointer->x;
}

int main(int argc, char **argv) {
    unsigned char a = 65, b = 66;
    unsigned char *p = &a;
    char **view = convert(counted(&p));
    if (calls != 1 || **view != 65) return 1;
    store(view, (char *)&b);
    if (p != &b || **view != 66) return 2;
    p = &a;
    if (**view != 65 || (unsigned char **)view != &p) return 3;

    unsigned char *array[2] = {&a, &b};
    char **elements = (char **)array;
    char **second = (char **)&array[1];
    if (elements + 1 != second || second - elements != 1) return 4;
    *second = (char *)&a;
    if (array[1] != &a) return 5;
    void *erased = second;
    char **restored = erased;
    if (restored != second || **restored != 65) return 6;
    if (argc > 1 && argv[1][0] == 'o') return **(elements + 2);

    struct Fields fields = {{&a, &b}, &a};
    char **field_view = (char **)&fields.array[1];
    *field_view = (char *)&a;
    if (fields.array[1] != &a) return 7;
    fields = (struct Fields){{&b, &b}, &b};
    if (**field_view != 66) return 8;
    char **tail = (char **)&fields.tail;
    *tail = 0;
    if (fields.tail != 0) return 9;
    if ((unsigned char **)tail != &fields.tail) return 21;
    if (argc > 1 && argv[1][0] == 'f') return **(tail + 1);

    unsigned char **middle = &p;
    char ***deep = (char ***)&middle;
    if (***deep != 65) return 10;
    **deep = (char *)&b;
    if (p != &b) return 11;
    *deep = elements;
    if (middle != array || ***deep != 65) return 12;

    void *any = &a;
    unsigned char **typed = (unsigned char **)&any;
    if (**typed != 65) return 13;
    *typed = &b;
    if (any != &b) return 14;

    struct Item item = {7, 9};
    struct Item *item_ptr = &item;
    unsigned char **bytes_slot = (unsigned char **)&item_ptr;
    if (*bytes_slot != (unsigned char *)&item) return 15;
    *bytes_slot = (unsigned char *)&item;
    if (item_ptr->y != 9) return 16;

    void *erased_slots[2] = {&a, &b};
    unsigned char **erased_view = (unsigned char **)erased_slots;
    unsigned char **erased_second = (unsigned char **)&erased_slots[1];
    if (erased_view + 1 != erased_second || erased_second - erased_view != 1 ||
        **erased_second != 66) return 17;
    *erased_second = &a;
    if (erased_slots[1] != &a) return 18;
    const unsigned char *readonly = &a;
    const char **readonly_view = (const char **)&readonly;
    *readonly_view = (const char *)&b;
    if (*readonly != 66 || **readonly_view != 66) return 19;
    if (local_record_view() != 19) return 20;
    unsigned char text[3] = {1, 2, 3};
    p = text;
    char *previous = (*view)++;
    if (p != text + 1 || *previous != 1 || **view != 2) return 22;
    *view += 1;
    if (p != text + 2 || **view != 3) return 23;

    if (argc > 1 && argv[1][0] == 's') {
        char **dead;
        { unsigned char *local = &a; dead = (char **)&local; }
        return **dead;
    }
    if (argc > 1 && argv[1][0] == 'd') {
        { unsigned char local = 70; p = &local; }
        char *dead = *view;
        return *dead;
    }
    return 0;
}
