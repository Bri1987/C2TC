#include <fcntl.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>
int main(int argc, char **argv) {
    if (argc != 2) return 1;
    int (*create)(const char *, int, ...) = &open;
    int (*control)(int, int, ...) = &fcntl;
    int fd = create(argv[1], O_CREAT | O_TRUNC | O_RDWR, 0600);
    if (fd < 0) return 2;
    if (control(fd, F_GETFD) != 0 || control(fd, F_SETFD, FD_CLOEXEC) != 0 ||
        control(fd, F_GETFD) != FD_CLOEXEC) return 3;
    char input[] = "data", output[8] = {0};
    if (write(fd, input, 4) != 4 || lseek(fd, 0, SEEK_SET) != 0 ||
        read(fd, output, 4) != 4 || strcmp(input, output)) return 4;
    if (close(fd) != 0) return 5;
    fd = create(argv[1], O_RDONLY);
    if (fd < 0 || close(fd) != 0 || unlink(argv[1]) != 0) return 6;
    return 0;
}
