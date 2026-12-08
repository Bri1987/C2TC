#define _GNU_SOURCE
#include <fcntl.h>
#include <stddef.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

int main(void) {
    struct stat value;
    memset(&value, 0, sizeof(value));
    value.st_mtim.tv_sec = 7;
    value.st_mtim.tv_nsec = 123456789;
    struct stat copy = value;
    time_t *seconds = &value.st_mtime;
    *seconds = -42;
    struct timespec *timestamp = &value.st_mtim;
    timestamp->tv_nsec = 7654321;
    unsigned char *bytes = (unsigned char *)&copy;
    printf("record:%ld:%ld;copy:%ld:%ld;byte:%u\n",
           (long)value.st_mtime, (long)value.st_mtim.tv_nsec,
           (long)copy.st_mtime, (long)copy.st_mtim.tv_nsec,
           (unsigned)bytes[offsetof(struct stat, st_mtim.tv_nsec)]);
    int (*query)(const char *, struct stat *) = stat;
    struct stat by_path, by_fd;
    if (query("/dev/null", &by_path) != 0) return 1;
    int fd = open("/dev/null", O_RDONLY);
    if (fd < 0) return 2;
    int result = fstat(fd, &by_fd);
    close(fd);
    if (result != 0 || by_path.st_ino != by_fd.st_ino ||
        by_path.st_mtim.tv_nsec != by_fd.st_mtim.tv_nsec) return 3;
    printf("native:%d\n", S_ISCHR(by_path.st_mode) != 0);
    return 0;
}
