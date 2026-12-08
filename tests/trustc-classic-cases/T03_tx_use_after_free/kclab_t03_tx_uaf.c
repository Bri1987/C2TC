/* T03 from c-kernel-cache-lab/src/journal.c (lines 41-80, 214-224).
 * Simplified probe: the pthread_mutex_t in struct kc_journal and the
 * kc_writeback_queue dependency are abstracted to an int lock flag and a
 * record_status array, the same reduction used by SECURITY_REPORT's TrustC
 * version. The free-then-read data flow of kc_journal_commit_with_late_status
 * is preserved: journal_submit_and_release ends in journal_tx_free(tx), and
 * the caller reads tx->last_error on the success path.
 * The C program has undefined behavior and must not be run without a checker. */
#include <errno.h>
#include <stddef.h>
#include <stdlib.h>
#include <string.h>

struct kc_tx {
    int journal_lock_held;
    unsigned tid;
    int last_error;
    size_t submitted_records;
    size_t journal_records;
    size_t journal_committed;
    /* Two scalar record statuses instead of an inline array: the translator
     * lowers inline struct arrays to FixedArray whose reads require the
     * unimplemented ByteRepr path. The array was only the report version's
     * stand-in for the original writeback queue; scalars keep the same
     * submit/aggregate data flow. */
    int record_status_0;
    int record_status_1;
};

static int journal_submit_record(struct kc_tx *tx, size_t index)
{
    if (index == 0) {
        return tx->record_status_0;
    }
    return tx->record_status_1;
}

static void journal_tx_free(struct kc_tx *tx)
{
    if (tx == NULL) {
        return;
    }
    free(tx);
}

static int journal_submit_and_release(struct kc_tx *tx)
{
    int rc = 0;
    tx->journal_lock_held = 1;
    for (size_t i = 0; i < tx->submitted_records; i++) {
        int one = journal_submit_record(tx, i);
        if (one != 0 && rc == 0) {
            rc = one;
        }
        tx->journal_records++;
    }
    tx->journal_committed++;
    tx->journal_lock_held = 0;
    tx->last_error = rc;
    journal_tx_free(tx);
    return rc;
}

int kc_journal_commit_with_late_status(struct kc_tx *tx)
{
    if (tx == NULL) {
        return -EINVAL;
    }
#ifdef KCLAB_T03_SKIP_DANGLING_READ
    /* fixed version: snapshot state before the helper consumes tx. */
    int last_error = tx->last_error;
    int rc = journal_submit_and_release(tx);
    if (rc == 0) {
        return last_error;
    }
    return rc;
#else
    int rc = journal_submit_and_release(tx);
    if (rc == 0) {
        /* UAF: journal_submit_and_release already freed tx. */
        return tx->last_error;
    }
    return rc;
#endif
}

int main(void)
{
    struct kc_tx *tx = malloc(sizeof(*tx));
    if (tx == NULL) {
        return -1;
    }
    memset(tx, 0, sizeof(*tx));
    tx->tid = 1;
    tx->submitted_records = 2;
    return kc_journal_commit_with_late_status(tx);
}
