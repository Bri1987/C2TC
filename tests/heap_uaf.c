#include <stdlib.h>
static void retire(int **slot) {
    int *retired = *slot;
    *slot = NULL;
    free(retired);
}
int main(void) {
    int *payload = malloc(sizeof(*payload));
    *payload = 7;
    int *snapshot = payload;
    retire(&payload);
    return *snapshot;
}
