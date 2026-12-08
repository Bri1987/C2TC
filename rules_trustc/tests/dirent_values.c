#include <dirent.h>
#include <stdio.h>

int main(void) {
    struct dirent entry = {0};
    entry.d_ino = 41;
    entry.d_name[0] = 'a'; entry.d_name[1] = 0;
    struct dirent copy = entry;
    copy.d_name[0] = 'b';
    struct dirent *pointer = &entry;
    char *name = pointer->d_name;
    if (entry.d_name[0] != 'a' || copy.d_name[0] != 'b' || name[1] != 0) return 1;
    name[0] = 'z';
    if (entry.d_name[0] != 'z' || pointer->d_ino != 41) return 2;
    printf("values:1:1:1\n");
    return 0;
}
