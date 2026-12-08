#ifndef C2TC_TEST_STAT_EXPECTED_H
#define C2TC_TEST_STAT_EXPECTED_H

#include <stdint.h>
#include <sys/stat.h>

struct C2TCStatExpected {
    uint64_t st_dev;
    uint64_t st_ino;
    uint64_t st_nlink;
    uint32_t st_mode;
    uint32_t st_uid;
    uint32_t st_gid;
    uint64_t st_rdev;
    int64_t st_size;
    int64_t st_blksize;
    int64_t st_blocks;
    int64_t st_atime_seconds;
    int64_t st_mtime_seconds;
    int64_t st_ctime_seconds;
};

#endif
