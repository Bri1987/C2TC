#include <stdlib.h>
struct Packet { int value; };
int main(void) {
    struct Packet *packet = calloc(1, sizeof(*packet));
    packet->value = 3;
    free(packet);
    /* 使用后缀结果的立即回调仍须拒绝悬垂根，不能直接取得字段地址。 */
    int before = packet->value++;
    return before;
}
