#include <stdlib.h>
#include <stdio.h>

char *boundary_reverse(char *);
char *boundary_grow(char *, int);
char *boundary_fill(char *);
int boundary_read(char *);
const char *boundary_find(const char *);
int *boundary_optional(int *, int);
const int *boundary_buffer(const int *, int, int);
int *boundary_array(int *);
int boundary_same_root(char *, char **);
unsigned char *boundary_unsigned(unsigned char *);
const signed char *boundary_copy(int);
FILE *boundary_open(int);
int boundary_open_slots(FILE **, FILE **);

void boundary_pair(int *, int *);
int boundary_pair_read(const int *, int *);

struct View { char text[8]; char *tail; int *keep; };

static char *expired(void) {
    char text[] = "abcd";
    return boundary_reverse(text);
}

int main(int argc, char **argv) {
    int values[] = {2, 4, 6, 8};
    char text[8] = "abc";
    /* Invalid contracts/inputs are run only through the checked target. */
    if (argc > 1) {
        switch (argv[1][0]) {
        case 'b': return boundary_buffer(values, 2, 1) != 0;
        case 'm': return boundary_buffer(values, 2, 2) != 0;
        case 'a': return boundary_buffer(values, 2, 3) != 0;
        case 'u': { char bad[3] = {'a', 'b', 'c'}; return boundary_read(bad); }
        case 's': return boundary_grow(text, 2) != 0;
        case 'l': return boundary_grow(text, -1) != 0;
        case 'c': return boundary_grow(text, 9) != 0;
        case 'n': return boundary_reverse(NULL) != 0;
        case 'd': return *expired();
        }
        return 50;
    }
    if (boundary_reverse(text) != text + 1 || text[0] != 'c' || text[2] != 'a') return 1;
    if (boundary_grow(text, 8) != text + 3 || text[3] != '!' || text[4] != 0) return 2;
    char *(*fill)(char *) = boundary_fill;
    if (fill != &boundary_fill || fill(text) != text + 2 || text[0] != 'o' || text[1] != 'k') return 3;
    if (boundary_read(text) != 2 || boundary_find("abcd")[0] != 'c') return 4;
    const char *alias = boundary_find(text);
    if (alias != text + 2) return 5;
    text[2] = '!';
    if (*alias != '!') return 6;
    int scalar = 7;
    if (boundary_optional(NULL, 0) != NULL || boundary_optional(NULL, 1) != NULL) return 7;
    if (boundary_optional(&scalar, 0) != &scalar || scalar != 8) return 8;
    if (boundary_optional(&scalar, 1) != &scalar + 1 || scalar != 9) return 9;
    if (boundary_buffer(values, 3, 0) != values + 3) return 10;
    if (boundary_array(values) != values + 1 || values[2] != 16) return 11;
    struct View view = {"abcd", NULL, &scalar};
    if (boundary_same_root(view.text, &view.tail) != 4 ||
        view.text[0] != 'A' || view.tail != view.text + 2 ||
        *view.tail != 'c' || *view.keep != 9) return 12;
    view.tail[0] = 'C';
    if (view.text[2] != 'C') return 13;
    view.text[0] = 0;
    if (boundary_same_root(view.text, &view.tail) != 0 || view.tail != NULL) return 16;
    unsigned char bytes[] = {'a', 'b', 0};
    if (boundary_unsigned(bytes) != bytes + 1 || bytes[0] != 'A') return 14;
    const signed char *copied = boundary_copy(1);
    if (!copied || copied[0] != 'z' || copied[1] != 0 || boundary_copy(0) != NULL) return 15;
    FILE *file = boundary_open(1);
    if (!file || boundary_open(0) != NULL) return 17;
    if (fputc('x', file) != 'x' || fclose(file) != 0) return 18;
    if (boundary_open_slots(&file, &file) != 1 || !file) return 19;
    if (fputc('y', file) != 'y' || fclose(file) != 0) return 20;
    int pair[2] = { 4, 8 };
    boundary_pair(&pair[0], &pair[1]);
    if (pair[0] != 5 || pair[1] != 10) return 21;
    boundary_pair(&pair[0], &pair[0]);
    if (pair[0] != 8) return 22;
    if (boundary_pair_read(&pair[0], &pair[0]) != 8 || pair[0] != 9) return 23;
    return 0;
}
