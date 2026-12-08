#include <netinet/in.h>
#include <netinet/tcp.h>

typedef struct sockaddr_in t1;
typedef struct in_addr t2;
typedef struct sockaddr_in6 t3;
typedef struct in6_addr t4;

#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wreturn-stack-address"
uint8_t *f7(struct in6_addr a0) { return a0.s6_addr; }
#pragma clang diagnostic pop
