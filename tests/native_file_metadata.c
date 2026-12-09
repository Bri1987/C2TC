#define _GNU_SOURCE
#include <errno.h>
#include <fcntl.h>
#include <stddef.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

int main(void) {
    struct stat by_fd;
    const char *path = "c2tc-stat-timestamps";
    int fd = open(path, O_RDWR | O_CREAT | O_EXCL, 0600);
    if (fd < 0) return 4;
    struct timespec timestamps[2];
    memset(timestamps, 0, sizeof(timestamps));
    timestamps[0].tv_nsec = UTIME_OMIT;
    timestamps[1].tv_sec = 946684800;
    timestamps[1].tv_nsec = 123456789;
    int status = 0;
    if (utimensat(AT_FDCWD, path, timestamps, 0) != 0 ||
        chown(path, (uid_t)-1, (gid_t)-1) != 0 ||
        chmod(path, 0640) != 0 ||
        fstat(fd, &by_fd) != 0 ||
        (by_fd.st_mode & 0777) != 0640 ||
        by_fd.st_mtime != 946684800 || by_fd.st_mtim.tv_nsec != 123456789)
        status = 5;
    if (utimensat(AT_FDCWD, path, NULL, 0) != 0) status = 6;
    close(fd);
    if (unlink(path) != 0) status = 7;
    if (utimensat(AT_FDCWD, path, NULL, 0) != -1 || errno != ENOENT)
        status = 8;
    if (chown(path, (uid_t)-1, (gid_t)-1) != -1 || errno != ENOENT)
        status = 9;
    return status;
}
