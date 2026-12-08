#include <stdlib.h>
struct Packet { int value; };
int main(void) {
    struct Packet *packet = calloc(1, sizeof(*packet));
    packet->value = 3;
    free(packet);
    /* 只运行受检目标：字段位置的精简不能绕过释放后的写入检查。 */
    packet->value += 7;
    return 0;
}
