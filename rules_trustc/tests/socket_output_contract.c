#include <sys/socket.h>
#include <stdio.h>
#include <string.h>
#include <errno.h>

int main(void) {
    for (int operation = 0; operation < 3; ++operation) {
        for (int fd = 23; fd <= 26; ++fd) {
            unsigned char shared[176]; memset(shared, 0xa5, sizeof(shared));
            socklen_t length = 160; errno = 73;
            int result;
            if (operation == 0) result = getsockname(fd, (struct sockaddr *)(shared + 8), &length);
            else if (operation == 1) result = getpeername(fd, (struct sockaddr *)(shared + 8), &length);
            else result = (int)recvfrom(fd, shared, 4, MSG_PEEK, (struct sockaddr *)(shared + 8), &length);
            int error = errno;
            printf("contract:%d:%d:%d:%d:%u:", operation, fd, result, error, length);
            for (unsigned i = 0; i < sizeof(shared); ++i) printf("%02x", shared[i]);
            printf("\n"); fflush(stdout);
        }
    }
    return 0;
}
