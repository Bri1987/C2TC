#include <stdlib.h>
#include <string.h>
int main(void) {
    typedef struct { char lead; struct { int x, y; } point; int values[2]; } Local;
    Local source = {1, {2, 3}, {4, 5}};
    Local *p = malloc(sizeof(Local) * 2);
    if (!p) return 1;
    memcpy(p, &source, sizeof(source));
    p[1] = source;
    int *y = &p[1].point.y;
    *y = 30;
    p[1].values[1] = 50;
    if (p[0].point.y != 3 || p[1].point.y != 30 || p[1].values[1] != 50) return 2;
    Local copy = p[1];
    free(p);
    return copy.point.y != 30 || copy.values[1] != 50;
}
