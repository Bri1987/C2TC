#include <errno.h>
#include <stddef.h>
#include <sys/random.h>

int main(void) {
    unsigned char bytes[] = {31, 0, 0, 63};
    errno = EDOM;
    if (getrandom(bytes + 1, 2, 0) != 2 ||
        bytes[0] != 31 || bytes[3] != 63 || errno != EDOM)
        return 1;
    if (getrandom(NULL, 0, ~0u) != -1 || errno != EINVAL)
        return 2;
    errno = EDOM;
    if (getrandom(bytes + 1, 0, 0) != 0 || errno != EDOM)
        return 3;
    return 0;
}
