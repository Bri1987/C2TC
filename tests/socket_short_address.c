#ifndef _GNU_SOURCE
#define _GNU_SOURCE
#endif
#include <errno.h>
#include <netdb.h>
#include <netinet/in.h>
#include <stddef.h>
#include <stdio.h>
#include <sys/socket.h>
#include <unistd.h>

static int exercise(int family, const char *host) {
    int server = socket(family, SOCK_DGRAM, 0);
    if (server < 0) {
        if (family != AF_INET6 || (errno != EAFNOSUPPORT && errno != EPROTONOSUPPORT)) return 1;
        puts("IPv6 unavailable");
        return 0;
    }
    struct addrinfo hints = {0}, *info = NULL;
    hints.ai_family = family;
    hints.ai_socktype = SOCK_DGRAM;
    hints.ai_flags = AI_NUMERICHOST | AI_NUMERICSERV;
    if (getaddrinfo(host, "0", &hints, &info) != 0) return 2;
    struct sockaddr *local = info->ai_addr;
    socklen_t full_length = info->ai_addrlen;
    if (bind(server, local, full_length) != 0) {
        if (family != AF_INET6 || errno != EADDRNOTAVAIL || close(server) != 0) return 2;
        freeaddrinfo(info);
        puts("IPv6 unavailable");
        return 0;
    }
    socklen_t length = full_length;
    if (getsockname(server, local, &length) != 0 || length != full_length) return 3;

    struct sockaddr name = {.sa_family = 0, .sa_data = "ZZZZZZZZZZZZZ"};
    const socklen_t short_length = offsetof(struct sockaddr, sa_data);
    length = short_length;
    if (getsockname(server, &name, &length) != 0 || length != full_length ||
        name.sa_family != family) return 4;

    int client = socket(family, SOCK_DGRAM, 0);
    if (client < 0 || connect(client, local, full_length) != 0) return 5;
    struct sockaddr peer = {.sa_family = 0, .sa_data = "ZZZZZZZZZZZZZ"};
    length = short_length;
    if (getpeername(client, &peer, &length) != 0 || length != full_length ||
        peer.sa_family != family) return 6;

    char sent = 'x', received = 0;
    if (send(client, &sent, 1, 0) != 1) return 7;
    struct sockaddr sender = {.sa_family = 0, .sa_data = "ZZZZZZZZZZZZZ"};
    length = short_length;
    if (recvfrom(server, &received, 1, MSG_DONTWAIT, &sender, &length) != 1 ||
        received != sent || length != full_length || sender.sa_family != family) return 8;
    for (size_t i = 0; i < sizeof name.sa_data; ++i) {
        char expected = i + 1 == sizeof name.sa_data ? 0 : 'Z';
        if (name.sa_data[i] != expected || peer.sa_data[i] != expected ||
            sender.sa_data[i] != expected) return 9;
    }
    if (close(client) != 0 || close(server) != 0) return 10;
    freeaddrinfo(info);
    printf("family %d: address length %u, suffix preserved\n", family, (unsigned)length);
    return 0;
}

int main(void) {
    if (exercise(AF_INET, "127.0.0.1") != 0) return 1;
    return exercise(AF_INET6, "::1");
}
