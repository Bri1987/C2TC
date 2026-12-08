#define _GNU_SOURCE
#include <stdio.h>
#include <time.h>

int main(void) {
    struct tm value = {
        .tm_year = 124, .tm_mon = 6, .tm_mday = 14,
        .tm_hour = 17, .tm_min = 31, .tm_sec = 59,
        .tm_wday = 0, .tm_yday = 195, .tm_isdst = 0,
        .tm_gmtoff = 19800, .tm_zone = "TEST"
    };
    const char *patterns[] = {
        "%Y-%m-%d %H:%M:%S", "%c|%x|%X", "%z|%Z",
        "%A|%B|%j|%U|%W|%G|%V", "%EY|%Od", "",
        "bad\377-%Y", "%06Y|%_6Y|%-6Y", "%%|%n|%t"
    };
    for (unsigned i = 0; i < sizeof(patterns) / sizeof(patterns[0]); ++i) {
        char output[256] = {0};
        size_t count = strftime(output, sizeof(output), patterns[i], &value);
        printf("%zu:", count);
        for (size_t j = 0; j < count; ++j) printf("%02x", (unsigned char)output[j]);
        printf("\n");
    }
    return 0;
}
