#include <arpa/inet.h>
#include <errno.h>
#include <sys/select.h>

/* 对应上游 01d9f7a3；同一调用端以 C/C++ 编译，链接原生 C helper。 */
int main(void) {
    fd_set set;
    FD_ZERO(&set);
    if (FD_ISSET(3, &set)) return 1;
    FD_SET(3, &set);
    if (!FD_ISSET(3, &set)) return 2;
    FD_CLR(3, &set);
    if (FD_ISSET(3, &set)) return 3;
    errno = 42;
    if (errno != 42) return 4;
    if (ntohl(htonl(7)) != 7) return 5;
    if (ntohs(htons(9)) != 9) return 6;
    return 0;
}
