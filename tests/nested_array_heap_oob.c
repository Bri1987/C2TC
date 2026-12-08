#include <stdlib.h>
int main(void) {
    int (*rows)[3] = calloc(2, sizeof(*rows));
    return rows[2][0];
}
