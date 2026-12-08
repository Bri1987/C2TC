#include <netdb.h>
#include <errno.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <unistd.h>

static struct addrinfo entries[6];
static void *pages[4];
static size_t page_size;
static unsigned calls;
static char canonical[] = {'c', (char)0xff, 'n', 0};

int __wrap_getaddrinfo(const char *node, const char *service, const struct addrinfo *hints, struct addrinfo **out) {
    if (!node || strcmp(node, "n\xff.test") || !service || strcmp(service, "raw") || !hints ||
        hints->ai_flags != 0x143 || hints->ai_family != 999 || hints->ai_socktype != -7 || hints->ai_protocol != 0x123) { errno = EPROTO; return -19; }
    ++calls;
    if (calls == 2) { *out = NULL; errno = EDOM; return 0; }
    if (calls == 3) { errno = ENETUNREACH; return EAI_AGAIN; }
    if (calls == 4) { errno = EIO; return EAI_SYSTEM; }
    page_size = (size_t)sysconf(_SC_PAGESIZE);
    const size_t sizes[4] = {0, 1, 4, 160};
    memset(entries, 0, sizeof(entries));
    for (unsigned row = 0; row < 6; ++row) {
        entries[row].ai_flags = hints->ai_flags;
        entries[row].ai_family = row == 2 ? AF_INET : 999;
        entries[row].ai_socktype = hints->ai_socktype;
        entries[row].ai_protocol = hints->ai_protocol;
        if (row + 1 < 6) entries[row].ai_next = &entries[row + 1];
        if (row < 2) entries[row].ai_canonname = canonical;
        if (row < 4) {
            void *page = mmap(NULL, page_size * 2, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
            if (page == MAP_FAILED || mprotect((char *)page + page_size, page_size, PROT_NONE)) abort();
            pages[row] = page;
            size_t span = (sizes[row] + _Alignof(struct sockaddr) - 1) & ~((size_t)_Alignof(struct sockaddr) - 1);
            unsigned char *bytes = (unsigned char *)page + page_size - span;
            for (size_t i = 0; i < sizes[row]; ++i) bytes[i] = (unsigned char)(i * 3 + 7);
            if (row == 2) { bytes[0] = AF_INET; bytes[1] = 0; }
            entries[row].ai_addr = (struct sockaddr *)bytes;
            entries[row].ai_addrlen = sizes[row];
        }
    }
    entries[4].ai_addrlen = 16;
    entries[5].ai_addr = entries[2].ai_addr; entries[5].ai_addrlen = entries[2].ai_addrlen;
    *out = entries; errno = ENOSPC; return 0;
}
void __wrap_freeaddrinfo(struct addrinfo *head) {
    if (head) {
        if (head != entries) abort();
        for (unsigned i = 0; i < 4; ++i) if (munmap(pages[i], page_size * 2)) abort();
        memset(canonical, 0xa5, sizeof(canonical));
    }
    errno = EOVERFLOW;
}
