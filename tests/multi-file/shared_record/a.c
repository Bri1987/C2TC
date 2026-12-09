struct Shared { int *value; unsigned count; };
int read_shared(const struct Shared *item);

int main(void) {
    int value = 11;
    struct Shared item = {&value, 3};
    return read_shared(&item) != 14;
}
