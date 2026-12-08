int add(int a, int b);
int add(int x, int y) {
    const int total = x + y;
    return total;
}
int main(void) {
    int value = add(19, 23);
    return value - 42;
}
