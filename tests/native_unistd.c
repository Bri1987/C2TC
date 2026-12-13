#include <errno.h>
#include <stdlib.h>
#include <string.h>
#include <fcntl.h>
#include <unistd.h>
#include <sys/utsname.h>

int main(int argc, char **argv) {
    if (argc != 2) return 1;
    int fd = open(argv[1], O_CREAT | O_TRUNC | O_RDWR, 0600);
    if (fd < 0) return 2;
    ssize_t (*send)(int, const void *, size_t) = write;
    off_t (*seek)(int, off_t, int) = lseek;
    uid_t (*user)(void) = geteuid;
    if (send != &write || seek != &lseek || user != &geteuid || user() != geteuid()) return 3;
    unsigned char input[3] = {0, 255, 42}, output[3] = {0};
    if (send(fd, input, 3) != 3 || seek(fd, 0, SEEK_SET) != 0) return 4;
    if (read(fd, output, 3) != 3 || output[0] != 0 || output[1] != 255 || output[2] != 42) return 5;
    if (ftruncate(fd, 1) != 0 || lseek(fd, 0, SEEK_END) != 1 || isatty(fd) != 0) return 6;
    char hostname[256];
    if (gethostname(hostname, sizeof(hostname)) != 0 || close(fd) != 0 || unlink(argv[1]) != 0) return 7;
    if (rmdir(argv[1]) != -1) return 8;
    int descriptors[2];
    if (pipe(descriptors) != 0 || write(descriptors[1], input, 3) != 3 ||
        read(descriptors[0], output, 3) != 3 || output[1] != 255) return 9;
    if (close(descriptors[0]) != 0 || close(descriptors[1]) != 0) return 10;
    struct utsname system_info;
    if (uname(&system_info) != 0 || !system_info.sysname[0] || !system_info.machine[0]) return 11;
    char path[4096];
    if (getcwd(path, sizeof(path)) != path || path[0] != '/') return 12;
    char *cwd = getcwd(NULL, 0);
    if (!cwd || strcmp(cwd, path)) return 13;
    free(cwd);
    cwd = getcwd(NULL, sizeof(path));
    if (!cwd || strcmp(cwd, path)) return 14;
    cwd[sizeof(path) - 1] = 0;
    free(cwd);
    if (getcwd(path, 1) || errno != ERANGE) return 15;
    if (getcwd(path, 0) || errno != EINVAL) return 16;
    if (getcwd(NULL, 1) || errno != ERANGE) return 17;
    return 0;
}
