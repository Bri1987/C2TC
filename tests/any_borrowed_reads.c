#include <stdlib.h>

int main(void) {
    void *single = malloc(sizeof(int));
    if (single == NULL) return 1;
    *(int *)single = 17;
    if (*(int *)single != 17) return 2;

    void *slots[2] = {malloc(sizeof(int)), NULL};
    int index = 0;
    if (slots[index++] == NULL || index != 1) return 3;
    *(int *)slots[0] = 29;
    if (*(int *)slots[0] != 29 || slots[1] != NULL) return 4;

    free(slots[0]);
    free(single);
    return 0;
}
