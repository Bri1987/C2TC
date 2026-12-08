#include "global_shared.h"
static long private_value = 7;
const unsigned limit = 99;
int zeros[3];
struct Shared shared = { 6, &zeros[2] };
struct GlobalLink right = { &left };
static int matrix[2][5];
long *get_total(void) { return &total; }
int bump(void) {
    static int calls;
    matrix[1][4] = 99;
    void *erased = matrix;
    int (*rows)[5] = erased;
    if (rows[1][4] != 99) return -1;
    shared.value += private_value + calls++;
    ++*shared.target;
    return shared.value;
}
