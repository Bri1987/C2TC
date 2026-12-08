#include <stdlib.h>
int main(void) {
    int *value = malloc(sizeof(*value));
    return value[1];
}
