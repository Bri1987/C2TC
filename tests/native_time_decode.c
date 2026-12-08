#define _GNU_SOURCE
#include <errno.h>
#include <stdint.h>
#include <stdio.h>
#include <time.h>

static void show(time_t seconds, int local) {
    struct tm value = {0};
    errno = 0;
    struct tm *decoded = local ? localtime_r(&seconds, &value) : gmtime_r(&seconds, &value);
    if (!decoded) {
        printf("error=%d\n", errno);
        return;
    }
    printf("%d-%d-%d %d:%d:%d %d/%d dst=%d offset=%ld zone=%s\n",
        value.tm_year, value.tm_mon, value.tm_mday,
        value.tm_hour, value.tm_min, value.tm_sec,
        value.tm_wday, value.tm_yday, value.tm_isdst, value.tm_gmtoff, value.tm_zone);
}

int main(void) {
    time_t values[] = {0, -1, 951782400, 1719792000, 4102444800,
        -377705023201LL, -377705023202LL, 253402207200LL, 253402207201LL,
        INT64_MIN, INT64_MAX};
    for (unsigned i = 0; i < sizeof(values) / sizeof(values[0]); ++i) {
        show(values[i], 0);
        show(values[i], 1);
    }
    return 0;
}
