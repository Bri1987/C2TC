#include <stdarg.h>
#include <stdio.h>

struct Fields { unsigned char *array[2], *tail; };
struct Item { int x, y; };
struct Node { int value; struct Node *next; };
static int calls;
static unsigned char global_value = 31, *global_pointer = &global_value;
static void *global_slot = &global_pointer;
static void *pass(void *p) { ++calls; return p; }
static char **restore(void *p) { return p; }
static void set(void *p, char *value) { *restore(p) = value; }

static int variadic_read(va_list ap) {
    unsigned char **original = va_arg(ap, unsigned char **);
    char **view = (char **)original;
    void *erased = va_arg(ap, void *);
    char **other = erased;
    struct Item *item = va_arg(ap, struct Item *);
    unsigned char *bytes = (unsigned char *)item;
    struct Item *again = (struct Item *)bytes;
    struct Node **node = va_arg(ap, struct Node **);
    if ((*node)->value != 7 || (*node)->next != 0) return 1;
    *node = 0;
    *view = *other;
    return **view == 66 && again->y == 9 ? 0 : 2;
}
static int variadic(int count, ...) {
    va_list ap, copy;
    va_start(ap, count);
    va_copy(copy, ap);
    unsigned char **first = va_arg(copy, unsigned char **);
    if (**first != 65) return 3;
    va_end(copy);
    int result = variadic_read(ap);
    va_end(ap);
    return result;
}

static int local_record(void) {
    struct Local { int value; } item = {19};
    struct Local *p = &item;
    void *erased = &p;
    unsigned char **bytes = erased;
    if (*bytes != (unsigned char *)&item) return 1;
    *bytes = (unsigned char *)&item;
    return p->value == 19 ? 0 : 2;
}

int main(int argc, char **argv) {
    unsigned char a = 65, b = 66;
    unsigned char *p = &a;
    void *erased = pass(&p);
    unsigned char **exact = erased;
    char **view = restore(erased);
    if (calls != 1 || exact != &p || **view != 65) return 1;
    set(erased, (char *)&b);
    if (p != &b || **view != 66) return 2;
    p = &a;
    if (**view != 65 || (void *)view != erased) return 3;
    char **global_view = global_slot;
    if (**global_view != 31) return 17;
    *global_view = 0;
    if (global_pointer != 0) return 18;
    void *(*callback)(void *) = pass;
    char **via_callback = callback(&p);
    if (via_callback != view || **via_callback != 65) return 19;

    unsigned char *array[2] = {&a, &b};
    char **elements = pass(array);
    char **second = pass(array + 1);
    if (elements + 1 != second || second - elements != 1) return 4;
    *second = (char *)&a;
    if (array[1] != &a) return 5;
    if (argc > 1 && argv[1][0] == 'o') return **(elements + 2);

    struct Fields fields = {{&a, &b}, &a};
    char **field = pass(&fields.array[1]);
    *field = (char *)&a;
    if (fields.array[1] != &a) return 6;
    fields = (struct Fields){{&b, &b}, &b};
    if (**field != 66) return 7;
    char **tail = pass(&fields.tail);
    *tail = 0;
    if (fields.tail != 0) return 8;
    if (argc > 1 && argv[1][0] == 'f') return **(tail + 1);

    unsigned char **middle = &p;
    char ***deep = pass(&middle);
    if (***deep != 65) return 9;
    **deep = (char *)&b;
    if (p != &b) return 10;
    *deep = elements;
    if (middle != array || ***deep != 65) return 11;

    void *any = &a;
    unsigned char **typed = pass(&any);
    if (**typed != 65) return 12;
    *typed = &b;
    if (any != &b) return 13;
    const unsigned char *readonly = &a;
    const char **readonly_view = pass(&readonly);
    *readonly_view = (const char *)&b;
    if (*readonly != 66 || **readonly_view != 66) return 14;
    if (local_record()) return 15;

    FILE *handle = NULL;
    void *handle_slot = &handle;
    FILE **exact_handle = handle_slot;
    void **opaque_handle = handle_slot;
    *opaque_handle = NULL;
    if (*exact_handle != NULL || *opaque_handle != NULL) return 20;

    struct Item item = {7, 9};
    struct Node node = {7, 0}, *node_ptr = &node;
    unsigned char *q = &b;
    p = &a;
    int before = calls;
    if (variadic(4, &p, pass(&q), &item, &node_ptr) || node_ptr != 0 ||
        p != &b || calls != before + 1) return 16;
    if (argc > 1 && argv[1][0] == 's') {
        void *dead;
        { unsigned char *local = &a; dead = &local; }
        char **slot = dead;
        return **slot;
    }
    if (argc > 1 && argv[1][0] == 'd') {
        { unsigned char local = 70; p = &local; }
        char *dead = *view;
        return *dead;
    }
    return 0;
}
