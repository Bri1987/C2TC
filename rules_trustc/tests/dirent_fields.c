#include <dirent.h>
#include <stdint.h>
#include <stdio.h>

/* A 24-byte native record ends exactly at a protected page. */
int main(void) {
    DIR *dir = opendir("guard");
    if (!dir) return 1;
    struct dirent *first = readdir(dir);
    if (!first || first->d_ino != 41 || first->d_off != 7 ||
        first->d_reclen != 24 || first->d_type != DT_REG || first->d_name[1] != 0) return 2;
    struct dirent *second = readdir(dir);
    if (first != second || first->d_name[0] != 'b') return 3;
    first->d_ino = 99;
    ++first->d_ino; first->d_off += 2;
    if (second->d_ino != 100 || second->d_off != 9) return 6;
    first->d_ino = 99;
    first->d_type = DT_DIR;
    first->d_reclen = UINT16_MAX;
    first->d_name[0] = 'z';
    if (second->d_ino != 99 || second->d_type != DT_DIR ||
        second->d_reclen != UINT16_MAX || second->d_name[0] != 'z') return 4;
    printf("fields:1:1:1\n");
    closedir(dir);
    dir = opendir("dual"); if (!dir) return 7;
    first = readdir(dir); second = readdir(dir);
    if (!first || !second || first == second || first->d_name[0] != 'a' || second->d_name[0] != 'b') return 8;
    closedir(dir);
    printf("different:1:1\n");
    return 0;
}
