#include <sys/socket.h>
#include <errno.h>
#include <stdio.h>

int main(void) {
    unsigned char address[160];
    for (unsigned i = 0; i < sizeof(address); ++i) address[i] = (unsigned char)(i + 19);
    errno = 73;
    int result = bind(41, (struct sockaddr *)address, sizeof(address)), error = errno;
    printf("bind:%d:%d\n", result, error);
    errno = 73;
    result = connect(41, (struct sockaddr *)address, sizeof(address)); error = errno;
    printf("connect:%d:%d\n", result, error);
    errno = 73;
    result = sendto(41, address + 4, 10, 37, (struct sockaddr *)address, sizeof(address)); error = errno;
    printf("sendto:%d:%d\n", result, error);
    return 0;
}
