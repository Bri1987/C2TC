#include <stdlib.h>
struct Packet { int value; int items[2]; };
int main(void) {
    struct Packet *packet = calloc(1, sizeof(struct Packet));
    int *alias = &packet->items[1];
    free(packet);
    return *alias;
}
