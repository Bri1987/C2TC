#include <dirent.h>
int main(void) {
    struct dirent entry = { .d_ino = 41, .d_name = {'a', 0} };
    struct dirent copy = entry;
    struct dirent text = { .d_name = "abc" };
    struct local { char text[4]; int values[2]; } local = { "xy", {7, 8} };
    return copy.d_ino == 41 && copy.d_name[0] == 'a' && copy.d_name[1] == 0 &&
           text.d_name[2] == 'c' && text.d_name[3] == 0 &&
           local.text[1] == 'y' && local.values[1] == 8 ? 0 : 1;
}
