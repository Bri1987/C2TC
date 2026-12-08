#include <poll.h>
#include <pwd.h>
#include <sys/time.h>
#include <time.h>
#include <stddef.h>
#include <string.h>
#include <netinet/in.h>
#include <sys/ioctl.h>

typedef struct timeval Clock;
struct ClockPair { Clock wall; struct timespec precise; };
static Clock persistent = {11, 13};
static Clock make_clock(long seconds) { Clock value = {seconds, 17}; return value; }
static struct ClockPair copy_clocks(struct ClockPair value) { return value; }
struct NativeNumbers { struct pollfd descriptor; struct in_addr address; struct winsize window; };
static struct NativeNumbers copy_numbers(struct NativeNumbers value) { return value; }

int main(void) {
    struct passwd user = {0};
    struct pollfd event = {.fd = -1, .events = POLLIN};
    struct timeval tick = {2, 3};
    Clock alias = {.tv_sec = 5, .tv_usec = 7};
    if (user.pw_name || user.pw_passwd || user.pw_uid || user.pw_gid ||
        user.pw_gecos || user.pw_dir || user.pw_shell) return 1;
    if (event.fd != -1 || event.events != POLLIN || event.revents != 0) return 2;
    if (tick.tv_sec != 2 || tick.tv_usec != 3 ||
        alias.tv_sec != 5 || alias.tv_usec != 7) return 3;
    struct pollfd copied = event;
    if (copied.fd != -1 || copied.events != POLLIN) return 4;
    Clock made = make_clock(19), stored = persistent;
    struct ClockPair first = {made, {23, 29}}, second = copy_clocks(first);
    made.tv_sec = 31;
    long *part = &second.wall.tv_usec;
    *part = 37;
    if (first.wall.tv_sec != 19 || first.wall.tv_usec != 17 ||
        second.wall.tv_sec != 19 || second.wall.tv_usec != 37 ||
        second.precise.tv_sec != 23 || second.precise.tv_nsec != 29 ||
        stored.tv_sec != 11 || stored.tv_usec != 13) return 5;
    Clock view = {41, 43};
    unsigned char *bytes = (unsigned char *)&view;
    long update = 47;
    memcpy(bytes + offsetof(Clock, tv_usec), &update, sizeof(update));
    if (view.tv_sec != 41 || view.tv_usec != 47) return 6;
    struct NativeNumbers numbers = {{-1, -3, 5}, {0x01020304U}, {65535, 80, 640, 480}};
    struct NativeNumbers other = copy_numbers(numbers);
    unsigned int *address = &other.address.s_addr;
    *address = 0x10203040U;
    unsigned short rows = 24;
    unsigned char *window = (unsigned char *)&other.window;
    memcpy(window + offsetof(struct winsize, ws_row), &rows, sizeof(rows));
    if (numbers.address.s_addr != 0x01020304U || numbers.window.ws_row != 65535 ||
        other.address.s_addr != 0x10203040U || other.window.ws_row != 24 ||
        other.window.ws_col != 80 || other.window.ws_xpixel != 640 ||
        other.window.ws_ypixel != 480 || other.descriptor.fd != -1 ||
        other.descriptor.events != -3 || other.descriptor.revents != 5) return 7;
    return 0;
}
