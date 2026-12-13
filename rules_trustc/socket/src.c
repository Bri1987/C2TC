#undef _GNU_SOURCE
#define _GNU_SOURCE
#include <sys/socket.h>
#include <sys/types.h>
#include <sys/un.h>

typedef struct sockaddr t1;
typedef struct sockaddr_storage t2;
typedef struct sockaddr_un t3;

int f6(int domain, int type, int protocol) {
  return socket(domain, type, protocol);
}

int f7(int sockfd, int level, int optname, const void *optval,
       socklen_t optlen) {
  return setsockopt(sockfd, level, optname, optval, optlen);
}

int f8(int sockfd, int level, int optname, void *optval, socklen_t *optlen) {
  return getsockopt(sockfd, level, optname, optval, optlen);
}

ssize_t f9(int sockfd, void *buf, size_t len, int flags) {
  return recv(sockfd, buf, len, flags);
}

ssize_t f10(int sockfd, const void *buf, size_t len, int flags) {
  return send(sockfd, buf, len, flags);
}

int f11(int domain, int type, int protocol, int sv[2]) {
  return socketpair(domain, type, protocol, sv);
}

int f12(int sockfd, struct sockaddr *addr, socklen_t *addrlen) {
  return getsockname(sockfd, addr, addrlen);
}

int f13(int sockfd, const struct sockaddr *addr, socklen_t addrlen) {
  return connect(sockfd, addr, addrlen);
}

int f14(int sockfd, struct sockaddr *addr, socklen_t *addrlen) {
  return getpeername(sockfd, addr, addrlen);
}


int f16(int sockfd, const struct sockaddr *addr, socklen_t addrlen) {
  return bind(sockfd, addr, addrlen);
}

int f17(int sockfd, int backlog) { return listen(sockfd, backlog); }

ssize_t f18(int sockfd, void *buf, size_t len, int flags,
            struct sockaddr *src_addr, socklen_t *addrlen) {
  return recvfrom(sockfd, buf, len, flags, src_addr, addrlen);
}

ssize_t f19(int sockfd, const void *buf, size_t len, int flags,
            const struct sockaddr *dest_addr, socklen_t addrlen) {
  return sendto(sockfd, buf, len, flags, dest_addr, addrlen);
}

int f20(int fd, struct sockaddr *addr, socklen_t *len) { return accept(fd, addr, len); }
