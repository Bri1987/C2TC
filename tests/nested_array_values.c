static int sum(int rows[][3], int count) {
    int total = 0;
    for (int i = 0; i < count; ++i)
        for (int j = 0; j < 3; ++j) total += rows[i][j];
    return total;
}
static int (*next(int (*rows)[3]))[3] { return rows + 1; }
int main(void) {
    int matrix[2][3] = {{1, 2}, {3, 4, 5}};
    int (*rows)[3] = matrix;
    int (*whole)[2][3] = &matrix;
    if (sum(matrix, 2) != 15 || (*whole)[0][2] != 0) return 1;
    int *cell = matrix[1];
    cell[2] = 8;
    if (rows[1][2] != 8 || next(rows)[0][1] != 4) return 2;
    if (&matrix[1] - rows != 1 || &matrix[2] - rows != 2) return 3;
    if (&(*whole)[1] != rows + 1 || rows + 2 - rows != 2) return 4;
    int i = 0, j = 1;
    matrix[i++][j++] += 10;
    if (i != 1 || j != 2 || matrix[0][1] != 12) return 5;
    int cube[2][2][3] = {{{1}, {2, 3}}, {{4, 5, 6}, {7, 8, 9}}};
    int (*planes)[2][3] = cube;
    int (*line)[3] = planes[1];
    line[1][2] = 90;
    if (cube[1][1][2] != 90 || cube[0][0][2] != 0) return 6;
    if ((*planes)[1][1] != 3 || 1[rows][0] != 3) return 7;
    int x = 5, y = 6;
    int *refs[2][2] = {{&x, &y}, {&y, &x}};
    int **refrow = refs[1];
    *refrow[1] = 10;
    if (x != 10 || *refs[0][1] != 6) return 8;
    void *erased = refs;
    int *(*restored)[2] = erased;
    if (*restored[1][1] != 10) return 9;
    return 0;
}
