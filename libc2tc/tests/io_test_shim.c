#include <stdlib.h>
#include <stdio.h>
#include <unistd.h>

int c2tc_io_test_open(void) {
    char path[] = "/tmp/c2tc-io-XXXXXX";
    int fd = mkstemp(path);
    if (fd >= 0) unlink(path);
    return fd;
}

int c2tc_io_test_rewind(int fd) {
    return lseek(fd, 0, SEEK_SET) < 0 ? -1 : 0;
}

FILE *c2tc_io_test_tmpfile(void) { return tmpfile(); }
void c2tc_io_test_rewind_file(FILE *stream) { rewind(stream); }
int c2tc_io_test_close_file(FILE *stream) { return fclose(stream); }

const char *c2tc_io_test_path(void) {
    static char path[64];
    const char pattern[] = "/tmp/c2tc-cfile-XXXXXX";
    for (size_t i = 0; i < sizeof(pattern); ++i) path[i] = pattern[i];
    int fd = mkstemp(path);
    if (fd < 0) return NULL;
    close(fd); unlink(path); return path;
}

// The hook runs inside the native call boundary. Once it runs, the wrapper
// does not touch the FILE, even if the tested close or reopen unexpectedly succeeds.
static void (*io_hook)(void *, int);
static void *io_context;
static int io_reopen;

void c2tc_io_test_set_hook(void *context, void (*hook)(void *, int), int reopen) {
    io_context = context;
    io_hook = hook;
    io_reopen = reopen;
}

static int c2tc_io_test_run_hook(void) {
    if (io_hook == NULL) return 0;
    void (*hook)(void *, int) = io_hook;
    io_hook = NULL;
    hook(io_context, io_reopen);
    return 1;
}

size_t __real_fread(void *, size_t, size_t, FILE *);
size_t __real_fwrite(const void *, size_t, size_t, FILE *);

size_t __wrap_fread(void *dst, size_t width, size_t count, FILE *stream) {
    if (c2tc_io_test_run_hook()) return 0;
    return __real_fread(dst, width, count, stream);
}

size_t __wrap_fwrite(const void *src, size_t width, size_t count, FILE *stream) {
    if (c2tc_io_test_run_hook()) return 0;
    return __real_fwrite(src, width, count, stream);
}
