#include <stdio.h>

/* Regression probe: the format argument borrow must end before the next write. */
int main(void) {
    char buffer[8] = {0};
    printf("%s", buffer);
    buffer[0] = 1;
    return buffer[0] != 1;
}
