static int *escape(void) {
    int value = 7;
    return &value;
}
int main(void) {
    int *pointer = escape();
    return *pointer;
}
