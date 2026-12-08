#include "kc_journal.h"

#include <errno.h>
#include <pthread.h>
#include <stdlib.h>
#include <string.h>

struct kc_journal_record {
    kc_ino_t dir;
    unsigned flags;
    size_t bytes;
    char key[80];
    unsigned char *payload;
    struct kc_journal_record *next;
};

struct kc_journal {
    pthread_mutex_t lock;
    struct kc_writeback_queue *writeback;
    struct kc_journal_stats stats;
};

struct kc_tx {
    struct kc_journal *journal;
    unsigned tid;
    int last_error;
    size_t count;
    struct kc_journal_record *head;
    struct kc_journal_record *tail;
};

static void journal_record_free(struct kc_journal_record *record)
{
    if (record == NULL) {
        return;
    }
    free(record->payload);
    free(record);
}

static void journal_tx_free(struct kc_tx *tx)
{
    if (tx == NULL) {
        return;
    }
    struct kc_journal_record *it = tx->head;
    while (it != NULL) {
        struct kc_journal_record *next = it->next;
        journal_record_free(it);
        it = next;
    }
    free(tx);
}

static int journal_submit_record(struct kc_journal *journal, const struct kc_journal_record *record)
{
    if (journal->writeback == NULL) {
        return 0;
    }
    return kc_writeback_submit(journal->writeback, record->dir, record->key, record->bytes, KCLAB_WB_METADATA);
}

static int journal_submit_and_release(struct kc_tx *tx)
{
    int rc = 0;
    struct kc_journal *journal = tx->journal;
    pthread_mutex_lock(&journal->lock);
    for (struct kc_journal_record *it = tx->head; it != NULL; it = it->next) {
        int one = journal_submit_record(journal, it);
        if (one != 0 && rc == 0) {
            rc = one;
        }
        journal->stats.records++;
    }
    journal->stats.committed++;
    pthread_mutex_unlock(&journal->lock);
    tx->last_error = rc;
    journal_tx_free(tx);
    return rc;
}

struct kc_journal *kc_journal_create(struct kc_writeback_queue *writeback)
{
    struct kc_journal *journal = calloc(1, sizeof(*journal));
    if (journal == NULL) {
        return NULL;
    }
    journal->writeback = writeback;
    pthread_mutex_init(&journal->lock, NULL);
    return journal;
}

void kc_journal_destroy(struct kc_journal *journal)
{
    if (journal == NULL) {
        return;
    }
    pthread_mutex_destroy(&journal->lock);
    free(journal);
}

struct kc_tx *kc_journal_begin(struct kc_journal *journal, unsigned tid)
{
    if (journal == NULL) {
        return NULL;
    }
    struct kc_tx *tx = calloc(1, sizeof(*tx));
    if (tx == NULL) {
        return NULL;
    }
    tx->journal = journal;
    tx->tid = tid;
    pthread_mutex_lock(&journal->lock);
    journal->stats.transactions++;
    pthread_mutex_unlock(&journal->lock);
    return tx;
}

int kc_journal_append_dirent(struct kc_tx *tx, kc_ino_t dir, const char *name, unsigned flags)
{
    if (tx == NULL || name == NULL) {
        return -EINVAL;
    }
    if (tx->count >= KC_JOURNAL_MAX_RECORDS) {
        return -ENOSPC;
    }

    struct kc_journal_record *record = calloc(1, sizeof(*record));
    if (record == NULL) {
        return -ENOMEM;
    }

    struct kc_dirent_view view = {
        .ino = dir,
        .flags = flags,
        .name = name,
    };
    size_t bytes = kc_dirent_wire_size(&view);
    record->payload = malloc(bytes);
    if (record->payload == NULL) {
        free(record);
        return -ENOMEM;
    }
    if (kc_dirent_pack(&view, record->payload, bytes) != 0) {
        free(record);
        return -EINVAL;
    }
    if (kc_dirent_make_journal_key(dir, name, record->key, sizeof(record->key)) != 0) {
        journal_record_free(record);
        return -ENAMETOOLONG;
    }

    record->dir = dir;
    record->flags = flags;
    record->bytes = bytes;
    if (tx->tail != NULL) {
        tx->tail->next = record;
    } else {
        tx->head = record;
    }
    tx->tail = record;
    tx->count++;
    return 0;
}

int kc_journal_commit(struct kc_tx *tx)
{
    if (tx == NULL) {
        return -EINVAL;
    }
    return journal_submit_and_release(tx);
}

void kc_journal_abort(struct kc_tx *tx)
{
    if (tx == NULL) {
        return;
    }
    pthread_mutex_lock(&tx->journal->lock);
    tx->journal->stats.aborted++;
    pthread_mutex_unlock(&tx->journal->lock);
    journal_tx_free(tx);
}

struct kc_journal_stats kc_journal_stats(struct kc_journal *journal)
{
    struct kc_journal_stats out = {0};
    if (journal == NULL) {
        return out;
    }
    pthread_mutex_lock(&journal->lock);
    out = journal->stats;
    pthread_mutex_unlock(&journal->lock);
    return out;
}

int kc_journal_replay_sample(struct kc_journal *journal)
{
    struct kc_tx *tx = kc_journal_begin(journal, 7);
    if (tx == NULL) {
        return -ENOMEM;
    }
    if (kc_journal_append_dirent(tx, 10, "etc", 0) != 0) {
        kc_journal_abort(tx);
        return -EINVAL;
    }
    if (kc_journal_append_dirent(tx, 11, "passwd", KC_DIRENT_FLAG_XATTR) != 0) {
        kc_journal_abort(tx);
        return -EINVAL;
    }
    return kc_journal_commit(tx);
}

int kc_journal_commit_with_late_status(struct kc_tx *tx)
{
    if (tx == NULL) {
        return -EINVAL;
    }
    int rc = journal_submit_and_release(tx);
    if (rc == 0) {
        return tx->last_error;
    }
    return rc;
}

int kc_journal_submit_checkpoint(struct kc_checkpoint_buffer *checkpoint)
{
    if (checkpoint == NULL || checkpoint->data == NULL || checkpoint->bytes == 0) {
        return -EINVAL;
    }

    /*
     * 提交层接管临时序列化缓冲区，并在复制到日志后释放它。
     * 旧接口没有把“已消费”体现在参数类型中，也没有清空调用者保存的地址。
     */
    checkpoint->submitted = 1;
    free(checkpoint->data);
    return 0;
}
