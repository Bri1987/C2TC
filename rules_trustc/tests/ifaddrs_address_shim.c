#include <ifaddrs.h>
#include <netpacket/packet.h>
#include <stddef.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <unistd.h>

static struct ifaddrs entries[5];
static void *pages[10];
static size_t page_size;

int __wrap_getifaddrs(struct ifaddrs **out) {
    page_size = (size_t)sysconf(_SC_PAGESIZE);
    memset(entries, 0, sizeof(entries));
    const unsigned hardware_lengths[3] = {0, 6, 20};
    for (unsigned row = 0; row < 5; ++row) {
        entries[row].ifa_name = "guarded";
        if (row + 1 < 5) entries[row].ifa_next = &entries[row + 1];
        for (unsigned field = 0; field < 2; ++field) {
            size_t size = row < 3 ? sizeof(struct sockaddr_ll) : sizeof(struct sockaddr);
            if (row == 2) size = offsetof(struct sockaddr_ll, sll_addr) + hardware_lengths[row];
            void *memory = mmap(NULL, page_size * 2, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
            if (memory == MAP_FAILED || mprotect((char *)memory + page_size, page_size, PROT_NONE)) abort();
            pages[row * 2 + field] = memory;
            unsigned char *bytes = (unsigned char *)memory + page_size - size;
            for (size_t i = 0; i < size; ++i) bytes[i] = (unsigned char)(i + row * 7 + field);
            struct sockaddr *address = (struct sockaddr *)bytes;
            address->sa_family = row < 3 ? AF_PACKET : row == 3 ? AF_UNSPEC : AF_IPX;
            if (row < 3) ((struct sockaddr_ll *)bytes)->sll_halen = hardware_lengths[row];
            if (field) entries[row].ifa_netmask = address;
            else entries[row].ifa_addr = address;
        }
    }
    *out = entries;
    return 0;
}

void __wrap_freeifaddrs(struct ifaddrs *head) {
    if (head != entries) abort();
    for (unsigned i = 0; i < 10; ++i)
        if (munmap(pages[i], page_size * 2)) abort();
}
