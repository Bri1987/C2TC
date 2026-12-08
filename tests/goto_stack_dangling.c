#ifndef GOTO_MODE
#define GOTO_MODE 0
#endif

/* 只执行受检转译：goto 必须结束离开作用域的 Value 生命周期。 */
int main(void) {
    int *escaped = 0;
    for (int i = 0; i < 1; ++i) {
        int local = 7;
        escaped = &local;
        if (GOTO_MODE == 0) goto out;
        while (1) {
            int inner = 9;
            escaped = &inner;
            if (GOTO_MODE == 1) goto out;
            switch (0) {
            case 0: {
                int leaf = 11;
                escaped = &leaf;
                goto inner_out;
            }
            }
        inner_out:
            goto out;
        }
    }
out:
    return *escaped;
}
