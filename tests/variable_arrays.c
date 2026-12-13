#include <stddef.h>
#include <string.h>

static int element_at(const int *p, int index) { return p[index]; }

typedef void (*Callback)(int *);
static void bump(int *p) { ++*p; }

int main(int argc, char **argv) {
    (void)argv;
    int n = 3;
    int direct[n++];
    direct[2] = 19;
    if (n != 4 || sizeof direct != 3 * sizeof(int) || direct[2] != 19)
        return 1;
    size_t width = 4;
    int managed[width];
    managed[3] = 29;
    width = 1;
    if (sizeof(managed) != 4 * sizeof(int) || element_at(managed, 3) != 29)
        return 2;
    for (int i = 1; i < n; ++i) {
        int row[i];
        row[i - 1] = i;
        if (sizeof row != (size_t)i * sizeof(int) || row[i - 1] != i)
            return 3;
    }
    char bytes[n];
    memset(&bytes, 7, sizeof bytes);
    if (bytes[0] != 7 || bytes[n - 1] != 7) return 4;
    int values[n];
    int (*rowptr)[n] = &values;
    rowptr[0][n - 1] = 13;
    if (values[n - 1] != 13) return 5;
    int *pointers[n];
    Callback callbacks[n];
    pointers[1] = &values[n - 1];
    callbacks[1] = bump;
    callbacks[1](pointers[1]);
    if (values[n - 1] != 14 || sizeof pointers != (size_t)n * sizeof(int *))
        return 6;
    if (argc > 3) {
        unsigned __int128 too_wide = (unsigned __int128)(size_t)-1 + 1;
        int invalid[too_wide];
        return (int)sizeof invalid;
    }
    if (argc > 1) {
        int bound = argc == 2 ? 0 : -1;
        int invalid[bound];
        return (int)sizeof invalid;
    }
    return 0;
}
