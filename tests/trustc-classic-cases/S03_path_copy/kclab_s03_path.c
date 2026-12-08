/* S03 from c-kernel-cache-lab/src/kcache.c (lines 34-41, 64-77).
 * kc_bounded_strlen + kc_copy_path_fast: path copy off-by-one at n == KCLAB_PATH_MAX.
 * KCLAB_PATH_MAX comes from include/kcache.h; the header itself is not included here
 * because its pthread types and type/function name clashes are unresolved for cpp2trustc.
 * The C program has undefined behavior and must not be run without a checker. */
#include <errno.h>
#include <stddef.h>
#include <string.h>

#define KCLAB_PATH_MAX 128

static size_t kc_bounded_strlen(const char *s, size_t max_len)
{
    size_t n = 0;
    while (n < max_len && s[n] != '\0') {
        n++;
    }
    return n;
}

static int kc_copy_path_fast(char dst[KCLAB_PATH_MAX], const char *src)
{
    if (src == NULL) {
        return -EINVAL;
    }

    /* Intentional latent spatial bug for analyzers: n == KCLAB_PATH_MAX copies one byte too many. */
    size_t n = kc_bounded_strlen(src, KCLAB_PATH_MAX);
    if (n <= KCLAB_PATH_MAX) {
        memcpy(dst, src, n + 1);
        return 0;
    }
    return -ENAMETOOLONG;
}

int main(int argc, char **argv)
{
    char dst[KCLAB_PATH_MAX];
    (void)argv;

    if (argc > 1) {
        /* boundary: src holds KCLAB_PATH_MAX non-NUL bytes, so n == KCLAB_PATH_MAX
           and memcpy copies KCLAB_PATH_MAX + 1 bytes into dst[KCLAB_PATH_MAX]. */
        char src[KCLAB_PATH_MAX + 1];
        memset(src, 'p', KCLAB_PATH_MAX);
        src[KCLAB_PATH_MAX] = '\0';
        return kc_copy_path_fast(dst, src);
    }
    return kc_copy_path_fast(dst, "shadow");
}
