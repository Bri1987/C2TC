#include <sys/socket.h>
#include <sys/un.h>
#include <netinet/in.h>
#include <unistd.h>
#include <errno.h>
#include <stdio.h>
#include <stddef.h>

int main(int argc, char **argv) {
    if (argc == 2) {
        int fd = socket(AF_INET, SOCK_DGRAM, 0);
        struct sockaddr_in address = {.sin_family = AF_INET};
        errno = 73;
        int result = bind(fd, (struct sockaddr *)&address, 0), error = errno;
        printf("short:%d:%d\n", result, error); close(fd);
    } else if (argc == 3) {
        struct sockaddr address = {.sa_family = 123};
        errno = 73;
        int result = connect(-1, &address, sizeof(address)), error = errno;
        printf("family:%d:%d\n", result, error);
    } else if (argc == 4) {
        errno = 73;
        int result = connect(-1, NULL, 0), error = errno;
        printf("null:%d:%d\n", result, error);
    } else if (argc == 5) {
        unsigned char bytes[2] = {AF_INET, 0};
        errno = 73;
        int result = bind(-1, (struct sockaddr *)bytes, sizeof(bytes)), error = errno;
        printf("prefix:%d:%d\n", result, error);
    } else if (argc == 6) {
        int receiver = socket(AF_UNIX, SOCK_DGRAM | SOCK_NONBLOCK, 0);
        int sender = socket(AF_UNIX, SOCK_DGRAM | SOCK_NONBLOCK, 0);
        struct sockaddr_un address = {.sun_family = AF_UNIX};
        address.sun_path[1] = 'c'; address.sun_path[2] = '2';
        address.sun_path[3] = 't'; address.sun_path[4] = 'c';
        address.sun_path[6] = 'i'; address.sun_path[7] = 'n';
        socklen_t length = offsetof(struct sockaddr_un, sun_path) + 8;
        int bound = bind(receiver, (struct sockaddr *)&address, length);
        char value = 42, received = 0;
        int sent = sendto(sender, &value, 1, 0, (struct sockaddr *)&address, length);
        int count = recv(receiver, &received, 1, 0);
        printf("abstract:%d:%d:%d:%d\n", bound, sent, count, received);
        close(sender); close(receiver);
    } else {
        int pair[2]; if (socketpair(AF_UNIX, SOCK_DGRAM | SOCK_NONBLOCK, 0, pair)) return 1;
        char value = 42;
        struct sockaddr address = {0};
        errno = 73;
        int result = sendto(pair[0], &value, 1, 0, argc == 7 ? NULL : &address, 0), error = errno;
        printf("zero:%d:%d\n", result, error);
        close(pair[0]); close(pair[1]);
    }
    return 0;
}
