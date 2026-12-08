#include <dirent.h>
int main(void) {
    struct dirent entry = {0};
    char (*array)[sizeof(entry.d_name)] = &entry.d_name;
    (*array)[0] = 'a';
    return entry.d_name[0] == 'a' && (*array)[1] == 0 ? 0 : 1;
}
