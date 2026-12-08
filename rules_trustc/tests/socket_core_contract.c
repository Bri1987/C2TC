#include <sys/socket.h>
#include <unistd.h>
#include <errno.h>
#include <stdio.h>

#define REPORT(label, expression) do { \
    for (unsigned i = 0; i < 4; ++i) buffer[i] = (unsigned char)(0x30 + i); \
    errno = 73; long result = (long)(expression); int saved = errno; \
    printf(label ":%d:%d:%ld:%d:%02x%02x%02x%02x\n", mode, shape, result, saved, buffer[0], buffer[1], buffer[2], buffer[3]); \
} while (0)

int main(void) {
    unsigned char buffer[4];
    for (int mode = 0; mode < 2; ++mode) {
        int shape = 0, pair[2] = {-2, -3};
        REPORT("socket", socket(900 + mode, 0x40000001, -9));
        REPORT("pair", socketpair(900 + mode, 0x40000001, -9, pair));
        printf("pair-output:%d:%d:%d\n", mode, pair[0], pair[1]);
        REPORT("listen", listen(300 + mode * 10, -123));
        for (shape = 0; shape < 3; ++shape) {
            int fd = 300 + mode * 10 + shape;
            size_t count = shape == 2 ? 4 : 0;
            REPORT("send", send(fd, shape ? buffer : NULL, count, 0x40001000));
            REPORT("recv", recv(fd, shape ? buffer : NULL, count, 0x40001000));
            REPORT("sendto", sendto(fd, shape ? buffer : NULL, count, 0x40001000, NULL, 0));
            REPORT("recvfrom", recvfrom(fd, shape ? buffer : NULL, count, 0x40001000, NULL, NULL));
            REPORT("read", read(fd, shape ? buffer : NULL, count));
            REPORT("write", write(fd, shape ? buffer : NULL, count));
            REPORT("bind", bind(fd, shape ? (struct sockaddr *)buffer : NULL, (socklen_t)count));
            REPORT("connect", connect(fd, shape ? (struct sockaddr *)buffer : NULL, (socklen_t)count));
            REPORT("setopt", setsockopt(fd, -7, -8, shape ? buffer : NULL, (socklen_t)count));
            socklen_t length = (socklen_t)count;
            REPORT("getopt", getsockopt(fd, -7, -8, shape ? buffer : NULL, &length));
            printf("opt-length:%d:%d:%u\n", mode, shape, length);
        }
    }
    return 0;
}
