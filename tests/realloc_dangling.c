#include <stdlib.h>
int main(void) {
    int *value = malloc(sizeof(*value));
    *value = 7;
    int *alias = value;
    int *next = realloc(value, 2 * sizeof(*value));
    int observed = *alias;
    free(next);
    return observed;
}
