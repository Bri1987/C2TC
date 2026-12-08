#include <stdlib.h>
struct Packet { int length; int data[]; };
int main(void) { struct Packet *p = calloc(1, sizeof(struct Packet) + 2 * sizeof(int)); return p->data[2]; }
