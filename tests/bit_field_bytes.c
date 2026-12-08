#include <stddef.h>
#include <stdlib.h>
#include <string.h>

struct __attribute__((packed)) Bits {
    unsigned first : 3;
    signed second : 5;
    unsigned rest : 8;
};

static int update_bits(struct Bits *p) {
    if (p->first != 5 || p->second != -3)
        return 1;
    p->first += 5;
    int previous = p->second++;
    return previous != -3 || p->first != 2 || p->second != -2;
}

int main(void) {
    struct Bits source = {5, -3, 77};
    unsigned char bytes[sizeof source];
    unsigned char *view = (unsigned char *)&source;
    memcpy(bytes, view, sizeof bytes);
    struct Bits decoded = {0};
    memcpy((unsigned char *)&decoded, bytes, sizeof bytes);
    unsigned char *roundtrip = (unsigned char *)&decoded;
    if (decoded.first != 5 || decoded.second != -3 || decoded.rest != 77 ||
        memcmp(bytes, roundtrip, sizeof bytes) != 0)
        return 1;

    unsigned char *buffer = malloc(sizeof source);
    if (!buffer)
        return 2;
    memcpy(buffer, bytes, sizeof bytes);
    int result = update_bits((struct Bits *)buffer);
    memcpy((unsigned char *)&decoded, buffer, sizeof decoded);
    free(buffer);
    return result || decoded.first != 2 || decoded.second != -2 ||
           decoded.rest != 77;
}
