int shared_update(void *erased);
int main(void) {
    int x = 3, y = 5;
    int *refs[2][2] = {{&x, &y}, {&y, &x}};
    return shared_update(refs) != 5 || x != 5 || *refs[1][1] != 5;
}
