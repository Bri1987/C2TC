static int *escape(void) {
    int matrix[2][3] = {{1, 2, 3}, {4, 5, 6}};
    return matrix[1];
}
int main(void) { int *p = escape(); return p[1]; }
