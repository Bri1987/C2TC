#include "stat_expected.h"
#include <stdlib.h>
#include <stddef.h>
#include <string.h>
#include <unistd.h>

int c2tc_stat_test_fill(struct stat *target) {
    char path[] = "/tmp/c2tc-stat-XXXXXX";
    int fd = mkstemp(path);
    if (fd < 0) return -1;
    unlink(path);
    int status = 0;
    if (write(fd, "abc", 3) != 3 || fstat(fd, target) != 0) status = -1;
    close(fd);
    return status;
}

// 独立 C 对照：按源声明提取原有 13 个字段，不调用被测方法。

void c2tc_stat_test_extract(const struct stat *source, struct C2TCStatExpected *target) {
    target->st_dev = (uint64_t)source->st_dev;
    target->st_ino = (uint64_t)source->st_ino;
    target->st_nlink = (uint64_t)source->st_nlink;
    target->st_mode = (uint32_t)source->st_mode;
    target->st_uid = (uint32_t)source->st_uid;
    target->st_gid = (uint32_t)source->st_gid;
    target->st_rdev = (uint64_t)source->st_rdev;
    target->st_size = (int64_t)source->st_size;
    target->st_blksize = (int64_t)source->st_blksize;
    target->st_blocks = (int64_t)source->st_blocks;
    target->st_atime_seconds = (int64_t)source->st_atim.tv_sec;
    target->st_mtime_seconds = (int64_t)source->st_mtim.tv_sec;
    target->st_ctime_seconds = (int64_t)source->st_ctim.tv_sec;
}
