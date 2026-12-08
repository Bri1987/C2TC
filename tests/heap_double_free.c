#include <stdlib.h>
int main(void) {
    int *value = malloc(sizeof(*value));
    void *alias = value;
    free(value);
    free(alias);
    return 0;
}
