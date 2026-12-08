#include <stddef.h>
#define NULL_CHAR ((char *)0)
static char *table[][2] = {{NULL_CHAR, (char*)0}, {((char*)0), NULL}};
int main(void) {
    return table[0][0] != NULL || table[0][1] != NULL ||
           table[1][0] != NULL || table[1][1] != NULL;
}
