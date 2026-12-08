#include <stdlib.h>

int main(void) {
    int *pointer = malloc(sizeof(*pointer));
    if (!pointer) return 1;
    *pointer = 7;
    void *erased = (void *)pointer;
    free(pointer);
    int *restored = erased;
    return *restored;
}
