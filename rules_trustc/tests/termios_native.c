#include <termios.h>
#include <sys/ioctl.h>
#include <fcntl.h>
#include <unistd.h>
#include <stdio.h>

int main(void) {
    struct termios value = {0};
    value.c_iflag = 123;
    value.c_cc[NCCS - 1] = 7;
    struct termios copy = value;
    cc_t *last = &value.c_cc[NCCS - 1];
    *last = 9;
    struct winsize size = {0};
    size.ws_row = 24;
    struct winsize saved = size;
    size.ws_row = 40;
    int fd = open("/dev/null", O_RDONLY);
    if (fd < 0) return 1;
    int (*get_attributes)(int, struct termios *) = tcgetattr;
    int code = get_attributes(fd, &value);
    close(fd);
    printf("cc:%u:%u;rows:%u:%u;get:%d\n", (unsigned)copy.c_cc[NCCS - 1],
           (unsigned)*last, (unsigned)saved.ws_row, (unsigned)size.ws_row, code);
    return code != -1 || copy.c_cc[NCCS - 1] != 7 || *last != 9;
}
