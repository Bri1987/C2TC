#include <stdlib.h>
int main(void) {
    void *(*allocate)(size_t) = malloc;
    void (*release)(void *) = free;
    int *value = allocate(sizeof(int));
    *value = 7;
    int *alias = value;
    release(value);
    return *alias;
}
