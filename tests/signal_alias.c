#include <signal.h>

/* 对应上游 820eb222 的 fn_ptr.cpp 新增片段，使用 C 验证同一 sig_t 别名。 */
typedef sig_t Handler;
static int total;
static sig_t empty;

static void add_to_total(int value) { total += value; }
static Handler identity(Handler handler) { return handler; }

int main(void) {
    sig_t handler = add_to_total;
    Handler copy = identity(handler);
    if (empty != 0 || !handler || copy != handler) return 1;
    handler(2);
    copy(3);
    if (total != 5) return 2;
    handler = 0;
    if (handler) return 3;
    return 0;
}
