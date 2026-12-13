#include <stddef.h>

static int global_value = 17;
static int *global_pointer = &global_value;
struct ErasedDefaults {
    void *plain;
    const void *read_only;
    volatile void *watched;
    const volatile void *fixed;
};
static struct ErasedDefaults defaulted;
static void *choose(void *first, void *second, int which) {
    return which ? second : first;
}
static int *restore(void *value) {
    return value;
}
static void *load_slot(void *slot) {
    void *value = *(void **)slot;
    return value;
}
static int *once(int *value, int *calls) {
    ++*calls;
    return value;
}
int main(void) {
    int x = 3, y = 9;
    int *p = &x;
    void *erased = p;
    void *copy = erased;
    int *back = copy;
    *back += 2;
    if (x != 5 || erased != copy || copy != p) return 1;
    const void *qualified = erased;
    const int *read_only = (const int *)qualified;
    if (*read_only != 5) return 2;
    void *empty = (void *)0;
    int *null_value = empty;
    void *null_copy = null_value;
    if (empty || null_value || null_copy || empty != null_copy) return 3;
    int **slot = (int **)(void *)&p;
    *slot = &y;
    if (*p != 9 || *back != 5) return 4;
    for (int i = 0; i < 4; ++i) {
        void *selected = choose(&x, &y, i % 2);
        int *active = restore(selected);
        *active += 1;
    }
    if (x != 7 || y != 11) return 5;
    int calls = 0;
    unsigned char *byte = (unsigned char *)once(&x, &calls);
    (void)byte;
    (void)(void *)once(&x, &calls);
    if (calls != 2) return 6;
    _Bool present = (_Bool)back;
    _Bool absent = (_Bool)empty;
    if (!present || absent) return 7;
    size_t count = 8;
    unsigned long *count_alias = (unsigned long *)&count;
    if (*count_alias != 8) return 8;
    unsigned long *implicit_alias = &count;
    *implicit_alias += 1;
    if (count != 9) return 9;
    /* 未取址的局部 Ptr 可借用擦除；AnyPtr 仍独立持有弱别名。 */
    int *plain = &x;
    void *plain_erased = (void *)plain;
    int *plain_back = plain_erased;
    *plain_back += 1;
    if (*plain != 8 || x != 8) return 10;
    plain = NULL;
    int *independent = plain_erased;
    if (plain || *independent != 8) return 11;
    /* 全局及 volatile 句柄继续按值交接。 */
    void *global_erased = global_pointer;
    int *global_back = global_erased;
    int *volatile watched = independent;
    void *watched_erased = watched;
    int *watched_back = watched_erased;
    if (*global_back != 17 || *watched_back != 8) return 12;
    struct ErasedDefaults zero = {0};
    const void *slots[2] = {NULL, qualified};
    if (zero.plain || zero.read_only || zero.watched || zero.fixed ||
        defaulted.plain || defaulted.read_only || defaulted.watched || defaulted.fixed ||
        slots[0] || slots[1] != erased) return 13;
    void *stored = NULL;
    void **out = &stored;
    *out = &x;
    int *first = stored;
    *out = &y;
    int *second = stored;
    if (first != &x || second != &y || *first != 8 || *second != 11) return 14;
    if (load_slot(&stored) != &y) return 15;
    unsigned char payload[] = {2, 4, 6};
    void *raw = payload;
    void *end = sizeof(payload) + raw;
    if (!(raw < end) || raw >= end || !(raw + 1 < end - 1)) return 18;
    if (*(unsigned char *)(raw + 1) != 4 ||
        *(unsigned char *)(end - 1) != 6 ||
        (void *)((unsigned char *)payload + 3) != end)
        return 16;
    struct ErasedDefaults field = { .plain = raw };
    unsigned char *middle = &field.plain[1];
    if (*middle != 4 || &field.plain[2] != raw + 2) return 19;
    unsigned int word = 0;
    unsigned char *shifted = (void *)&word + 1;
    *shifted = 23;
    if (((unsigned char *)&word)[1] != 23)
        return 17;
    return 0;
}
