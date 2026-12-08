#define _GNU_SOURCE
#include <stdarg.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>

static int global_value = 7;
typedef int (*Operation)(int);
static int increment(int value) { return value + 1; }
static int invoke(int tag, ...) {
    va_list ap;
    va_start(ap, tag);
    Operation operation = va_arg(ap, Operation);
    va_end(ap);
    return operation(4);
}
static int compare(const void *a, const void *b) {
    int x = **(int *const *)a, y = **(int *const *)b;
    return (x > y) - (x < y);
}
struct Record { int first; int array[2]; };
struct Link { int *pointer; };
int main(void) {
    int *global = &global_value;
    if (*global != 7 || global_value != 7) return 1;
    int value = 7;
    struct Link link = { &value };
    int **slot = &link.pointer;
    if (!link.pointer || **slot != 7) return 2;
    void *erased = &value;
    void **erased_slot = &erased;
    if (*(int *)erased != 7 || *(int *)*erased_slot != 7) return 3;
    Operation operation = increment;
    if (invoke(0, increment) != 5 || invoke(0, operation) != 5) return 4;
    struct Record record = { 0 };
    int *element = &record.array[1];
    *element = 7;
    if (record.first || record.array[0] || record.array[1] != 7) return 5;
    char *text = NULL;
    if (asprintf(&text, "%cX", 0) != 2) return 6;
    int valid = text[0] == 0 && text[1] == 'X' && text[2] == 0;
    free(text);
    if (!valid) return 7;
    int x = 3, y = 1, z = 2;
    int *pointers[] = { &x, &y, &z };
    qsort(pointers, 3, sizeof pointers[0], compare);
    if (*pointers[0] != 1 || *pointers[1] != 2 || *pointers[2] != 3) return 8;
    int *source = &value, *target = NULL;
    unsigned char *src = (unsigned char *)&source;
    unsigned char *dst = (unsigned char *)&target;
    for (size_t i = 0; i < sizeof source; ++i) dst[i] = src[i];
    if (target != source || *target != 7) return 9;
    unsigned char overlap[] = { 1, 2, 3, 4, 5 };
    src = overlap;
    dst = overlap + 1;
    for (size_t i = 0; i < 4; ++i) { dst[i] = src[i]; }
    for (size_t i = 0; i < 5; ++i) if (overlap[i] != 1) return 10;
    return 0;
}
