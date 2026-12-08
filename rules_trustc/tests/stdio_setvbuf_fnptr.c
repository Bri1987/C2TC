#include <stdio.h>

/* Current converter regression: the Unsafe rule address must retain Unsafe. */
int main(void) {
    FILE *stream = fopen("stdio-fnptr.tmp", "w+");
    if (!stream) return 1;
    int (*configure)(FILE *, char *, int, size_t) = setvbuf;
    int result = configure(stream, NULL, _IOFBF, 8192);
    return fclose(stream) || result;
}
