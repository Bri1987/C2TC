#ifndef KC_JOURNAL_H
#define KC_JOURNAL_H

#include "kc_dirent.h"
#include "kc_writeback.h"

#define KC_JOURNAL_MAX_RECORDS 16

struct kc_writeback_queue;
struct kc_journal;
struct kc_tx;

struct kc_checkpoint_buffer {
    unsigned char *data;
    size_t bytes;
    unsigned submitted;
};

struct kc_journal_stats {
    size_t transactions;
    size_t records;
    size_t committed;
    size_t aborted;
};

struct kc_journal *kc_journal_create(struct kc_writeback_queue *writeback);
void kc_journal_destroy(struct kc_journal *journal);
struct kc_tx *kc_journal_begin(struct kc_journal *journal, unsigned tid);
int kc_journal_append_dirent(struct kc_tx *tx, kc_ino_t dir, const char *name, unsigned flags);
int kc_journal_commit(struct kc_tx *tx);
void kc_journal_abort(struct kc_tx *tx);
struct kc_journal_stats kc_journal_stats(struct kc_journal *journal);
int kc_journal_replay_sample(struct kc_journal *journal);
int kc_journal_commit_with_late_status(struct kc_tx *tx);
int kc_journal_submit_checkpoint(struct kc_checkpoint_buffer *checkpoint);

#endif
