#include <ifaddrs.h>
#include <netinet/in.h>
#include <stdio.h>
#include <errno.h>

int main(void) {
    struct ifaddrs *head = NULL;
    errno = 73;
    int result = getifaddrs(&head), error = errno;
    if (result) { printf("error:%d:%d\n", result, error); return 1; }
    unsigned rows = 0, ip = 0, other = 0, names = 0, bytes = 0;
    for (struct ifaddrs *at = head; at; at = at->ifa_next) {
        struct ifaddrs copy = *at;
        ++rows;
        if (copy.ifa_name) for (unsigned i = 0; copy.ifa_name[i]; ++i) names += (unsigned char)copy.ifa_name[i];
        if (!copy.ifa_addr) continue;
        unsigned family = copy.ifa_addr->sa_family;
        if (family != AF_INET && family != AF_INET6) { ++other; continue; }
        ++ip;
        unsigned length = family == AF_INET ? sizeof(struct sockaddr_in) : sizeof(struct sockaddr_in6);
        unsigned char *data = (unsigned char *)copy.ifa_addr;
        for (unsigned i = 0; i < length; ++i) bytes += data[i];
    }
    printf("ip:%u:%u:%u:%u\n", rows, ip, names, bytes);
    printf("other:%u\n", other);
    freeifaddrs(head);
    return 0;
}
