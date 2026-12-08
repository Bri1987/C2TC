#include <stdlib.h>
int main(void) {
    typedef struct { struct { int value; } nested; } Local;
    Local *p = malloc(sizeof(Local));
    p->nested.value = 5;
    int *field = &p->nested.value;
    free(p);
    return *field;
}
