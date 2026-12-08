#include <dirent.h>
#include <stdio.h>

int main(void) {
    DIR *(*open_dir)(const char *) = opendir;
    struct dirent *(*read_dir)(DIR *) = readdir;
    int (*close_dir)(DIR *) = closedir;
    DIR *dir = open_dir(".");
    if (dir == NULL) return 1;
    struct dirent *entry = read_dir(dir);
    if (entry == NULL) return 2;
    int has_name = entry->d_name[0] != 0;
    printf("directory:%d:%d\n", has_name, close_dir(dir) == 0);
    return 0;
}
