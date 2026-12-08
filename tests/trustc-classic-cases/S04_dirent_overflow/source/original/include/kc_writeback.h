#ifndef KC_WRITEBACK_H
#define KC_WRITEBACK_H

#include "kcache.h"

#define KCLAB_WB_SYNC 1u
#define KCLAB_WB_METADATA 2u

struct kc_writeback_stats {
    size_t queued;
    size_t submitted;
    size_t completed;
    size_t bytes_written;
    size_t flushes;
    size_t failed;
};

struct kc_writeback_queue;

/* 一个检查点可由多个后台 worker 共同完成。 */
struct kc_writeback_completion_ctx {
    pthread_mutex_t lock;
    size_t pages_completed;
    int last_status;
    unsigned checkpoint_epoch;
};

struct kclab_writeback_worker_arg {
    struct kc_writeback_completion_ctx *completion;
    size_t pages;
    int status;
    int loops;
};

struct kc_writeback_queue *kc_writeback_queue_create(const char *name, size_t depth);
void kc_writeback_queue_destroy(struct kc_writeback_queue *queue);
int kc_writeback_submit(struct kc_writeback_queue *queue, kc_ino_t ino, const char *path, size_t bytes, unsigned flags);
size_t kc_writeback_drain(struct kc_writeback_queue *queue, size_t budget);
struct kc_writeback_stats kc_writeback_stats(struct kc_writeback_queue *queue);
void kc_writeback_background_tick(size_t pages, unsigned flags);
struct kc_writeback_completion_ctx *kc_writeback_completion_ctx_create(void);
void kc_writeback_completion_ctx_destroy(struct kc_writeback_completion_ctx *ctx);
void kc_writeback_completion_publish_locked(
    struct kc_writeback_completion_ctx *ctx, size_t pages, int status);
void kc_writeback_completion_publish(
    struct kc_writeback_completion_ctx *ctx, size_t pages, int status);

#endif
