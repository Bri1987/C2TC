#include <ifaddrs.h>
#include <netinet/in.h>
#include <errno.h>
#include <string.h>

static int calls;
static struct ifaddrs entries[2];
static struct sockaddr_in address4;
static struct sockaddr_in6 address6;
static char name[] = {'n', (char)255, 0};

int __wrap_getifaddrs(struct ifaddrs **out) {
    ++calls;
    if (calls == 3) { errno = EIO; return -7; }
    if (calls == 2) { *out = NULL; errno = EDOM; return 0; }
    memset(entries, 0, sizeof(entries));
    memset(&address4, 0, sizeof(address4)); memset(&address6, 0, sizeof(address6));
    address4.sin_family = AF_INET; address4.sin_port = 0x1234;
    for (unsigned i = 0; i < sizeof(address4.sin_zero); ++i) address4.sin_zero[i] = i + 11;
    address6.sin6_family = AF_INET6; address6.sin6_scope_id = 73;
    for (unsigned i = 0; i < sizeof(address6.sin6_addr.s6_addr); ++i) address6.sin6_addr.s6_addr[i] = i + 19;
    entries[0].ifa_next = &entries[1];
    entries[0].ifa_name = entries[1].ifa_name = name;
    entries[0].ifa_addr = entries[0].ifa_netmask = (struct sockaddr *)&address4;
    entries[1].ifa_addr = entries[1].ifa_netmask = (struct sockaddr *)&address6;
    *out = entries; errno = ENOSPC; return 0;
}

void __wrap_freeifaddrs(struct ifaddrs *head) {
    if (head) {
        memset(&address4, 0xa5, sizeof(address4)); memset(&address6, 0xa5, sizeof(address6));
    }
    errno = EOVERFLOW;
}
