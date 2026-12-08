static int read(int index) {
    int values[2] = {1, 2};
    if (values[index]) return 1;
    return 0;
}
int main(void) { return read(2); }
