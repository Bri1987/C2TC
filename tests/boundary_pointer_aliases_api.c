#include <stdlib.h>
#include <stdint.h>
#include <string.h>
#include <stdio.h>

int output_slots(const char *text, char **a, char **b, char **c) {
    int mask = (!a) + 2 * (!b) + 4 * (!c) +
               8 * (a && a == b) + 16 * (b && b == c);
    /* Reverse writes expose per-argument temporaries and commit-order bugs. */
    if (c) *c = (char *)text + 3;
    if (b) *b = (char *)text + 2;
    if (a) *a = (char *)text + 1;
    return mask;
}

int owned_slots(char **a, char **b) {
    *a = malloc(2);
    if (*a) { (*a)[0] = 'x'; (*a)[1] = 0; }
    if (a == b) return 1;
    *b = malloc(2);
    if (*b) { (*b)[0] = 'y'; (*b)[1] = 0; }
    return 0;
}

void incompatible_slots(char **a, char **b) {
    *a = malloc(1);
    *b = "";
}

char *boundary_reverse(char *text) {
    size_t n = strlen(text);
    for (size_t i = 0; i < n / 2; ++i) {
        char value = text[i]; text[i] = text[n - 1 - i]; text[n - 1 - i] = value;
    }
    return text + (n != 0);
}

char *boundary_grow(char *text, int capacity) {
    size_t n = strlen(text);
    if (n + 1 < (size_t)capacity) { text[n] = '!'; text[n + 1] = 0; }
    return text + n;
}

char *boundary_fill(char *text) { text[0] = 'o'; text[1] = 'k'; text[2] = 0; return text + 2; }
int boundary_read(char *text) { return (int)strlen(text); }
const char *boundary_find(const char *text) { return text + 2; }

int *boundary_optional(int *value, int at_end) {
    if (!value) return NULL;
    ++*value;
    return value + (at_end != 0);
}

const int *boundary_buffer(const int *values, int count, int mode) {
    static int other;
    /* Malformed results are never dereferenced, including in the helper. */
    if (mode == 1) return (const int *)((uintptr_t)values + (count + 1) * sizeof(int));
    if (mode == 2) return (const int *)((uintptr_t)values + 1);
    if (mode == 3) return &other;
    return values + count;
}

int *boundary_array(int *values) { values[2] += 10; return values + 1; }
int boundary_same_root(char *text, char **end) {
    int length = (int)strlen(text);
    text[0] = 'A';
    *end = length > 2 ? text + 2 : NULL;
    return length;
}
unsigned char *boundary_unsigned(unsigned char *text) { text[0] = 'A'; return text + 1; }
const signed char *boundary_copy(int present) { static const signed char text[] = "z"; return present ? text : NULL; }
FILE *boundary_open(int present) { return present ? tmpfile() : NULL; }
int boundary_open_slots(FILE **a, FILE **b) {
    *a = tmpfile();
    if (a == b) return 1;
    *b = tmpfile();
    return 0;
}

int conditional_slots(const char *text, char **a, char **b, int mode) {
    if (mode == 1 && b) *b = (char *)text + 2;
    if (mode == 0 && a) *a = (char *)text + 1;
    return mode;
}
int conditional_owned(char **a, char **b, int mode) {
    if (mode < 0) return mode;
    if (a) { *a = malloc(2); if (*a) { (*a)[0] = 'x'; (*a)[1] = 0; } }
    if (b && b != a) { *b = malloc(2); if (*b) { (*b)[0] = 'y'; (*b)[1] = 0; } }
    return 0;
}
int conditional_open(int mode, FILE **out) {
    if (mode < 0 || !out) return -1;
    *out = tmpfile();
    return 0;
}
int cursor_step(const int *base, int count, const int **a, const int **b, int mode) {
    (void)count;
    if (mode < 0) return mode;
    if (b) *b = *b ? *b + 2 : base;
    if (a) *a = *a ? *a + 1 : base;
    return mode;
}
void cursor_write(int *base, int count, int **cursor) {
    (void)base; (void)count;
    **cursor += 10;
    ++*cursor;
}
void cursor_mix(const int *base, int count, const int **out, const int **cursor) {
    (void)base; (void)count;
    ++*cursor;
    *out = *cursor;
}
void text_cursor(const char *text, const char **cursor, int reset) {
    if (reset) *cursor = text;
    else ++*cursor;
}
int condition_matrix(const char *text, char **eq, char **ne, char **lt,
                     char **le, char **gt, char **ge, int status) {
    if (status == 0) *eq = (char *)text;
    if (status != 0) *ne = (char *)text + 1;
    if (status < 0) *lt = (char *)text + 2;
    if (status <= 0) *le = (char *)text + 3;
    if (status > 0) *gt = (char *)text + 4;
    if (status >= 0) *ge = (char *)text + 5;
    return status;
}

void boundary_pair(int *a, int *b) { *a += 1; *b += 2; }
int boundary_pair_read(const int *a, int *b) { int before = *a; ++*b; return before; }
