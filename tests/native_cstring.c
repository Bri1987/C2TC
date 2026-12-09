#define _GNU_SOURCE
#include <errno.h>
#include <string.h>
#include <strings.h>

static void clear_bytes(unsigned char *bytes, size_t count) {
    static void *(*const volatile clear)(void *, int, size_t) = &memset;
    clear(bytes, 0, count);
}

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
    char target[8] = "x";
    char bounded[2] = {'y', 'z'};
    if (strncat(target, bounded, 2) != target || strcmp(target, "xyz") != 0) return 13;
    errno = EBUSY;
    char *message = strerror(ENOENT);
    if (!message || !message[0] || errno != EBUSY) return 14;
    message = strerror(EINVAL);
    if (!message || !message[0]) return 15;
    unsigned char scratch[] = {2, 4, 8};
    clear_bytes(scratch, 2);
    if (scratch[0] || scratch[1] || scratch[2] != 8) return 19;
    char words[] = ";one,,,two;three";
    char parts[] = "a:b";
    char *saved;
    if (strtok_r(words, ";,", &saved) != words + 1 ||
        strcmp(words + 1, "one") != 0) return 20;
    if (strtok(parts, ":") != parts || strcmp(parts, "a") != 0) return 21;
    if (strtok_r(NULL, ";,", &saved) != words + 7 ||
        strcmp(words + 7, "two") != 0 || strtok(NULL, "") != parts + 2) return 22;
    if (strtok_r(NULL, ";", &saved) != words + 11 ||
        strtok_r(NULL, "", &saved) != NULL || strtok(NULL, ":") != NULL) return 23;
    return 0;
}
