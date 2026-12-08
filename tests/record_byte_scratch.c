#include <stdint.h>
#include <stdio.h>

struct Big { uint32_t values[40]; };
int main(void) {
    struct Big records[2] = {0};
    struct Big *p = records;
    unsigned char *bytes = (unsigned char *)p;
    uint64_t checksum = 0;
    for (unsigned i = 0; i < 8; ++i) {
        p[0].values[19] = 0x12345678u + i;
        p[1].values[0] = 0x87654321u - i;
        bytes[79] = (unsigned char)(11 + i);
        bytes[160] = (unsigned char)(21 + i);
        checksum += p[0].values[19] + (uint64_t)p[1].values[0];
        checksum += bytes[78] + bytes[161];
    }
    printf("%llu\n", (unsigned long long)checksum);
    return 0;
}
