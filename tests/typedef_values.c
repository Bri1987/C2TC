#include <stdint.h>
#include <sys/types.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include <time.h>

typedef uint32_t Word;
static Word zero;

int main(void) {
    Word values[2] = {0, 17};
    Word *alias = &values[1];
    *alias += 5;
    uint8_t byte = 255;
    int8_t signed_byte = -1;
    uint64_t large = UINT64_C(1) << 40;
    int64_t signed_large = -INT64_C(1099511627776);
    uintmax_t maximum = 0;
    intmax_t minimum = -1;
    uintptr_t address_size = 0;
    uid_t user = 0;
    off_t offset = 7;
    time_t stamp = 9;
    in_addr_t address = 0;
    in_port_t port = 80;
    socklen_t length = 4;
    sa_family_t family = 2;
    if (zero || values[0] || values[1] != 22 || *alias != 22) return 1;
    if (byte != 255 || signed_byte != -1 || large != UINT64_C(1099511627776)) return 2;
    if (signed_large != -INT64_C(1099511627776) || maximum || minimum != -1) return 3;
    if (address_size || user || offset != 7 || stamp != 9 || address) return 4;
    if (port != 80 || length != 4 || family != 2) return 5;
    return sizeof(uintptr_t) == sizeof(void *) ? 0 : 6;
}
