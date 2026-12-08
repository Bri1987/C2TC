#include <stdlib.h>
#include <string.h>
#include <strings.h>

struct Record { char text[16]; int *pointer; };
static int calls;
static char *once(char *pointer) { ++calls; return pointer; }

int main(int argc, char **argv) {
    char text[16] = "abc";
    char *(*append)(char *, const char *) = strcat;
    char *result = append(once(text), once("def"));
    if (result != text || calls != 2 || strcmp(text, "abcdef")) return 1;
    if (strcat(text + 2, "gh") != text + 2 || strcmp(text, "abcdefgh")) return 2;
    result[0] = 'A';
    if (text[0] != 'A' || strcat(text, "") != text) return 3;
    int value = 17;
    struct Record record = {"prefix", &value};
    if (strcat((char *)&record, "/tail") != (char *)&record ||
        strcmp(record.text, "prefix/tail") || *record.pointer != 17) return 4;
    char rows[2][8] = {"x", "ab"};
    strcat(rows[1], "cd");
    if (strcmp(rows[0], "x") || strcmp(rows[1], "abcd")) return 5;
    unsigned char *heap = malloc(8);
    if (!heap) return 6;
    strcpy((char *)heap, "123");
    if (strcat((char *)heap, "4567") != (char *)heap || strcmp((char *)heap, "1234567")) return 7;
    free(heap);
    char partial[3] = {'A', 'b', 'C'};
    char copy[6] = "yyyyy";
    if (strncpy(copy, partial, 3) != copy || memcmp(copy, "AbCyy", 5)) return 8;
    if (strncpy(copy, "x", 4) != copy || memcmp(copy, "x\0\0\0y", 5)) return 9;
    if (strncasecmp(partial, "aBcZ", 3) || strncasecmp(partial, "abd", 3) >= 0 ||
        strncasecmp("z", "a", 0)) return 10;
    if (argc > 1) {
        if (argv[1][0] == 'o') { char small[4] = "ab"; strcat(small, "cd"); }
        if (argv[1][0] == 's') { char missing[2] = {'a','b'}; strcat(text, missing); }
        if (argv[1][0] == 't') { char missing[2] = {'a','b'}; strcat(missing, ""); }
        if (argv[1][0] == 'u') strcat((char *)heap, "x");
        if (argv[1][0] == 'n') strcat(NULL, "x");
        return 90;
    }
    return 0;
}
