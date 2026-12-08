#include <stdlib.h>
int main(void) {
    int *values = malloc(2 * sizeof(*values));
    free(values + 1);
    return 0;
}
