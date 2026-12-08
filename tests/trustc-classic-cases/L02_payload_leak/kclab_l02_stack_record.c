/* Auxiliary L02 variant, not the unchanged original:
 * put record on the stack to avoid malloc-record ByteRepr, while retaining
 * the pointer field, 32-byte payload allocation and error-path payload leak. */
#include <stdlib.h>

struct kclab_journal_record_probe {
    char *payload;
};

int kclab_bug_journal_record_payload_leak_stack(int fail)
{
    struct kclab_journal_record_probe record;
    record.payload = malloc(32);
    if (record.payload == NULL) return -1;
    if (fail) {
        return -22;
    }
    free(record.payload);
    return 0;
}

int main(int argc, char **argv)
{
    (void)argv;
    int fail = argc > 1;
    int result = kclab_bug_journal_record_payload_leak_stack(fail);
    return result == (fail ? -22 : 0) ? 0 : 1;
}
