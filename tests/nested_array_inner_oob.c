int main(void) {
    int matrix[2][3] = {{1, 2, 3}, {4, 5, 6}};
    int *p = matrix[0];
    return p[3];
}
