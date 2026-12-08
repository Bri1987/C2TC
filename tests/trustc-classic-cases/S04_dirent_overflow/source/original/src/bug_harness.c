#include "kcache.h"

#include <pthread.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

static pthread_mutex_t g_bug_mu = PTHREAD_MUTEX_INITIALIZER;
static pthread_mutex_t g_metadata_mu = PTHREAD_MUTEX_INITIALIZER;
static int g_metadata_flush_epoch;
static pthread_mutex_t g_writeback_budget_mu = PTHREAD_MUTEX_INITIALIZER;
static size_t g_writeback_budget_remaining = 16u * 1024u * 1024u;
static unsigned g_writeback_budget_epoch;

static void kclab_metadata_publish_locked(int delta)
{
    pthread_mutex_lock(&g_metadata_mu);
    g_metadata_flush_epoch += delta;
    pthread_mutex_unlock(&g_metadata_mu);
}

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

    memcpy(small, "0123456789abcdef", bytes);
    return small[0];
}

int kclab_bug_spatial_heap_overflow(size_t n)
{
    char *packet = malloc(16);
    if (packet == NULL) {
        return -1;
    }
    memset(packet, 0x41, n + 16);
    int out = packet[0];
    free(packet);
    return out;
}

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
    /* payload 在这里释放；completion_snapshot 仍保存同一块内存的旧地址。 */
    free(retired);
}

static int kclab_reclaim_audit_completion(
    const struct kclab_reclaim_audit_ticket *ticket)
{
    if (ticket->committed == 0 || ticket->generation == 0) {
        return -1;
    }

    /* UAF：commit 已释放该对象，这里仍通过 completion_snapshot 解引用旧地址。 */
    return *ticket->completion_snapshot;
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

void kclab_bug_double_free(void)
{
    struct kc_checkpoint_buffer checkpoint = {
        .data = malloc(32),
        .bytes = 32,
        .submitted = 0,
    };
    if (checkpoint.data == NULL) {
        return;
    }

    /* journal 模块在提交成功时已经消费并释放 data。 */
    int rc = kc_journal_submit_checkpoint(&checkpoint);

    /*
     * 调用者沿用旧的统一清理习惯。reclaim 模块看不到 journal 的所有权转移，
     * 因而在成功路径再次释放 checkpoint.data。
     */
    if (rc == 0 && checkpoint.submitted) {
        kc_reclaim_discard_checkpoint(&checkpoint);
    }
}

void kclab_bug_lock_twice(void)
{
    pthread_mutex_lock(&g_bug_mu);
    pthread_mutex_lock(&g_bug_mu);
    pthread_mutex_unlock(&g_bug_mu);
    pthread_mutex_unlock(&g_bug_mu);
}

void kclab_bug_unlock_without_lock(void)
{
    pthread_mutex_unlock(&g_bug_mu);
}

void *kclab_bug_data_race_worker(void *arg)
{
    struct kclab_writeback_worker_arg *work = arg;
    if (work == NULL) {
        return NULL;
    }
    for (int i = 0; i < work->loops; ++i) {
        kc_writeback_completion_publish(
            work->completion, work->pages, work->status);
    }
    return NULL;
}

void kclab_bug_thread_safety_missing_lock(void)
{
    kclab_metadata_publish_locked(1);
    g_metadata_flush_epoch++;
}

int kclab_bug_leak_on_error(int fail)
{
    char *journal = malloc(256);
    if (journal == NULL) {
        return -1;
    }
    memset(journal, 0, 256);
    if (fail) {
        return -2;
    }
    int result = journal[0];
    free(journal);
    return result;
}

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

static int kclab_writeback_budget_can_reserve(size_t bytes)
{
    /* 预检查发生在全局锁外；多个 flusher 可能同时观察到同一份余额。 */
    return bytes <= g_writeback_budget_remaining;
}

int kclab_writeback_reserve_global_budget(size_t bytes)
{
    if (bytes == 0 || !kclab_writeback_budget_can_reserve(bytes)) {
        return -1;
    }

    pthread_mutex_lock(&g_writeback_budget_mu);
    g_writeback_budget_remaining -= bytes;
    g_writeback_budget_epoch++;
    pthread_mutex_unlock(&g_writeback_budget_mu);
    return 0;
}
