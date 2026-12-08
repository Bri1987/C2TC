#include <ifaddrs.h>
#include <netinet/in.h>
#include <stdio.h>
#include <errno.h>

int main(void) {
    struct ifaddrs *head = NULL;
    errno = 73;
    int result = getifaddrs(&head), error = errno;
    unsigned count = 0, checksum = 0;
    for (struct ifaddrs *at = head; at; at = at->ifa_next) {
        ++count;
        unsigned length = at->ifa_addr->sa_family == AF_INET ? sizeof(struct sockaddr_in) : sizeof(struct sockaddr_in6);
        unsigned char *bytes = (unsigned char *)at->ifa_addr;
        for (unsigned i = 0; i < length; ++i) checksum += bytes[i];
    }
    printf("values:%d:%d:%u:%u\n", result, error, count, checksum);
    printf("aliases:%d:%d\n", head->ifa_addr == head->ifa_netmask, head->ifa_name == head->ifa_next->ifa_name);
    freeifaddrs(head);
    head = NULL; errno = 73;
    result = getifaddrs(&head); error = errno;
    printf("empty:%d:%d:%d\n", result, error, head == NULL);
    freeifaddrs(head);
    errno = 73;
    result = getifaddrs(&head); error = errno;
    printf("failure:%d:%d:%d\n", result, error, head == NULL);
    return 0;
}
