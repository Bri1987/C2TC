static int *escape(void) {
    int values[2] = {1, 2};
    return values;
}
int main(void) {
    int *pointer = escape();
    return ++pointer[0];
}
