#include <termios.h>
#include <time.h>

int main(void) {
    /* 显式首字段零和隐式补零都沿用同一系统标量别名。 */
    struct termios terminal = {0};
    if (terminal.c_iflag || terminal.c_oflag || terminal.c_cflag || terminal.c_lflag ||
        terminal.c_line || terminal.c_ispeed || terminal.c_ospeed ||
        terminal.c_cc[0] || terminal.c_cc[NCCS - 1]) return 1;
    tcflag_t flags = 7;
    const tcflag_t copied_flags = flags;
    terminal.c_iflag = copied_flags;
    if (terminal.c_iflag != 7) return 2;

    /* clockid_t 穿过 __clockid_t 后仍是原生 int；直调和函数取址保持同一签名。 */
    clockid_t clock = CLOCK_REALTIME;
    struct timespec realtime = {0};
    if (clock_gettime(CLOCK_REALTIME, &realtime) != 0) return 3;
    int (*now)(clockid_t, struct timespec *) = clock_gettime;
    if (now(clock, &realtime) != 0) return 4;
    return realtime.tv_nsec < 0 || realtime.tv_nsec >= 1000000000L;
}
