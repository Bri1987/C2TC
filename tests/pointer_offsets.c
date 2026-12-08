#include <stddef.h>
#include <stdint.h>

int main(int argc, char **argv) {
    int values[3] = {3, 5, 7};
    unsigned long index = 1;
    if (*(values + index++) != 5 || index != 2) return 1;
    int *last = values + index;
    long delta = -1;
    if (*(last + delta) != 5 || *(last - index) != 3) return 2;
    __int128 wide = 1;
    if (*(values + wide) != 5 || *(last - wide) != 5) return 3;
    char scalar = 19;
    char *one_past = (((char *)&scalar)) + (size_t)1;
    if (one_past - (&scalar) != 1) return 4;
    if (argc > 1) {
        int *invalid = 0;
        if (argv[1][0] == 'u') {
            index = (unsigned long)PTRDIFF_MAX + 1;
            invalid = values + index;
        } else if (argv[1][0] == 'n') {
            delta = PTRDIFF_MIN;
            invalid = values - delta;
        } else if (argv[1][0] == 'h') {
            wide = (__int128)PTRDIFF_MAX + 1;
            invalid = values + wide;
        } else {
            wide = (__int128)PTRDIFF_MIN - 1;
            invalid = values + wide;
        }
        return *invalid;
    }
    return 0;
}
