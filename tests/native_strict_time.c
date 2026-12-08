#define _POSIX_C_SOURCE 200809L
#include <sys/time.h>

int main(void) {
    struct timeval tv;
    return gettimeofday(&tv, (void *)0) != 0 ||
           tv.tv_usec < 0 || tv.tv_usec >= 1000000;
}
