#include <stddef.h>
#include <stdlib.h>

struct Item { int value; };
static int calls;
static int *once(int *p) { ++calls; return p; }
static int answer(void) { return 7; }

int main(void) {
    int values[3] = {1, 2, 3};
    int *p = values;
    int *nil = NULL;
    if (p == NULL || NULL == p || p == 0 || 0 == p) return 1;
    if (!(nil == NULL) || nil != (void *)0 || (void *)0 != nil) return 2;
    if (!(p != NULL) || !(NULL != p)) return 3;
    if (once(p) == NULL || calls != 1) return 4;
    void *opaque = p;
    int (*fn)(void) = answer;
    if (opaque == NULL || fn == 0 || fn() != 7) return 5;
    if (fn == NULL) return 12;
    int *volatile visible = p;
    if (visible == NULL) return 6;

    *p = 7;
    int value = 9;
    p[1] = value;
    struct Item item = {0};
    struct Item *record = &item;
    record->value = 11;
    unsigned char small = 0;
    unsigned char *byte = &small;
    *byte = 257;
    if (*p != 7 || p[1] != 9 || item.value != 11 || small != 1) return 7;
    if ((*p = 13) != 13) return 8;
    p[calls++] = 17;
    *p = answer();
    if (calls != 2 || p[1] != 17 || *p != 7) return 9;

    int *heap = malloc(sizeof(int));
    if (heap == NULL) return 10;
    free(heap);
    // 判空不解引用：已失效的非空指针仍不是空指针。
    if (heap == NULL) return 11;
    return 0;
}
