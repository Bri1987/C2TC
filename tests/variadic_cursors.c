#include <stdarg.h>
typedef int (*Unary)(int);
static int inc(int x) { return x + 1; }
static int unused_args(int value, ...) { return value + 1; }
static int unused_cursor(va_list source, int value) { return value + 1; }
static int next(va_list *cursor) { return va_arg(*cursor, int); }
static va_list *locate(va_list *cursor, int *calls) { ++*calls; return cursor; }
static int snapshot(va_list source) {
    if (unused_cursor(source, 2) != 3) return -1;
    va_list copy;
    va_copy(copy, source);
    int result = va_arg(copy, int);
    va_end(copy);
    return result;
}
static int cursors(int tag, ...) {
    va_list args, copy;
    int calls = 0;
    va_start(*locate(&args, &calls), tag);
    int first = va_arg(*locate(&args, &calls), int);
    if (calls != 2 || first != 3) return 1;
    va_copy(*locate(&copy, &calls), args);
    if (snapshot(copy) != 5 || next(&copy) != 5 || next(&copy) != 7) return 2;
    if (next(&args) != 5 || next(&args) != 7) return 3;
    va_end(*locate(&copy, &calls));
    va_end(args);
    return calls != 4;
}
__attribute__((sentinel))
static int *pointers(int tag, ...) {
    va_list args;
    va_start(args, tag);
    int *value = va_arg(args, int *);
    void *erased = va_arg(args, void *);
    Unary f = va_arg(args, Unary);
    Unary empty = va_arg(args, Unary);
    void *end = va_arg(args, void *);
    *value = f(*value);
    if (empty || end || erased != value) return 0;
    va_end(args);
    return value;
}
int main(void) {
    if (cursors(0, 3, 5, 7)) return 1;
    int value = 11;
    if (unused_args(3, &value, inc) != 4) return 3;
    Unary empty = 0;
    int *back = pointers(0, &value, (void *)&value, inc, empty, (void *)0);
    return back != &value || value != 12;
}
