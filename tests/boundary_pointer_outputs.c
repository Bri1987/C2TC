#include <stdlib.h>

static unsigned char **select_output(unsigned char **slot, int *calls) {
    ++*calls;
    return slot;
}

static unsigned char *expired_tail(void) {
    unsigned char text[] = "7x";
    unsigned char *end = NULL;
    strtol((const char *)text, (char **)&end, 10);
    return end;
}

int main(int argc, char **argv) {
    unsigned char text[] = "17x";
    unsigned char *end = NULL;
    int calls = 0;
    if (strtol((const char *)text,
               (char **)select_output(&end, &calls), 10) != 17 || calls != 1)
        return 1;
    if (end != text + 2 || *end != 'x') return 2;
    *end = 'y';
    if (text[2] != 'y') return 3;

    unsigned char *slots[2] = {NULL, NULL};
    int index = 0;
    strtol((const char *)text, (char **)&slots[index++], 10);
    if (index != 1 || slots[0] != end || slots[1] != NULL) return 4;

    struct Output { signed char *end; } output = {NULL};
    if (strtoll((const char *)text, (char **)&output.end, 10) != 17 ||
        *output.end != 'y') return 5;
    char *plain = NULL;
    strtol((const char *)text, &plain, 10);
    if (*plain != 'y') return 6;
    if (strtol((const char *)text, (char **)(unsigned char **)NULL, 10) != 17)
        return 7;
    strtol((const char *)(text + 2), (char **)&end, 10);
    if (end != text + 2) return 8; /* no conversion still returns the input */

    if (argc > 1 && argv[1][0] == 'o') return end[2];
    if (argc > 1 && argv[1][0] == 'd') return *expired_tail();
    return 0;
}
