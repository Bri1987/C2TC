#include <sys/socket.h>
#include <sys/un.h>
#include <netinet/in.h>
#include <stddef.h>
#include <stdio.h>

int main(void) {
    struct sockaddr base = {.sa_family = AF_UNIX, .sa_data = {'a', 0, 'b'}};
    struct sockaddr copy = base;
    base.sa_data[0] = 'x';
    struct sockaddr pair[2] = {copy, base};
    struct sockaddr_storage storage;
    storage.ss_family = AF_INET6;
    struct sockaddr_un local = {.sun_family = AF_UNIX, .sun_path = {0, 'a', 0, 'b'}};
    struct sockaddr_in v4 = {.sin_family = AF_INET, .sin_port = 1234, .sin_addr = {0x01020304}};
    struct sockaddr_in6 v6 = {.sin6_family = AF_INET6, .sin6_port = 5678, .sin6_flowinfo = 9, .sin6_scope_id = 7};
    struct sockaddr_in6 v6_copy = v6;
    v6.sin6_scope_id = 88;
    printf("base:%u:%u:%u:%u\n", copy.sa_family, (unsigned char)copy.sa_data[0], (unsigned char)copy.sa_data[2], (unsigned char)copy.sa_data[13]);
    printf("array:%u:%u:%u\n", pair[0].sa_family, (unsigned char)pair[0].sa_data[0], (unsigned char)pair[1].sa_data[0]);
    printf("storage:%u\n", storage.ss_family);
    printf("unix:%u:%u:%u:%u:%u\n", local.sun_family, (unsigned char)local.sun_path[0], (unsigned char)local.sun_path[1], (unsigned char)local.sun_path[3], (unsigned char)local.sun_path[107]);
    printf("v4:%u:%u:%u:%u\n", v4.sin_family, v4.sin_port, v4.sin_addr.s_addr, (unsigned char)v4.sin_zero[7]);
    printf("v6:%u:%u:%u:%u:%u\n", v6_copy.sin6_family, v6_copy.sin6_port, v6_copy.sin6_flowinfo, v6_copy.sin6_scope_id, v6.sin6_scope_id);
    printf("layout:%zu:%zu:%zu:%zu:%zu:%zu:%zu\n", sizeof(base), sizeof(v4), sizeof(v6), sizeof(local), sizeof(storage), offsetof(struct sockaddr_un, sun_path), offsetof(struct sockaddr_in6, sin6_scope_id));
    return 0;
}
