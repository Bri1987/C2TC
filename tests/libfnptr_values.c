#include <math.h>
#include <stdlib.h>

typedef double (*Math)(double);
static Math get_cosine(void) { return &cos; }
static int compare(const void *left, const void *right) {
    int a = *(const int *)left, b = *(const int *)right;
    return (a > b) - (a < b);
}

int main(void) {
    Math cosine = cos;
    Math again = get_cosine();
    if (cosine != again || cosine(0.0) != 1.0) return 1;
    Math functions[2] = {round, sin};
    if (functions[0](1.6) != 2.0 || functions[1](0.0) != 0.0) return 2;
    int values[4] = {9, 3, 7, 1};
    void (*sort)(void *, size_t, size_t, int (*)(const void *, const void *)) = qsort;
    sort(values, 4, sizeof(int), compare);
    if (values[0] != 1 || values[1] != 3 || values[2] != 7 || values[3] != 9) return 3;
    void *(*find)(const void *, const void *, size_t, size_t,
                  int (*)(const void *, const void *)) = bsearch;
    int key = 7;
    int *found = find(&key, values, 4, sizeof(int), compare);
    return !found || *found != 7;
}
