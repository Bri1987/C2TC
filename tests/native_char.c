#include <limits.h>
#include <stdlib.h>
#include <string.h>

typedef char Letter;
struct Text { char first; char bytes[3]; };
static char next(char value) { return value + 1; }

int main(int argc, char **argv) {
    Letter value = next('a');
    char high = (char)255;
    signed char signed_value = -1;
    unsigned char unsigned_value = 255;
    struct Text text = {'x', {'o', 'k', 0}};
    if (value != 'b' || signed_value != -1 || unsigned_value != 255) return 1;
    if ((high < 0) != (CHAR_MIN < 0) || (unsigned char)high != 255) return 2;
    if (!argv || !argv[0] || text.first != 'x') return 3;
    const char *literal = "\x80\xff";
    if (strlen(literal) != 2 || (unsigned char)literal[1] != 255) return 4;
    size_t (*length)(const char *) = strlen;
    if (length(text.bytes) != 2 || strcmp(text.bytes, "ok") != 0) return 5;
    char buffer[3] = {0};
    memcpy(buffer, literal, 3);
    if (memcmp(buffer, literal, 3) != 0 || strchr(text.bytes, 'k') != text.bytes + 1) return 6;
    signed char signed_copy[3] = {0};
    memcpy(signed_copy, buffer, 3);
    if ((unsigned char)signed_copy[0] != 128 || (unsigned char)signed_copy[1] != 255) return 7;
    char *copy = strdup("ok");
    if (!copy || strcmp(copy, text.bytes) != 0) return 8;
    if (argc == 2 && argv[1][0] == 'l') return 0;
    free(copy);
    if (argc == 2 && argv[1][0] == 'u') return copy[0];
    return 0;
}
