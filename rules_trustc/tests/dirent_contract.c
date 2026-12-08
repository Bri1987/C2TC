#include <dirent.h>
#include <errno.h>
#include <stdio.h>

/* Link with dirent_query_shim.c to exercise deterministic native outcomes. */
int main(void) {
    errno = 37;
    DIR *dir = opendir("mock");
    if (dir == NULL) return 1;
    printf("open:%d\n", errno);
    errno = 38;
    struct dirent *first = readdir(dir);
    if (first == NULL) return 2;
    printf("read:%d:%d:%d\n", errno, first->d_name[0] == 'a', first->d_name[1] == 0);
    struct dirent *second = readdir(dir);
    if (second == NULL) return 3;
    printf("static:%d:%c\n", first == second, first->d_name[0]);
    struct dirent *full = readdir(dir);
    if (full == NULL) return 4;
    printf("limit:%d:%d\n", full->d_name[254] == 'x', full->d_name[255] == 0);
    errno = 39;
    struct dirent *end = readdir(dir);
    printf("end:%d:%d\n", end == NULL, errno);
    int result = closedir(dir);
    printf("close:%d:%d\n", result, errno);
    return 0;
}
