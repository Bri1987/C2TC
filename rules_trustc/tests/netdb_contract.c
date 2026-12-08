#include <netdb.h>
#include <stdio.h>
#include <errno.h>

int main(void) {
    int (*query)(const char *, const char *, const struct addrinfo *, struct addrinfo **) = getaddrinfo;
    void (*release)(struct addrinfo *) = freeaddrinfo;
    struct addrinfo hints = {.ai_flags = 0x143, .ai_family = 999, .ai_socktype = -7, .ai_protocol = 0x123};
    for (unsigned attempt = 0; attempt < 4; ++attempt) {
        struct addrinfo *head = NULL;
        errno = 73;
        int result = query("n\xff.test", "raw", &hints, &head), error = errno;
        printf("query:%u:%d:%d:%d\n", attempt, result, error, head == NULL);
        if (!head) continue;
        for (struct addrinfo *at = head; at; at = at->ai_next) {
            struct addrinfo copy = *at;
            printf("row:%d:%d:%d:%d:%u:%d:", copy.ai_flags, copy.ai_family, copy.ai_socktype, copy.ai_protocol, copy.ai_addrlen, copy.ai_addr == NULL);
            if (copy.ai_addr) {
                const unsigned char *bytes = (const unsigned char *)copy.ai_addr;
                for (unsigned j = 0; j < copy.ai_addrlen; ++j) printf("%02x", bytes[j]);
            }
            printf(":");
            if (copy.ai_canonname) for (unsigned j = 0; copy.ai_canonname[j]; ++j) printf("%02x", (unsigned char)copy.ai_canonname[j]);
            printf("\n");
        }
        struct addrinfo *third = head->ai_next->ai_next, *last = third->ai_next->ai_next->ai_next;
        printf("aliases:%d:%d\n", third->ai_addr == last->ai_addr, head->ai_canonname == head->ai_next->ai_canonname);
        fflush(stdout); release(head);
    }
    return 0;
}
