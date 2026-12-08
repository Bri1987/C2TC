#include <stdio.h>
#include <sys/select.h>
#include <sys/eventfd.h>
#include <unistd.h>

int main(void) {
    int fd = eventfd(1, EFD_NONBLOCK);
    if (fd < 0 || fd >= FD_SETSIZE) return 1;
    fd_set readers, copy;
    FD_ZERO(&readers); FD_SET(fd, &readers); copy = readers;
    FD_CLR(fd, &readers);
    if (FD_ISSET(fd, &readers) || !FD_ISSET(fd, &copy)) return 2;
    struct timeval timeout = {0};
    int (*wait_fn)(int, fd_set *, fd_set *, fd_set *, struct timeval *) = select;
    int n = wait_fn(fd + 1, &copy, NULL, NULL, &timeout);
    printf("ready:%d:%d\n", n, FD_ISSET(fd, &copy) != 0);
    if (n != 1 || !FD_ISSET(fd, &copy)) return 3;
    int quiet = eventfd(0, EFD_NONBLOCK);
    if (quiet < 0 || quiet >= FD_SETSIZE) return 5;
    FD_SET(quiet, &copy);
    timeout = (struct timeval){0};
    int nfds = (fd > quiet ? fd : quiet) + 1;
    n = select(nfds, &copy, &copy, NULL, &timeout);
    printf("alias:%d:%d:%d\n", n, FD_ISSET(fd, &copy) != 0, FD_ISSET(quiet, &copy) != 0);
    if (n != 3 || !FD_ISSET(fd, &copy) || !FD_ISSET(quiet, &copy) || close(quiet)) return 6;
    FD_ZERO(&copy);
    if (FD_ISSET(fd, &copy)) return 4;
    return close(fd);
}
