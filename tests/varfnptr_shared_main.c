#include <stdio.h>
extern int (*shared_printer(int native))(const char *, ...);
int main(void) {
    int (*local)(const char *, ...) = printf;
    int (*other)(const char *, ...) = shared_printer(1);
    if (local != other) return 1;
    int (*custom)(const char *, ...) = shared_printer(0);
    if (custom == local || custom("", 5) != 10) return 2;
    return other("shared:%d\n", 7) != 9;
}
