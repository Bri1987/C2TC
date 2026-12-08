static int *escape(void) {
    int value = 1;
    return &value;
}
int main(void) {
    int *pointer = escape();
    return ++*pointer;
}
