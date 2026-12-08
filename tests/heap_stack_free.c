#include <stdlib.h>
int main(void) {
    int value = 7;
    free(&value);
    return 0;
}
