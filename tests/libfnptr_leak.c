#include <stdlib.h>
int main(void) {
    void *(*allocate)(size_t) = malloc;
    (void)allocate(8);
    return 0;
}
