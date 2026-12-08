#include <stddef.h>
struct Pair { int x, y; };
struct Frame { int lead; int *pointer; struct Pair inner; int items[3]; int tail; };
struct Numeric { unsigned char byte; short scaled; _Bool truth; double fraction; };
static struct Frame *locate(struct Frame *frame, int *calls) {
    ++*calls;
    return frame;
}
static int advance_tail(struct Frame *frame, int observed) {
    frame->tail = observed + 1;
    return frame->tail;
}
static int *escape(int *external) {
    struct Frame local = {1, external, {3, 4}, {5, 6, 7}, 8};
    return local.pointer;
}
int main(void) {
    int external = 2;
    struct Frame object = {1, &external, {3, 4}, {5, 6, 7}, 8};
    struct Frame *parent = &object;
    int *lead = &parent->lead, *nested = &object.inner.y, *tail = &object.tail;
    *lead += 10; *nested += 20; *tail += 30;
    if (object.lead != 11 || object.inner.y != 24 || object.tail != 38) return 1;
    int *elements = parent->items;
    elements[1] = 60;
    if (object.items[1] != 60 || *(elements + 2) != 7) return 2;
    struct Pair *inner = &parent->inner;
    inner->x = 33;
    if (object.inner.x != 33) return 3;
    struct Frame replacement = {2, &external, {4, 5}, {8, 9, 10}, 11};
    object = replacement;
    if (*lead != 2 || *nested != 5 || *tail != 11 || elements[1] != 9) return 4;
    int **slot = &parent->pointer;
    **slot = 12;
    if (external != 12 || escape(&external) != &external) return 5;
    /* 字段读取只求值父表达式一次，借用须在被调函数写回前结束。 */
    int calls = 0;
    if (advance_tail(parent, locate(parent, &calls)->tail) != 12 || calls != 1) return 6;
    /* 字段写入/自增只定位一次；RHS 中的父对象访问先完成，不跨调用持有借用。 */
    calls = 0;
    locate(parent, &calls)->tail = advance_tail(parent, 20);
    if (calls != 1 || parent->tail != 21) return 7;
    locate(parent, &calls)->tail += 2;
    int old = locate(parent, &calls)->tail++;
    int written = (locate(parent, &calls)->tail = 31);
    if (calls != 4 || old != 23 || written != 31 || parent->tail != 31) return 8;
    locate(parent, &calls)->tail += advance_tail(parent, 40);
    if (calls != 5 || parent->tail != 82) return 9;
    /* 立即更新仍使用 C 的计算类型：窄整数先提升，浮点计算后再窄化，Bool 规范化。 */
    struct Numeric numeric = {250, 2, 0, 1.5};
    struct Numeric *numbers = &numeric;
    numbers->byte += 10; numbers->scaled *= 1.9; numbers->truth += 2;
    numbers->fraction += 2;
    if (numbers->byte != 4 || numbers->scaled != 3 || numbers->truth != 1 || numbers->fraction != 3.5) return 10;
    unsigned char bytes[2] = {250, 4}; unsigned char *items = bytes;
    items[0] += 10; items[1] ^= 3;
    if (bytes[0] != 4 || bytes[1] != 7) return 11;
    parent->inner.x += 3; parent->items[1] += 2;
    if (parent->inner.x != 7 || parent->items[1] != 11) return 12;
    /* 前后缀返回、字段/元素/裸解引用的位置分流和整数回绕都沿用原 helper。 */
    numbers->byte = 255;
    unsigned char before = numbers->byte++;
    unsigned char after = --numbers->byte;
    if (before != 255 || after != 255 || numbers->byte != 255) return 13;
    double fraction_before = numbers->fraction--;
    double fraction_after = ++numbers->fraction;
    if (fraction_before != 3.5 || fraction_after != 3.5) return 14;
    unsigned char element_before = items[0]++;
    unsigned char element_after = --items[0];
    if (element_before != 4 || element_after != 4 || items[0] != 4) return 15;
    int pointed_before = (*tail)++;
    int pointed_after = --*tail;
    if (pointed_before != 82 || pointed_after != 82) return 16;
    int nested_before = parent->inner.x++;
    int array_after = --parent->items[1];
    if (nested_before != 7 || parent->inner.x != 8 || array_after != 10) return 17;
    int evaluated_before = calls;
    int evaluated_value = --locate(parent, &calls)->tail;
    if (calls != evaluated_before + 1 || evaluated_value != 81 || *tail != 81) return 18;
    /* 复合赋值的结果在提升/窄化后返回；RHS 仍先完成，位置只求值一次。 */
    unsigned char narrow_result = (numbers->byte += 2);
    short scaled_result = (numbers->scaled *= 1.9);
    int truth_result = (numbers->truth += 2);
    if (narrow_result != 1 || numbers->byte != 1 || scaled_result != 5 || truth_result != 1) return 19;
    evaluated_before = calls;
    int compound_result = (locate(parent, &calls)->tail += advance_tail(parent, 90));
    int array_result = (parent->items[1] ^= 3);
    if (calls != evaluated_before + 1 || compound_result != 182 || *tail != 182 || array_result != 9) return 20;
    /* 读取整个记录仍克隆值，字段位置继续投影原数组，不能共享读取副本。 */
    struct Pair records[2] = {{10, 11}, {20, 21}};
    struct Pair *record_pointer = records;
    struct Pair record_copy = record_pointer[1];
    ++record_copy.x;
    if (record_copy.x != 21 || record_pointer[1].x != 20 || records[1].y != 21) return 21;
    int other = 55;
    struct Frame table[2] = {{.pointer = &external}, {.pointer = &other}};
    int index = 0;
    int *first = NULL, *second = NULL;
    (first = table[index++].pointer, second = table[index].pointer);
    if (index != 1 || first != &external || second != &other || *second != 55)
        return 40;
    return 0;
}
