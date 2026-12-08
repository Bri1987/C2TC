#include <stdlib.h>
#include <stdio.h>

int conditional_slots(const char *, char **, char **, int);
int conditional_owned(char **, char **, int);
int conditional_open(int, FILE **);
FILE *boundary_open(int);
int cursor_step(const int *, int, const int **, const int **, int);
void cursor_write(int *, int, int **);
void cursor_mix(const int *, int, const int **, const int **);
void text_cursor(const char *, const char **, int);
int condition_matrix(const char *, char **, char **, char **, char **, char **, char **, int);

struct Cursors { int values[8]; const int *cursor; };

int main(int argc, char **argv) {
    int values[8] = {1, 2, 3, 4, 5, 6, 7, 8};
    const int *a = values, *b = values + 1;
    /* Target-only invalid inputs; the native helper never receives them. */
    if (argc > 1) {
        switch (argv[1][0]) {
        case 'r': { int other = 1; a = &other; return cursor_step(values, 8, &a, NULL, 0); }
        case 'b': a = values + 6; return cursor_step(values, 4, &a, NULL, 0);
        case 'o': a = values + 9; return cursor_step(values, 8, &a, NULL, 0);
        case 'm': a = (const int *)((char *)values + 1); return cursor_step(values, 8, &a, NULL, 0);
        case 'd': { int *dead = malloc(sizeof(int)); a = dead; free(dead); return cursor_step(values, 8, &a, NULL, 0); }
        }
        return 50;
    }
    char text[] = "abcd";
    char *first = text, *second = text;
    if (conditional_slots(text, &first, &second, 2) != 2 || first != text || second != text) return 1;
    if (conditional_slots(text, &first, &second, 0) != 0 || first != text + 1 || second != text) return 2;
    if (conditional_slots(text, &first, &second, 1) != 1 || first != text + 1 || second != text + 2) return 3;
    if (conditional_slots(text, &first, &first, 1) != 1 || first != text + 2) return 4;
    if (conditional_slots(text, &first, &first, 0) != 0 || first != text + 1) return 5;
    if (conditional_slots(text, &first, &first, 2) != 2 || first != text + 1) return 6;
    if (conditional_slots(text, NULL, &first, 1) != 1 || first != text + 2) return 7;
    if (conditional_slots(text, &first, NULL, 0) != 0 || first != text + 1) return 8;
    int index = 0;
    char *slots[2] = {text, text};
    if (conditional_slots(text, &slots[index++], &slots[1], 1) != 1 || index != 1 ||
        slots[0] != text || slots[1] != text + 2) return 9;
    char *owned = malloc(2), *previous = owned;
    if (!owned) return 10;
    owned[0] = 'p'; owned[1] = 0;
    if (conditional_owned(&owned, &owned, -1) != -1 || owned != previous || *owned != 'p') return 11;
    if (conditional_owned(&owned, &owned, 0) != 0 || !owned || *owned != 'x') return 12;
    free(previous); free(owned);
    owned = NULL;
    if (conditional_owned(NULL, &owned, 0) != 0 || !owned || *owned != 'y') return 13;
    free(owned);
    FILE *file = boundary_open(1), *old_file = file;
    if (!file) return 14;
    if (conditional_open(-1, &file) != -1 || file != old_file) return 15;
    if (conditional_open(0, &file) != 0 || !file || file == old_file) return 16;
    if (fclose(old_file) || fclose(file)) return 17;
    if (conditional_open(0, NULL) != -1) return 18;
    if (cursor_step(values, 8, &a, &b, -1) != -1 || a != values || b != values + 1) return 19;
    if (cursor_step(values, 8, &a, &b, 0) != 0 || a != values + 1 || b != values + 3) return 20;
    if (cursor_step(values, 8, &a, &a, 0) != 0 || a != values + 4) return 21;
    a = values + 5;
    if (cursor_step(values, 8, &a, &a, 0) != 0 || a != values + 8) return 22;
    a = NULL;
    if (cursor_step(values, 8, &a, &a, 0) != 0 || a != values + 1) return 23;
    if (cursor_step(values, 8, NULL, &a, 0) != 0 || a != values + 3) return 24;
    struct Cursors row = {{1, 2, 3, 4, 5, 6, 7, 8}, NULL};
    row.cursor = row.values;
    if (cursor_step(row.values, 8, &row.cursor, &row.cursor, 0) != 0 ||
        row.cursor != row.values + 3 || *row.cursor != 4) return 25;
    int *writable = values + 1;
    cursor_write(values, 8, &writable);
    if (values[1] != 12 || writable != values + 2) return 26;
    a = values;
    cursor_mix(values, 8, &a, &a);
    if (a != values + 1) return 27;
    b = NULL;
    cursor_mix(values, 8, &b, &a);
    if (a != values + 2 || b != a) return 28;
    a = values + 2; b = NULL;
    if (cursor_step(values + 2, 6, &a, &b, 0) != 0 || a != values + 3 || b != values + 2) return 29;
    const char *cursor = text + 1;
    text_cursor(text, &cursor, 0);
    if (cursor != text + 2 || *cursor != 'c') return 30;
    cursor = NULL;
    text_cursor(text, &cursor, 1);
    if (cursor != text) return 31;
    char letters[] = "abcdef";
    for (int status = -1; status <= 1; ++status) {
        char *results[6] = {text, text, text, text, text, text};
        if (condition_matrix(letters, &results[0], &results[1], &results[2],
                             &results[3], &results[4], &results[5], status) != status) return 32;
        int writes[6] = {status == 0, status != 0, status < 0, status <= 0, status > 0, status >= 0};
        for (int i = 0; i < 6; ++i)
            if (results[i] != (writes[i] ? letters + i : text)) return 33;
        first = text;
        if (condition_matrix(letters, &first, &first, &first, &first, &first, &first, status) != status ||
            first != letters + (status < 0 ? 3 : 5)) return 34;
    }
    return 0;
}
