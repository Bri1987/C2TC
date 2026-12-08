/* S02 from c-kernel-cache-lab/src/bug_harness.c (lines 49-59).
 * The C program has undefined behavior and must not be run without a checker. */
#include <stddef.h>
#include <stdlib.h>
#include <string.h>

int kclab_bug_spatial_heap_overflow(size_t n)
{
    /* Only 16 bytes are allocated. */
    char *packet = malloc(16);
    if (packet == NULL) {
        return -1;
    }

    /* Written length is n + 16; any n > 0 exceeds the 16-byte buffer. */
    memset(packet, 0x41, n + 16);
    int out = packet[0];
    free(packet);
    return out;
}

int main(int argc, char **argv)
{
    (void)argv;
    /* bug path: n = 1, memset writes 17 bytes into a 16-byte buffer.
       normal path: n = 0, memset writes exactly 16 bytes. */
    return kclab_bug_spatial_heap_overflow(argc > 1 ? 1u : 0u);
}
