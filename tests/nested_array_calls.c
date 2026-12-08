#include <stdarg.h>
static int update(int (*rows)[3]) { return rows[1][2] += 10; }
static int variadic(int count, ...) {
    va_list ap;
    va_start(ap, count);
    int (*rows)[3] = va_arg(ap, int (*)[3]);
    int (*whole)[2][3] = va_arg(ap, int (*)[2][3]);
    rows[0][1] += 20;
    int value = (*whole)[1][2];
    va_end(ap);
    return value;
}
int main(void) {
    int matrix[2][3] = {{1, 2, 3}, {4, 5, 6}};
    int (*fn)(int (*)[3]) = update;
    if (fn(matrix) != 16 || matrix[1][2] != 16) return 1;
    if (variadic(2, matrix, &matrix) != 16 || matrix[0][1] != 22) return 2;
    return 0;
}
