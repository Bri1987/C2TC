#include <stdlib.h>
int main(void) {
    void *memory = malloc(0);
    (void)memory;
    return 0;
}
