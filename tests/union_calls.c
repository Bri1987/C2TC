#include <stdarg.h>
#include <stdlib.h>
#include <string.h>
union Number { int integer; unsigned char bytes[4]; };
static union Number shift(union Number value, int delta) { value.integer += delta; return value; }
static union Number tail(int count, ...) {
    va_list args;
    va_start(args, count);
    union Number first = va_arg(args, union Number);
    union Number last = va_arg(args, union Number);
    va_end(args);
    last.integer += first.integer;
    return last;
}
int main(void) {
    union Number first = {.integer = 3};
    union Number (*call)(union Number, int) = shift;
    union Number next = call(first, 4);
    union Number result = tail(2, first, next);
    if (first.integer != 3 || next.integer != 7 || result.integer != 10) return 1;
    union Number *heap = calloc(2, sizeof(union Number));
    if (!heap) return 2;
    heap[0] = first;
    heap[1] = next;
    heap[1].integer += 1;
    if (heap[0].integer != 3 || heap[1].integer != 8 || (heap + 1) - heap != 1) return 3;
    memcpy(&result, heap + 1, sizeof(result));
    free(heap);
    return result.integer != 8;
}
