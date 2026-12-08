#include <stdlib.h>

/* 无清理依赖的跳转保留 C 表达；受检地址和复合字面量仍走状态机。 */
static int forward(int mode) {
    int value = 0;
    if (mode) goto error;
    value = 3;
    goto out;
error:
    value = -1;
out:
    return value;
}
static int chain(int mode) {
    int result = 0;
    if (mode) goto first;
    ++result;
first:
second:
    result += 2;
    if (!mode) goto end;
    result += 4;
end:
    return result;
}
static int forward_switch(int mode) {
    int result = 0;
    switch (mode) {
    case 0: goto entry;
    case 1:
entry:
    case 2: result += 3; break;
    default: result = 9;
    }
    return result;
}
#define FORWARD_MARK(label) goto label; result = 99; label:
static int macro_forward(void) {
    int result = 3;
    FORWARD_MARK(T)
    result += 2;
    return result;
}
#define BACKWARD_MARK(label) label: count += 1; if (count < 3) goto label
static int macro_backward(void) {
    int count = 0;
    BACKWARD_MARK(T);
    return count;
}
static int backward(void) {
    int count = 0;
again:
    ++count;
    if (count < 3) goto again;
    return count;
}
static int skipped_init(void) {
    goto use;
    int value = 20;
use:
    value = 9;
    return value;
}
static int boxed(void) {
    int value = 7;
    int *alias = &value;
    goto use;
use:
    *alias += 1;
    return value;
}
static int compound(void) {
    int value = (int){7};
    goto use;
use:
    return value;
}
static int *forward_owned_return(int ok) {
    int *item = malloc(sizeof(*item));
    if (item == NULL) goto fail;
    if (!ok) goto fail;
    *item = 42;
    return item;
fail:
    free(item);
    return NULL;
}
int main(void) {
    if (forward(0) != 3 || forward(1) != -1) return 1;
    if (chain(0) != 3 || chain(1) != 6) return 2;
    for (int mode = 0; mode < 4; ++mode)
        if (forward_switch(mode) != (mode < 3 ? 3 : 9)) return 3;
    if (macro_forward() != 5 || macro_backward() != 3 || backward() != 3 ||
        skipped_init() != 9 || boxed() != 8 || compound() != 7) return 4;
    if (forward_owned_return(0) != NULL) return 5;
    int *item = forward_owned_return(1);
    if (item == NULL || *item != 42) return 6;
    free(item);
    return 0;
}
