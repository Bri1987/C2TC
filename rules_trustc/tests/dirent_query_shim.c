#define _GNU_SOURCE
#include <dirent.h>
#include <errno.h>
#include <stddef.h>
#include <string.h>
#include <sys/mman.h>
#include <unistd.h>

static unsigned char handle;
static struct dirent entry, other_entry;
static int dual_mode;
static unsigned position;
static void *guard_pages;
static size_t page_size;

DIR *__wrap_opendir(const char *path) {
    dual_mode = path[0] == 'd';
    if (path[0] == 'g') {
        page_size = (size_t)sysconf(_SC_PAGESIZE);
        guard_pages = mmap(NULL, 2 * page_size, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
        if (guard_pages == MAP_FAILED) { guard_pages = NULL; return NULL; }
        if (mprotect((unsigned char *)guard_pages + page_size, page_size, PROT_NONE)) return NULL;
    }
    position = 0;
    errno = EAGAIN;
    return (DIR *)&handle;
}

struct dirent *__wrap_readdir(DIR *dir) {
    if (dir != (DIR *)&handle || position == 3) {
        errno = EIO;
        return NULL;
    }
    if (guard_pages != NULL) {
        if (position == 2) { errno = EIO; return NULL; }
        struct dirent *short_entry = (struct dirent *)((unsigned char *)guard_pages + page_size - 24);
        memset(short_entry, 0, 24);
        short_entry->d_ino = 41; short_entry->d_off = 7;
        short_entry->d_reclen = 24; short_entry->d_type = DT_REG;
        short_entry->d_name[0] = position++ == 0 ? 'a' : 'b';
        errno = E2BIG; return short_entry;
    }
    struct dirent *selected = dual_mode && position == 1 ? &other_entry : &entry;
    memset(selected, 0xa5, sizeof(*selected));
    selected->d_ino = 41;
    selected->d_off = 7;
    selected->d_reclen = offsetof(struct dirent, d_name) + 2;
    selected->d_type = DT_REG;
    if (position == 2) {
        memset(selected->d_name, 'x', sizeof(selected->d_name) - 1);
        selected->d_name[sizeof(selected->d_name) - 1] = 0;
        selected->d_reclen = sizeof(*selected);
    } else {
        selected->d_name[0] = position == 0 ? 'a' : 'b';
        selected->d_name[1] = 0;
    }
    ++position;
    errno = E2BIG;
    return selected;
}

int __wrap_closedir(DIR *dir) {
    (void)dir;
    if (guard_pages != NULL) { munmap(guard_pages, 2 * page_size); guard_pages = NULL; }
    errno = EBADF;
    return -1;
}
