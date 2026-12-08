#define _GNU_SOURCE
#include <string.h>
#include <strings.h>

int main(void) {
    const char *text = "abacaba";
    char bytes[16] = {0};
    if (memcpy(bytes, text, 8) != bytes || strlen(bytes) != 7) return 1;
    if (memset(bytes + 1, 'x', 1) != bytes + 1 || bytes[1] != 'x') return 2;
    if (memcmp(bytes, text, 2) <= 0 || strncmp(text, "abacus", 4) != 0) return 3;
    if (memmove(bytes + 1, bytes, 5) != bytes + 1 || bytes[2] != 'x') return 4;
    if (strchr(text, 'c') != text + 3 || strrchr(text, 'a') != text + 6) return 5;
    if (memchr(text, 0, 8) != text + 7 || memrchr(text, 'a', 7) != text + 6) return 6;
    if (strcmp(text, "abacaba") != 0 || strcasecmp(text, "ABACABA") != 0) return 7;
    if (strcspn(text, "bc") != 1 || strspn(text, "ab") != 3) return 8;
    if (strstr(text, "aca") != text + 2 || strpbrk(text, "bc") != text + 1) return 9;
    size_t (*length)(const char *) = strlen;
    if (length != &strlen || length(text) != 7) return 10;
    void *(*move)(void *, const void *, size_t) = memmove;
    if (move != &memmove) return 11;
    char overlap[5] = "abc";
    if (move(overlap + 1, overlap, 3) != overlap + 1 ||
        overlap[0] != 'a' || overlap[1] != 'a' || overlap[3] != 'c') return 12;
    return 0;
}
