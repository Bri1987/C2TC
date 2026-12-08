#include <stdlib.h>
#include <string.h>

static void (*get_release(void))(void *) { return &free; }

int main(void) {
    void *(*allocate)(size_t) = &malloc;
    void *(*zeroed)(size_t, size_t) = calloc;
    void *(*resize)(void *, size_t) = realloc;
    void (*release)(void *) = free;
    void (*same_release)(void *) = get_release();
    if (release != same_release) return 1;
    void *(*copy)(void *, const void *, size_t) = memcpy;
    void *(*fill)(void *, int, size_t) = memset;
    int (*check)(const void *, const void *, size_t) = memcmp;
    int *values = allocate(2 * sizeof(int));
    int *other = zeroed(2, sizeof(int));
    if (!values || !other || other[0] != 0) return 2;
    values[0] = 17;
    values[1] = 29;
    copy(other, values, 2 * sizeof(int));
    if (check(values, other, 2 * sizeof(int)) != 0 || other[1] != 29) return 3;
    values = resize(values, 3 * sizeof(int));
    if (!values || values[0] != 17 || values[1] != 29) return 4;
    release(values);
    same_release(other);
    char *(*duplicate)(const char *) = strdup;
    size_t (*length)(const char *) = strlen;
    char *text = duplicate("hello");
    if (!text || length(text) != 5) return 5;
    int direct_byte = 0x142;
    memset(text, direct_byte, 1);
    if (text[0] != 'B') return 6;
    fill(text, 0x141, 1);
    if (text[0] != 'A') return 7;
    release(text);
    release(NULL);
    return 0;
}
