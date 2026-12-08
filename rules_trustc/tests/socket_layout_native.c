#include <sys/socket.h>
#include <netinet/in.h>
#include <unistd.h>
#include <stdio.h>

int main(void) {
    int fd = socket(AF_INET, SOCK_DGRAM, 0);
    if (fd < 0) return 1;
    struct sockaddr_in address = {0};
    address.sin_family = AF_INET;
    unsigned char *octets = (unsigned char *)&address.sin_addr;
    octets[0] = 127;
    octets[3] = 1;
    for (int i = 0; i < 8; ++i) address.sin_zero[i] = (unsigned char)(i + 1);
    struct sockaddr_in copy = address;
    if (bind(fd, (const struct sockaddr *)&address, sizeof(address))) return 2;
    socklen_t length = sizeof(address);
    if (getsockname(fd, (struct sockaddr *)&address, &length)) return 3;
    printf("ipv4:%d:%d:%d:%d\n", length == sizeof(address),
           address.sin_family == AF_INET && address.sin_port != 0,
           octets[0] == 127 && octets[1] == 0 && octets[2] == 0 && octets[3] == 1,
           copy.sin_zero[7] == 8);
    close(fd);
    int ipv6 = socket(AF_INET6, SOCK_DGRAM, 0);
    if (ipv6 < 0) return 4;
    struct sockaddr_in6 address6 = {0};
    address6.sin6_family = AF_INET6;
    address6.sin6_addr.s6_addr[15] = 1;
    if (bind(ipv6, (const struct sockaddr *)&address6, sizeof(address6))) return 5;
    length = sizeof(address6);
    if (getsockname(ipv6, (struct sockaddr *)&address6, &length)) return 6;
    printf("ipv6:%d:%d:%d\n", length == sizeof(address6),
           address6.sin6_family == AF_INET6 && address6.sin6_port != 0,
           address6.sin6_addr.s6_addr[15] == 1);
    close(ipv6);
    return 0;
}
