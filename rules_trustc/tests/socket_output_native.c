#include <sys/socket.h>
#include <sys/un.h>
#include <stddef.h>
#include <unistd.h>
#include <stdio.h>
#include <string.h>
#include <errno.h>

static void dump(int kind, int result, int error, socklen_t length, unsigned char *bytes, size_t size) {
    printf("out:%d:%d:%d:%u:", kind, result, error, length);
    for (size_t i = 0; i < size; ++i) printf("%02x", bytes[i]);
    printf("\n"); fflush(stdout);
}
int main(void) {
    int pair[2];
    if (socketpair(AF_UNIX, SOCK_DGRAM | SOCK_NONBLOCK, 0, pair)) return 1;
    struct sockaddr_un local = {0}; local.sun_family = AF_UNIX;
    const char name[8] = {0, 'c', '2', 't', 'c', 0, 'o', 'u'};
    memcpy(local.sun_path, name, sizeof(name));
    if (bind(pair[0], (struct sockaddr *)&local, offsetof(struct sockaddr_un, sun_path) + sizeof(name))) return 2;
    for (int query = 0; query < 2; ++query) {
        int (*call)(int, struct sockaddr *, socklen_t *) = query ? getpeername : getsockname;
        for (unsigned sample = 0; sample < 3; ++sample) {
            unsigned char address[160]; memset(address, 0xa5, sizeof(address));
            socklen_t length = sample < 2 ? sample : sizeof(address);
            errno = 73; int result = call(pair[query], (struct sockaddr *)address, &length), error = errno;
            dump(query, result, error, length, address, sizeof(address));
        }
    }
    for (unsigned sample = 0; sample < 5; ++sample) {
        unsigned char shared[176]; memset(shared, 0xa5, sizeof(shared));
        socklen_t length = sample < 2 ? sample : 160;
        if (send(pair[0], "abc", 3, 0) != 3) return 3;
        struct sockaddr *address = sample == 3 ? NULL : (struct sockaddr *)(shared + 8);
        socklen_t *out_length = sample == 4 ? NULL : &length;
        errno = 73; ssize_t result = recvfrom(pair[1], shared, 4, MSG_DONTWAIT, address, out_length); int error = errno;
        dump(2, (int)result, error, length, shared, sizeof(shared));
    }
    socklen_t length = 9; errno = 73;
    int result = getsockname(pair[0], NULL, &length), error = errno;
    dump(3, result, error, length, NULL, 0);
    errno = 73; result = getpeername(pair[1], NULL, NULL); error = errno;
    dump(4, result, error, 0, NULL, 0);
    if (send(pair[0], "abc", 3, 0) != 3) return 4;
    errno = 73; ssize_t received = recvfrom(pair[1], NULL, 0, MSG_TRUNC, NULL, NULL); error = errno;
    dump(5, (int)received, error, 0, NULL, 0);
    close(pair[0]); close(pair[1]); return 0;
}
