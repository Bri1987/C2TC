#include <stdlib.h>
#include <string.h>

static int compare(const void *a, const void *b) {
    int x = *(const int *)a, y = *(const int *)b;
    return (x > y) - (x < y);
}

int main(void) {
    const char *value = getenv("PATH");
    if (value == NULL || value[0] == 0) return 1;
    char buffer[64];
    char *resolved = realpath("/", buffer);
    if (resolved != buffer || strcmp(buffer, "/") != 0) return 2;
    char *allocated = realpath("/", NULL);
    if (allocated == NULL || strcmp(allocated, "/") != 0) return 3;
    free(allocated);
    if (realpath("/cpp2trustc_missing_rule_probe", buffer) != NULL) return 4;
    int values[3] = {3, 1, 2};
    qsort(values, 3, sizeof(int), compare);
    if (values[0] != 1 || values[2] != 3) return 5;
    int key = 2;
    int *found = bsearch(&key, values, 3, sizeof(int), compare);
    if (found == NULL || *found != 2) return 6;
    return 0;
}
