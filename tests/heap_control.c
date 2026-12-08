#include <stdlib.h>

static void *create(size_t bytes, int *calls) {
    ++*calls;
    return malloc(bytes);
}
static int *grow(int *value, size_t bytes, int *calls) {
    ++*calls;
    return realloc(value, bytes);
}
static int *echo(int *value, int *calls) {
    ++*calls;
    return value;
}
static void discard_return(int *value, int *calls) {
    return (void)echo(value, calls);
}
static int read_aliases(int *left, int *right) {
    return *left + *right;
}
static void update_aliases(int *left, int *right) {
    *left += 1;
    *right += 1;
}
static int worker(int stop, int *calls) {
    int *value = create(sizeof(*value), calls);
    if (!value) return -1;
    *value = 9;
    if (stop) { free(value); return 0; }
    value = grow(value, 2 * sizeof(*value), calls);
    if (!value || value[0] != 9) return -2;
    value[1] = 13;
    int result = value[0] + value[1];
    free(value);
    return result;
}
int main(void) {
    int calls = 0;
    if (worker(1, &calls) != 0 || worker(0, &calls) != 22 || calls != 3) return 1;
    int *temporary = malloc(sizeof(*temporary));
    if (!temporary) return 5;
    *temporary = 4;
    if (read_aliases(temporary, temporary) != 8) return 7;
    update_aliases(temporary, temporary);
    if (*temporary != 6) return 8;
    echo(temporary, &calls);
    for (int i = 0; i < 2; echo(temporary, &calls)) ++i;
    (void)(echo(temporary, &calls), 0);
    int discarded = (echo(temporary, &calls), 5);
    (void)(temporary = temporary);
    discard_return(temporary, &calls);
    if (discarded != 5 || calls != 9) return 6;
    free(temporary);
    for (int i = 0; i < 5; ++i) {
        int *value = calloc(1, sizeof(*value));
        if (!value) return 2;
        *value = i;
        int actual = *value;
        free(value);
        if (actual != i) return 3;
    }
    int *from_null = realloc(NULL, sizeof(*from_null));
    if (!from_null) return 4;
    *from_null = 6;
    from_null = realloc(from_null, 0);
    free(from_null);
    void *zero = malloc(0);
    free(zero);
    return 0;
}
