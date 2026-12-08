static int read(int index) {
    int values[2] = {1, 2};
    return values[index];
}
int main(void) { return read(-1); }
