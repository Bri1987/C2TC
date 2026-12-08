#include <errno.h>
#include <sys/epoll.h>
#include <sys/eventfd.h>
#include <sys/socket.h>

enum Local { LOCAL_NEGATIVE = -7, LOCAL_POSITIVE = 17 };
static unsigned long long edge = EPOLLET;
static int slots[MSG_PEEK + 1];

int main(void) {
    enum Local local = LOCAL_NEGATIVE;
    return edge != (1ULL << 31) || sizeof(EPOLLET) != sizeof(unsigned int) ||
           EPOLLET < 0 || sizeof(slots) / sizeof(slots[0]) != MSG_PEEK + 1 ||
           MSG_PEEK != 2 || EFD_SEMAPHORE != 1 || EWOULDBLOCK != EAGAIN ||
           local != -7 || LOCAL_POSITIVE != 17;
}
