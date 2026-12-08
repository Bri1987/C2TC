#include <sys/socket.h>
#include <unistd.h>
#include <stdio.h>
#include <errno.h>

int main(int argc, char **argv) {
    (void)argv;
    int fd = socket(AF_INET, SOCK_STREAM, 0);
    if (fd < 0) return 2;
    int value = -7, result;
    unsigned char bytes[4] = {90, 90, 90, 90};
    socklen_t length = sizeof(bytes);
    int (*set)(int, int, int, const void *, socklen_t) = setsockopt;
    int (*get)(int, int, int, void *, socklen_t *) = getsockopt;
    errno = 71;
    if (argc == 1) {
        result = set(fd, SOL_SOCKET, SO_KEEPALIVE, &value, 0);
        printf("short-set:%d:%d\n", result, errno);
    } else if (argc == 2) {
        length = 1;
        result = get(fd, SOL_SOCKET, SO_ERROR, bytes, &length);
        printf("short-get:%d:%u:%u:%u:%u:%u\n", result, length,
               bytes[0], bytes[1], bytes[2], bytes[3]);
    } else if (argc == 3) {
        result = get(fd, SOL_SOCKET, SO_TYPE, &value, &length);
        printf("type:%d:%u:%d\n", result, length, value);
    } else if (argc == 4) {
        result = set(fd, SOL_SOCKET, SO_REUSEADDR, &value, sizeof(value));
        printf("reuse:%d:%d\n", result, errno);
    } else if (argc == 5) {
        result = set(fd, SOL_SOCKET, SO_KEEPALIVE, NULL, 0);
        printf("zero-set:%d:%d\n", result, errno);
    } else if (argc == 6) {
        length = 0;
        result = get(fd, SOL_SOCKET, SO_ERROR, NULL, &length);
        printf("zero-get:%d:%u:%d\n", result, length, errno);
    } else if (argc == 7) {
        result = get(fd, SOL_SOCKET, SO_TYPE, &length, &length);
        printf("alias:%d:%u\n", result, length);
    } else if (argc == 8) {
        result = get(fd, SOL_SOCKET, SO_ERROR, NULL, NULL);
        printf("null-length:%d:%d\n", result, errno);
    } else if (argc == 9) {
        result = set(fd, SOL_SOCKET, 123456, &value, sizeof(value));
        printf("unknown-option:%d:%d\n", result, errno);
    } else if (argc == 10) {
        result = get(fd, SOL_SOCKET, SO_ERROR, &errno, &length);
        printf("errno-alias:%d:%u:%d\n", result, length, errno);
    } else if (argc == 11) {
        result = set(fd, SOL_SOCKET, SO_KEEPALIVE, NULL, sizeof(value));
        printf("null-set:%d:%d\n", result, errno);
    } else {
        result = get(fd, SOL_SOCKET, SO_ERROR, NULL, &length);
        printf("null-get:%d:%u:%d\n", result, length, errno);
    }
    close(fd);
    return 0;
}
