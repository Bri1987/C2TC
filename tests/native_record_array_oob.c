struct Pair { int x, y; };
static int read(int index) {
    struct Pair values[2] = {{1, 2}, {3, 4}};
#ifdef RECORD_ASSIGNMENT
    struct Pair next = {5, 6};
#endif
    goto use;
use:
#ifdef RECORD_ASSIGNMENT
    values[index] = next;
    return 0;
#else
    return values[index].x;
#endif
}
int main(void) { return read(2); }
