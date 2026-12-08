#include <sys/stat.h>

int main(void) {
    struct stat value = {0};
    return value.st_size != 0;
}
