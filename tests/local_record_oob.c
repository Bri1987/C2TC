#include <stdlib.h>
int main(void) {
    struct Local { int value; };
    struct Local *p = malloc(sizeof(struct Local));
    return p[1].value;
}
