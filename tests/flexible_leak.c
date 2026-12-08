#include <stdlib.h>
struct Packet { int length; int data[]; };
int main(void) { struct Packet *p = malloc(sizeof(struct Packet) + 2 * sizeof(int)); p->length = 2; p->data[1] = 3; return 0; }
