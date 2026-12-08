/* L02 from SECURITY_REPORT.md: record is freed but its payload is leaked.
 * Preserve the heap record and pointer field in the original business code. */
#include <stdlib.h>

struct kclab_journal_record_probe {
    char *payload;
};

int kclab_bug_journal_record_payload_leak(int fail)
{
    struct kclab_journal_record_probe *record = malloc(sizeof(*record));
    if (record == NULL) return -1;
    record->payload = malloc(32);
    if (record->payload == NULL) {
        free(record);
        return -1;
    }
    if (fail) {
        free(record);
        return -22;
    }
    free(record->payload);
    free(record);
    return 0;
}

int main(int argc, char **argv)
{
    (void)argv;
    int fail = argc > 1;
    int result = kclab_bug_journal_record_payload_leak(fail);
    return result == (fail ? -22 : 0) ? 0 : 1;
}
