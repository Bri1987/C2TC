#include <stddef.h>
#include <stdlib.h>
#include <string.h>
struct Pair { int x, y; };
struct Packet { unsigned char lead; unsigned int value; int items[2]; struct Pair pairs[2]; unsigned short tail; };
struct Flat { unsigned char lead; unsigned int value; int items[2]; struct Pair pairs[2]; unsigned short tail; };
struct Grid { int cells[2][2]; };
int main(void) {
    struct Packet packet = {1, 23, {4, 5}, {{6, 7}, {8, 9}}, 10};
    unsigned char *bytes = malloc(sizeof(packet));
    if (!bytes) return 7;
    memcpy(bytes, &packet, sizeof(packet));
    struct Packet *view = (struct Packet *)bytes;
    if (view->value != 23 || view->items[1] != 5 || view->pairs[1].y != 9) return 1;
    struct Packet copied = *view;
    copied.items[0] = 40;
    copied.pairs[0].x = 60;
    copied.tail = 11;
    *view = copied;
    if (view->items[0] != 40 || view->pairs[0].x != 60 || view->tail != 11) return 2;
    if (packet.items[0] != 4 || packet.pairs[0].x != 6 || packet.tail != 10) return 3;
    struct Pair *inside = &view->pairs[1];
    inside->x = 80;
    if (view->pairs[1].x != 80) return 4;
    void *erased = &packet;
    unsigned char *source = erased;
    unsigned char changed = 2;
    source[0] = changed;
    if (packet.lead != 2 || packet.value != 23) return 5;
    struct Flat other = {0};
    memcpy(&other, &packet, sizeof(other));
    if (other.value != 23 || other.pairs[1].y != 9) return 6;
    struct Packet output = {0};
    memcpy(&output, bytes, sizeof(output));
    struct Grid grid = {{{1, 2}, {3, 4}}}, grid_copy = {0};
    memcpy(&grid_copy, &grid, sizeof(grid));
    if (memcmp(&grid, &grid_copy, sizeof(grid))) return 8;
    view->value += 5;
    view->items[1] ^= 3;
    if (view->value != 28 || view->items[1] != 6 || view->pairs[1].x != 80 || view->tail != 11) return 9;
    /* 使用结果的前后缀也须结束快照、完成写回，再把旧值/新值交给外层。 */
    unsigned int before = view->value++;
    int after = --view->items[1];
    if (before != 28 || view->value != 29 || after != 5 || view->items[1] != 5 || view->pairs[1].x != 80 || view->tail != 11) return 10;
    unsigned int compound_result = (view->value += 3);
    int element_result = (view->items[1] ^= 3);
    if (compound_result != 32 || view->value != 32 || element_result != 6 || view->items[1] != 6 || view->pairs[1].x != 80 || view->tail != 11) return 11;
    /* 局部字节 Ptr 的负索引更新仍保留源根、解码与写回规则。 */
    unsigned char *next_byte = source + 1;
    unsigned char byte_before = next_byte[-1]++;
    unsigned char byte_result = (next_byte[-1] += 2);
    --next_byte[-1];
    if (byte_before != 2 || byte_result != 5 || packet.lead != 4 || packet.value != 23) return 12;
    /* 直接解引用同一字节视图：回调结束后完成原根写回，再交出运算结果。 */
    unsigned char deref_before = (*source)++;
    unsigned char deref_result = (*source += 2);
    --*source;
    if (deref_before != 4 || deref_result != 7 || *source != 6 || packet.lead != 6 || packet.value != 23) return 13;
    /* 简单字节写沿用同一 Ptr::write/write_at 的重解释与写回实现。 */
    source[0] = 8;
    *source = 9;
    if (packet.lead != 9 || packet.value != 23 || *source != 9) return 14;
    /* 显式及真实 memcpy 参数的局部记录 Ptr 擦除均保留源 C 布局。 */
    struct Packet *packet_pointer = &packet;
    void *local_erased = (void *)packet_pointer;
    struct Packet layout_copy = {0};
    struct Packet *copy_pointer = &layout_copy;
    memcpy(copy_pointer, packet_pointer, sizeof(packet));
    if (layout_copy.lead != 9 || layout_copy.value != 23 || layout_copy.items[1] != 5 || layout_copy.pairs[1].y != 9 || layout_copy.tail != 10) return 15;
    struct Packet *local_restored = local_erased;
    local_restored->items[1] = 77;
    if (packet.items[1] != 77 || layout_copy.items[1] != 5 || packet.tail != 10) return 16;
    free(bytes);
    return output.items[0] != 40 || output.pairs[1].x != 80 || output.tail != 11;
}
