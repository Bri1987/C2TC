#define _GNU_SOURCE
#include <errno.h>
#include <stdio.h>
#include <sys/time.h>
#include <time.h>

int main(void) {
    struct tm date = {0};
    date.tm_year = 124;
    size_t (*format_time)(char *, size_t, const char *, const struct tm *) = strftime;
    for (size_t capacity = 0; capacity <= 8; ++capacity) {
        char output[8] = {'!', '!', '!', '!', '!', '!', '!', '!'};
        size_t count = format_time(output, capacity, "ab%Y", &date);
        printf("%zu:%zu", capacity, count);
        for (int i = 0; i < 8; ++i) printf(":%02x", (unsigned char)output[i]);
        printf("\n");
    }
    struct timeval tv = {0}, copy = tv;
    struct timespec ts = {0}, other = ts;
    copy.tv_usec = 23;
    other.tv_nsec = 45;
    if (tv.tv_usec != 0 || ts.tv_nsec != 0) return 1;
    errno = 0;
    int result = utimes("/proc/self/c2tc-time-missing", NULL);
    if (result != -1 || errno != ENOENT) return 2;
    printf("values:%ld:%ld;null-times:%d\n", (long)copy.tv_usec, (long)other.tv_nsec, result);
    return 0;
}
