#include <ifaddrs.h>
#include <netpacket/packet.h>
#include <stddef.h>
#include <stdio.h>

int main(void) {
    struct ifaddrs *head = NULL;
    if (getifaddrs(&head)) return 1;
    unsigned row = 0;
    for (struct ifaddrs *at = head; at; at = at->ifa_next) {
        unsigned sums[2] = {0, 0};
        size_t lengths[2] = {0, 0};
        unsigned families[2] = {0, 0};
        for (unsigned field = 0; field < 2; ++field) {
            struct sockaddr *address = field ? at->ifa_netmask : at->ifa_addr;
            if (!address) continue;
            families[field] = address->sa_family;
            size_t length = sizeof(struct sockaddr);
            const unsigned char *bytes = (const unsigned char *)address;
            if (address->sa_family == AF_PACKET) {
                length = offsetof(struct sockaddr_ll, sll_addr) + bytes[offsetof(struct sockaddr_ll, sll_halen)];
                if (length < sizeof(struct sockaddr_ll)) length = sizeof(struct sockaddr_ll);
            }
            lengths[field] = length;
            for (size_t i = 0; i < length; ++i) sums[field] += bytes[i];
        }
        printf("address:%u:%u:%zu:%u:%u:%zu:%u\n", row++, families[0], lengths[0], sums[0], families[1], lengths[1], sums[1]);
    }
    freeifaddrs(head);
    return 0;
}
