#include <string.h>

static int calls;

static int direct(char *text, const char *other) {
    return strlen(text) == 3 && strcmp(text, other) < 0 && strcmp(text, text) == 0;
}

static int effect(const char *text, const char *other) {
    return strcmp(text, (++calls, other)) < 0;
}

static int boxed(const char *text) {
    const char **slot = &text;
    return strlen(text) == 3 && *slot == text;
}

static size_t native_array(int cut) {
    char buffer[16] = "abc";
    if (cut) buffer[1] = '\0';
    return strlen((buffer));
}

static size_t const_array(void) {
    const char buffer[4] = "a\0b";
    return strlen(buffer);
}

static size_t array_with_alias(void) {
    char shared[4] = "abc";
    size_t before = strlen(shared);
    char *alias = shared;
    alias[1] = '\0';
    return before + strlen(shared);
}

static char *count_use(char *text) {
    ++calls;
    return text;
}

static size_t array_with_effect(void) {
    char staged[4] = "abc";
    return strlen(count_use(staged));
}

static int observe(int value) {
    ++calls;
    return value;
}

static int writable_arrays(void) {
    unsigned char write_dst[5] = {3, 2, 9, 9, 9};
    const signed char source[5] = {-1, 2, -2, 0, 0};
    memset(write_dst, observe(write_dst[0]), observe(write_dst[1]));
    if (write_dst[0] != 3 || write_dst[1] != 3 || write_dst[2] != 9 ||
        memcmp(write_dst, write_dst, sizeof write_dst) != 0) return 0;
    (void)memmove(write_dst, source, observe(write_dst[1]));
    char copy[5] = {0};
    memcpy(copy, source, sizeof copy);
    return write_dst[0] == 255 && write_dst[2] == 254 && write_dst[3] == 9 &&
           memcmp(write_dst, source, 3) == 0 && memcmp(copy, source, sizeof copy) == 0;
}

static int overlap_and_result(void) {
    char overlap[5] = "abcd";
    memmove(overlap + 1, overlap, 3);
    char identical[3] = "hi";
    memmove(identical, identical, sizeof identical);
    char returned[3] = "xy";
    char *same = memset(returned, 'a', 1);
    same[1] = 'z';
    return overlap[1] == 'a' && overlap[3] == 'c' && identical[1] == 'i' &&
           returned[0] == 'a' && returned[1] == 'z';
}

static int storage_dependency(void) {
    char chain_a[4] = "abc", chain_b[4] = "xyz", chain_c[4] = "123";
    memmove(chain_a, chain_b, 2);
    memmove(chain_b, chain_c, 2);
    char *alias = chain_a;
    return alias[0] == 'x' && chain_b[0] == '1' && chain_c[0] == '1';
}

int main(void) {
    char text[] = "abc";
    if (!direct(text, "xyz")) return 1;
    if (!effect(text, "xyz") || calls != 1) return 2;
    if (!boxed(text)) return 3;
    size_t (*length)(const char *) = strlen;
    if (length(text) != 3 || strlen("a\0b") != 1) return 4;
    if (native_array(0) != 3 || native_array(1) != 1 || const_array() != 1) return 5;
    if (array_with_alias() != 4 || array_with_effect() != 3 || calls != 2) return 6;
    if (!writable_arrays() || calls != 5) return 7;
    if (!overlap_and_result() || !storage_dependency()) return 8;
    return 0;
}
