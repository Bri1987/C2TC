#include <string.h>

size_t strnlen(const char *text, size_t limit) {
    size_t length = 0;
    while (length < limit && text[length] != '\0')
        ++length;
    return length;
}

int main(void) {
    char word[] = "word";
    size_t (*measure)(const char *, size_t) = strnlen;
    return measure(word, 2) != 2 || strnlen(word, sizeof(word)) != 4 ||
           strlen(word) != 4;
}
