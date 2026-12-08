#include <stdlib.h>
#include <string.h>

static void release(void *value) { free(value); }
int main(void) {
    size_t count = 2;
    int *values = malloc(count++ * sizeof(*values));
    if (!values || count != 3) return 1;
    values[0] = 17;
    values[1] = 29;
    int *copy = calloc(2, sizeof(*copy));
    if (!copy || copy[0] != 0 || copy[1] != 0) return 2;
    memcpy(copy, values, 2 * sizeof(*copy));
    if (copy[0] != 17 || copy[1] != 29) return 3;
    values = realloc(values, 4 * sizeof(*values));
    if (!values || values[0] != 17 || values[1] != 29) return 4;
    values[2] = 41;
    values[3] = 53;
    values = realloc(values, sizeof(*values));
    if (!values || values[0] != 17) return 5;
    release((unsigned char *)values);
    free(copy);
    char *text = strdup("hello");
    if (!text || text[0] != 'h' || text[4] != 'o' || text[5] != 0) return 6;
    text[0] = 'H';
    if (text[0] != 'H') return 7;
    free((unsigned char *)text);
    free(NULL);
    return 0;
}
