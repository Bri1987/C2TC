#include <sys/socket.h>
#include <unistd.h>
#include <fcntl.h>
#include <errno.h>
#include <stdio.h>

#define REPORT(label, expression) do { \
    errno = 73; ssize_t result = (expression); int saved = errno; \
    printf(label ":%ld:%d\n", (long)result, saved); \
} while (0)

int main(void) {
    int pair[2] = {-2, -3}, pipes[2] = {-2, -3};
    errno = 73;
    int result = socketpair(AF_UNIX, SOCK_DGRAM | SOCK_NONBLOCK | SOCK_CLOEXEC, 0, pair), saved = errno;
    printf("pair:%d:%d:%d:%d\n", result, saved, pair[0] >= 0, pair[1] >= 0);
    if (result) return 1;
    printf("flags:%d:%d\n", !!(fcntl(pair[0], F_GETFL) & O_NONBLOCK), !!(fcntl(pair[1], F_GETFD) & FD_CLOEXEC));
    REPORT("listen-dgram", listen(pair[0], -123));
    int word = 0x12345678;
    REPORT("sendto-null-zero", sendto(pair[0], NULL, 0, MSG_NOSIGNAL, NULL, 0));
    REPORT("recv-null-zero", recv(pair[1], NULL, 0, 0));
    REPORT("sendto-nonnull-zero", sendto(pair[0], &word, 0, MSG_NOSIGNAL, NULL, 0));
    REPORT("recvfrom-nonnull-zero", recvfrom(pair[1], &word, 0, 0, NULL, NULL));
    REPORT("send-word", send(pair[0], &word, sizeof(word), MSG_NOSIGNAL | MSG_CONFIRM));
    REPORT("recv-peek-trunc-zero", recv(pair[1], &word, 0, MSG_PEEK | MSG_TRUNC));
    REPORT("recvfrom-trunc-zero", recvfrom(pair[1], NULL, 0, MSG_TRUNC, NULL, NULL));
    REPORT("recv-empty", recv(pair[1], &word, sizeof(word), MSG_DONTWAIT));
    REPORT("send-errno-word", send(pair[0], &word, sizeof(word), 0));
    errno = 73;
    ssize_t used = recv(pair[1], &errno, sizeof(errno), 0);
    printf("errno-output:%ld:%d\n", (long)used, errno);
    if (pipe(pipes)) return 2;
    REPORT("write-null-zero", write(pipes[1], NULL, 0));
    REPORT("write-nonnull-zero", write(pipes[1], &word, 0));
    REPORT("read-null-zero", read(pipes[0], NULL, 0));
    REPORT("read-nonnull-zero", read(pipes[0], &word, 0));
    REPORT("sendto-bad-fd-zero", sendto(-1, NULL, 0, MSG_NOSIGNAL, NULL, 0));
    REPORT("socket-bad-domain", socket(-99, SOCK_STREAM, 0));
    int unchanged[2] = {-2, -3};
    REPORT("pair-bad-domain", socketpair(-99, SOCK_STREAM, 0, unchanged));
    printf("pair-unchanged:%d:%d\n", unchanged[0], unchanged[1]);
    close(pair[0]); close(pair[1]); close(pipes[0]); close(pipes[1]);
    return 0;
}
