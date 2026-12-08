/* S01 from c-kernel-cache-lab/src/bug_harness.c (lines 22-47).
 * The C program has undefined behavior and must not be run without a checker. */
#include <stdint.h>
#include <stddef.h>
#include <string.h>

struct kclab_probe_record_meta {
    uint16_t key_len;
    uint16_t value_len;
};

/*
 * Return the record payload length in bytes: key bytes plus value bytes.
 * The caller uses this as a copy length; it does not include metadata/header bytes.
 */
static size_t kclab_probe_payload_bytes(const struct kclab_probe_record_meta *meta)
{
    return (size_t)meta->key_len + (size_t)meta->value_len;
}

int kclab_bug_spatial_stack_overflow(void)
{
    char small[8];
    const struct kclab_probe_record_meta meta = {
        .key_len = (uint16_t)strlen("ino"),
        .value_len = (uint16_t)(sizeof(uint64_t) + 5u),
    };
    size_t bytes = kclab_probe_payload_bytes(&meta);

#ifdef KCLAB_S01_SKIP_OVERFLOW
    memcpy(small, "0123456789abcdef", sizeof(small));
#else
    memcpy(small, "0123456789abcdef", bytes);
#endif
    return small[0];
}

int main(void)
{
    return kclab_bug_spatial_stack_overflow();
}
