#include <netdb.h>
#include <stdio.h>
#include <errno.h>

int main(void) {
    const char *names[2] = {"127.0.0.1", "::1"};
    for (unsigned i = 0; i < 2; ++i) {
        struct addrinfo hints = {0}, *head = NULL;
        hints.ai_flags = AI_NUMERICHOST | AI_NUMERICSERV | AI_CANONNAME;
        hints.ai_family = i ? AF_INET6 : AF_INET;
        hints.ai_socktype = SOCK_DGRAM;
        errno = 73;
        int result = getaddrinfo(names[i], "80", &hints, &head), error = errno;
        printf("query:%d:%d\n", result, error);
        if (result) return 1;
        for (struct addrinfo *at = head; at; at = at->ai_next) {
            struct addrinfo copy = *at;
            printf("row:%d:%d:%d:%d:%u:", copy.ai_flags, copy.ai_family, copy.ai_socktype, copy.ai_protocol, copy.ai_addrlen);
            const unsigned char *bytes = (const unsigned char *)copy.ai_addr;
            for (unsigned j = 0; j < copy.ai_addrlen; ++j) printf("%02x", bytes[j]);
            printf(":");
            if (copy.ai_canonname) for (unsigned j = 0; copy.ai_canonname[j]; ++j) printf("%02x", (unsigned char)copy.ai_canonname[j]);
            printf("\n");
        }
        freeaddrinfo(head);
    }
    for (unsigned i = 0; i < 5; ++i) {
        struct addrinfo marker = {0}, *out = &marker, hints = {0};
        hints.ai_flags = i == 3 ? 0x40000000 : AI_NUMERICHOST | AI_NUMERICSERV;
        hints.ai_family = i == 2 ? 999 : AF_INET;
        errno = 73;
        int result = getaddrinfo(i == 4 ? NULL : i == 0 ? "not-an-address" : "127.0.0.1",
            i == 4 ? NULL : i == 1 ? "not-a-number" : "80", &hints, &out), error = errno;
        printf("failure:%u:%d:%d:%d:%d\n", i, result, error, out == &marker, out == NULL);
    }
    return 0;
}
