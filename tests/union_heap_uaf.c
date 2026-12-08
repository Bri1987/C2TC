#include <stdlib.h>
union Number { int integer; };
int main(void) {
    union Number *value = calloc(1, sizeof(union Number));
    int *alias = &value->integer;
    free(value);
    return *alias;
}
