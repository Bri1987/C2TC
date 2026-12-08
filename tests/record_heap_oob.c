#include <stdlib.h>
struct Packet { int value; int items[2]; };
int main(void) {
    struct Packet *packet = calloc(1, sizeof(struct Packet));
    int value = packet[1].value;
    free(packet);
    return value;
}
