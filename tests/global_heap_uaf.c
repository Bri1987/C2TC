#include <stdlib.h>
static int *saved;
int main(void) {
    saved = malloc(sizeof(int));
    int *alias = saved;
    free(saved);
    return *alias;
}
