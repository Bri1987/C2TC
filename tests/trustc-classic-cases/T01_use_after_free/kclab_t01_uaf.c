/* T01 from c-kernel-cache-lab/src/bug_harness.c.
 * The C program has undefined behavior and must not be run. */
#include <stdlib.h>

struct kclab_reclaim_audit_ticket {
    int *journal_payload;
    int *completion_snapshot;
    unsigned generation;
    int committed;
};

static void kclab_journal_commit_audit_ticket(
    struct kclab_reclaim_audit_ticket *ticket)
{
    int *retired = ticket->journal_payload;
    ticket->journal_payload = NULL;
    ticket->committed = 1;
    ticket->generation++;
    free(retired);
}

static int kclab_reclaim_audit_completion(
    const struct kclab_reclaim_audit_ticket *ticket)
{
    if (ticket->committed == 0 || ticket->generation == 0) {
        return -1;
    }
#ifdef KCLAB_T01_SKIP_DANGLING_READ
    return 0;
#else
    return *ticket->completion_snapshot;
#endif
}

int kclab_bug_temporal_use_after_free(void)
{
    int *payload = malloc(sizeof(*payload));
    if (payload == NULL) {
        return -1;
    }
    *payload = 7;

    struct kclab_reclaim_audit_ticket ticket = {
        .journal_payload = payload,
        .completion_snapshot = payload,
        .generation = 41,
        .committed = 0,
    };

    kclab_journal_commit_audit_ticket(&ticket);
    return kclab_reclaim_audit_completion(&ticket);
}

int main(void)
{
    return kclab_bug_temporal_use_after_free();
}
