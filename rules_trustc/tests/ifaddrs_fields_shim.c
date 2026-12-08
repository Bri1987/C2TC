#include <ifaddrs.h>
#include <netinet/in.h>

static struct sockaddr_in address = {.sin_family = AF_INET};
static int data;
static struct ifaddrs entry = {.ifa_name = "fields", .ifa_addr = (struct sockaddr *)&address,
    .ifa_broadaddr = (struct sockaddr *)&address, .ifa_data = &data};
int __wrap_getifaddrs(struct ifaddrs **out) { *out = &entry; return 0; }
void __wrap_freeifaddrs(struct ifaddrs *head) { (void)head; }
