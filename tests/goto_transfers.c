#include <assert.h>
#include <stdlib.h>

/* 对照原状态机宏的嵌套退出、回跳、流出和源变量存活契约。 */
static int nested(int mode) {
    int result = 0;
    for (int i = 0; i < 5; ++i) {
        int *value = malloc(sizeof(int));
        *value = i;
        if (i == 1) {
            free(value);
            continue;
        }
    again:
        switch (i) {
        retry:
        case 0:
            result += *value + 1;
            if (result < 2) goto retry;
            break;
        case 2:
            free(value);
            continue;
        default:
            result += *value;
            break;
        }
        free(value);
        if (mode && i == 3) goto out;
        if (i == 3) break;
        if (result < 0) goto again;
    }
    result += 100;
out:
    return result;
}

static int nested_exit(void) {
    int result = 0;
    do {
        while (result < 3) {
            ++result;
        inner:
            if (result == 2) goto done;
            if (result < 0) goto inner;
            continue;
        }
        result += 100;
    } while (0);
done:
    return result;
}

static int source_lifetime(void) {
    int local = 7;
    int *alias = &local;
    goto use;
    local = 99;
use:
    return *alias;
}

static int array_lifetime(void) {
    char text[5] = "wxyz";
    char *alias = text;
    int matrix[2][2] = {{1, 2}, {3, 4}};
    int *element = &matrix[1][0];
    goto use;
    text[0] = 'a';
use:
    return alias[0] + *element;
}

static int do_control(void) {
    int count = 0, result = 0;
    do {
        ++count;
    again:
        if (count == 2) continue;
        if (count == 4) break;
        result += count;
        if (result < 0) goto again;
    } while (count < 10);
    return result;
}

int main(void) {
    assert(nested(0) == 105);
    assert(nested(1) == 5);
    assert(nested_exit() == 2);
    assert(source_lifetime() == 7);
    assert(array_lifetime() == 'w' + 3);
    assert(do_control() == 4);
    return 0;
}
