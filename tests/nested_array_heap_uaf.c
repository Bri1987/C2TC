#include <stdlib.h>
int main(void) {
    int (*rows)[3] = calloc(2, sizeof(*rows));
    int *p = rows[1];
    free(rows);
    return p[1];
}
