#include <stdlib.h>
#include <string.h>
int main(void) {
    int (*rows)[3] = calloc(2, sizeof(*rows));
    if (!rows) return 1;
    rows[0][1] = 12;
    rows[1][2] = 23;
    int *last = rows[1];
    if (last[2] != 23 || rows[1][0] != 0 || rows[0][1] != 12) return 2;
    if ((rows + 2) - rows != 2) return 3;
    int source[2][3] = {{1, 2, 3}, {4, 5, 6}};
    memcpy(rows, source, sizeof(source));
    if (last[0] != 4 || rows[0][2] != 3) return 4;
    /* 局部行 Ptr 擦除保持步长；显式改形状的临时仍完整执行原转换。 */
    void *explicit_rows = (void *)rows;
    int (*same_rows)[3] = explicit_rows;
    if (same_rows[1][2] != 6 || (same_rows + 1) - rows != 1) return 13;
    void *reshaped_bytes = (void *)(int (*)[2])rows;
    int (*two_columns)[2] = reshaped_bytes;
    if (two_columns[2][1] != 6) return 14;
    int (*pairs)[2] = (int (*)[2])rows;
    if (pairs[2][1] != 6) return 8;
    pairs[1][0] = 30;
    if (rows[0][2] != 30) return 9;
    void *row_bytes = rows;
    int (*erased_pairs)[2] = row_bytes;
    erased_pairs[2][0] = 50;
    if (rows[1][1] != 50) return 10;
    void *erased = &source;
    int (*whole)[2][3] = erased;
    (*whole)[1][2] = 60;
    if (source[1][2] != 60) return 5;
    int (*reshaped)[3][2] = (int (*)[3][2])whole;
    if ((*reshaped)[2][1] != 60) return 11;
    (*reshaped)[1][0] = 30;
    if (source[0][2] != 30) return 12;
    unsigned char *bytes = malloc(sizeof(source));
    if (!bytes) return 6;
    memcpy(bytes, &source, sizeof(source));
    int (*copy)[2][3] = (int (*)[2][3])bytes;
    (*copy)[0][1] = 20;
    memcpy(source, bytes, sizeof(source));
    if (source[0][1] != 20 || source[1][2] != 60) return 7;
    free(bytes);
    free(rows);
    return 0;
}
