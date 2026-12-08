#include <stdio.h>
#include <stdlib.h>
int main(void) {
    int (*format)(char *, size_t, const char *, ...) = snprintf;
    char output[16];
    char *word = malloc(4);
    word[0] = 'o'; word[1] = 'k'; word[2] = 0;
    free(word);
    return format(output, sizeof output, "%s", word);
}
