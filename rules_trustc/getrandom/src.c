#include <sys/random.h>

ssize_t f1(void *buffer, size_t count, unsigned int flags) {
    return getrandom(buffer, count, flags);
}
