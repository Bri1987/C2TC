#include <netinet/in.h>
#include <stdlib.h>
#include <stdio.h>

static int calls;
static struct in6_addr *choose(struct in6_addr *value) { ++calls; return value; }
struct Holder { struct in6_addr address; unsigned int tail; };

int main(void) {
    struct in_addr v4; v4.s_addr = 0x01020304;
    struct in_addr copy = v4; v4.s_addr = 9;
    printf("v4:%u:%u:%zu\n", copy.s_addr, v4.s_addr, sizeof(copy));
    struct in6_addr address;
    for (int i = 0; i < 16; ++i) address.s6_addr[i] = (unsigned char)i;
    unsigned char *view = choose(&address)->s6_addr;
    unsigned char *same = &address.s6_addr[0];
    view[15] = 77;
    printf("v6:%d:%d:%u:%u:%zu\n", calls, view == same, view[0], address.s6_addr[15], sizeof(address));
    struct in6_addr array[2];
    for (int i = 0; i < 2; ++i)
        for (int j = 0; j < 16; ++j) array[i].s6_addr[j] = (unsigned char)(i * 20 + j);
    unsigned char *last = array[1].s6_addr;
    last[0] = 55;
    printf("array:%u:%u:%u\n", array[0].s6_addr[15], array[1].s6_addr[0], last[15]);
    struct Holder holder; holder.tail = 123;
    for (int i = 0; i < 16; ++i) holder.address.s6_addr[i] = (unsigned char)(i + 60);
    unsigned char *nested = holder.address.s6_addr;
    nested[15] = 88;
    printf("nested:%u:%u:%u\n", holder.tail, nested[0], holder.address.s6_addr[15]);
    struct in6_addr *heap = malloc(sizeof(*heap));
    if (!heap) return 1;
    unsigned char *first = heap->s6_addr;
    for (int i = 0; i < 16; ++i) first[i] = (unsigned char)(i + 90);
    printf("heap:%u:%u:%d\n", heap->s6_addr[0], first[15], (void *)first == (void *)heap);
    free(first);
    return 0;
}
