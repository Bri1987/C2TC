#include <netdb.h>
#include <stdio.h>

struct Container { int prefix; struct addrinfo value; };
int main(void) {
    struct addrinfo one = {0};
    struct addrinfo array[2] = {{0}, {.ai_family=AF_INET}};
    struct Container nested = {0};
    printf("init:%d:%d:%d:%d:%d:%d\n", one.ai_addr == NULL, array[0].ai_next == NULL,
        array[1].ai_family, array[1].ai_canonname == NULL, nested.value.ai_addr == NULL, nested.value.ai_flags);
    return 0;
}
