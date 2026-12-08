#include <sys/socket.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <stdio.h>
#include <errno.h>

int main(void) {
    int value = -7;
    errno = 71;
    int result = setsockopt(23, IPPROTO_TCP, TCP_NODELAY, &value, sizeof(value));
    printf("raw-set:%d:%d:%d\n", result, errno, value);
    unsigned char bytes[4] = {81, 82, 83, 84};
    socklen_t length = 2;
    errno = 71;
    result = getsockopt(23, SOL_SOCKET, SO_ERROR, bytes, &length);
    printf("partial-get:%d:%d:%u:%u:%u:%u:%u\n", result, errno,
           length, bytes[0], bytes[1], bytes[2], bytes[3]);
    length = 3;
    result = getsockopt(23, SOL_SOCKET, SO_ERROR, bytes, &length);
    printf("success-get:%d:%d:%u:%u:%u:%u:%u\n", result, errno,
           length, bytes[0], bytes[1], bytes[2], bytes[3]);
    return 0;
}
