#include <stdlib.h>
int main(void) {
    void *(*allocate)(size_t) = malloc;
    void (*release)(void *) = free;
    void *value = allocate(8);
    release(value);
    release(value);
    return 0;
}
