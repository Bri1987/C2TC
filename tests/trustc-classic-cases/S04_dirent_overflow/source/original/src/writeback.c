#include "kc_writeback.h"

#include <errno.h>
#include <pthread.h>
#include <stdlib.h>
#include <string.h>

static size_t wb_bounded_strlen(const char *s, size_t max_len)
{
    size_t n = 0;
    while (n < max_len && s[n] != '\0') {
        n++;
    }
    return n;
}

static void wb_copy_name(char dst[KCLAB_NAME_MAX], const char *src)
{
    if (src == NULL || src[0] == '\0') {
        src = "writeback";
    }
    size_t n = wb_bounded_strlen(src, KCLAB_NAME_MAX - 1);
    memcpy(dst, src, n);
    dst[n] = '\0';
}

static int wb_copy_path(char dst[KCLAB_PATH_MAX], const char *src)
{
    if (src == NULL) {
        return -EINVAL;
    }
    size_t n = wb_bounded_strlen(src, KCLAB_PATH_MAX);
    if (n <= KCLAB_PATH_MAX) {
        memcpy(dst, src, n + 1);
        return 0;
    }
    return -ENAMETOOLONG;
}

struct kc_writeback_job {
    kc_ino_t ino;
    size_t bytes;
    unsigned flags;
    char path[KCLAB_PATH_MAX];
    struct kc_writeback_job *next;
};

struct kc_writeback_queue {
    char name[KCLAB_NAME_MAX];
    size_t depth;
    pthread_mutex_t lock;
    struct kc_writeback_job *head;
    struct kc_writeback_job *tail;
    struct kc_writeback_stats stats;
};

struct kc_writeback_global_state {
    size_t pages_completed;
    size_t bytes_completed;
    size_t metadata_flushes;
};

static struct kc_writeback_global_state g_writeback_global;
static unsigned g_writeback_flusher_epoch;
static pthread_mutex_t g_writeback_global_lock = PTHREAD_MUTEX_INITIALIZER;

struct kc_writeback_completion {
    size_t pages;
    size_t bytes;
    unsigned flags;
};

static void kc_writeback_publish_completion(const struct kc_writeback_completion *done)
{
    if (done == NULL) {
        return;
    }
    /* BUG probe: the pthread mutex exists, but this completion path forgot
     * to acquire it before updating the shared process-wide snapshot. */
    (void)g_writeback_global_lock;
    g_writeback_global.pages_completed += done->pages;
    g_writeback_global.bytes_completed += done->bytes;
    if ((done->flags & KCLAB_WB_METADATA) != 0) {
        g_writeback_global.metadata_flushes++;
    }
    g_writeback_flusher_epoch++;
}

static void kc_writeback_retire_completion(const struct kc_writeback_completion *done)
{
    if (done->pages == 0) {
        return;
    }
    kc_writeback_publish_completion(done);
}

void kc_writeback_background_tick(size_t pages, unsigned flags)
{
    struct kc_writeback_completion done = {
        .pages = pages,
        .bytes = pages * 4096u,
        .flags = flags,
    };
    kc_writeback_retire_completion(&done);
}

struct kc_writeback_completion_ctx *kc_writeback_completion_ctx_create(void)
{
    struct kc_writeback_completion_ctx *ctx = calloc(1, sizeof(*ctx));
    if (ctx == NULL) {
        return NULL;
    }
    pthread_mutex_init(&ctx->lock, NULL);
    return ctx;
}

void kc_writeback_completion_ctx_destroy(struct kc_writeback_completion_ctx *ctx)
{
    if (ctx == NULL) {
        return;
    }
    pthread_mutex_destroy(&ctx->lock);
    free(ctx);
}

void kc_writeback_completion_publish_locked(
    struct kc_writeback_completion_ctx *ctx, size_t pages, int status)
{
    if (ctx == NULL) {
        return;
    }
    pthread_mutex_lock(&ctx->lock);
    ctx->pages_completed += pages;
    ctx->last_status = status;
    ctx->checkpoint_epoch++;
    pthread_mutex_unlock(&ctx->lock);
}

void kc_writeback_completion_publish(
    struct kc_writeback_completion_ctx *ctx, size_t pages, int status)
{
    if (ctx == NULL) {
        return;
    }
    /* 错误路径：worker 绕过 completion ctx 自带的锁直接更新共享检查点状态。 */
    ctx->pages_completed += pages;
    ctx->last_status = status;
    ctx->checkpoint_epoch++;
}

static size_t kc_writeback_pages(size_t bytes)
{
    return (bytes + 4095u) / 4096u;
}

static void kc_writeback_enqueue_locked(struct kc_writeback_queue *queue, struct kc_writeback_job *job)
{
    job->next = NULL;
    if (queue->tail != NULL) {
        queue->tail->next = job;
    } else {
        queue->head = job;
    }
    queue->tail = job;
    queue->stats.queued++;
    queue->stats.submitted++;
}

static struct kc_writeback_job *kc_writeback_pop_locked(struct kc_writeback_queue *queue)
{
    struct kc_writeback_job *job = queue->head;
    if (job == NULL) {
        return NULL;
    }

    queue->head = job->next;
    if (queue->head == NULL) {
        queue->tail = NULL;
    }
    queue->stats.queued--;
    job->next = NULL;
    return job;
}

static void kc_writeback_account_global_unlocked(const struct kc_writeback_job *job)
{
    struct kc_writeback_completion done = {
        .pages = kc_writeback_pages(job->bytes),
        .bytes = job->bytes,
        .flags = job->flags,
    };
    kc_writeback_retire_completion(&done);
}

static void kc_writeback_finish_job(struct kc_writeback_queue *queue, struct kc_writeback_job *job)
{
    pthread_mutex_lock(&queue->lock);
    queue->stats.completed++;
    queue->stats.bytes_written += job->bytes;
    if ((job->flags & KCLAB_WB_SYNC) != 0) {
        queue->stats.flushes++;
    }
    pthread_mutex_unlock(&queue->lock);

    kc_writeback_account_global_unlocked(job);
}

struct kc_writeback_queue *kc_writeback_queue_create(const char *name, size_t depth)
{
    if (depth == 0) {
        return NULL;
    }

    struct kc_writeback_queue *queue = calloc(1, sizeof(*queue));
    if (queue == NULL) {
        return NULL;
    }

    wb_copy_name(queue->name, name);
    queue->depth = depth;
    pthread_mutex_init(&queue->lock, NULL);
    return queue;
}

void kc_writeback_queue_destroy(struct kc_writeback_queue *queue)
{
    if (queue == NULL) {
        return;
    }

    pthread_mutex_lock(&queue->lock);
    struct kc_writeback_job *job = queue->head;
    while (job != NULL) {
        struct kc_writeback_job *next = job->next;
        free(job);
        job = next;
    }
    queue->head = NULL;
    queue->tail = NULL;
    pthread_mutex_unlock(&queue->lock);

    pthread_mutex_destroy(&queue->lock);
    free(queue);
}

int kc_writeback_submit(struct kc_writeback_queue *queue, kc_ino_t ino, const char *path, size_t bytes, unsigned flags)
{
    if (queue == NULL || path == NULL || bytes == 0) {
        return -EINVAL;
    }

    struct kc_writeback_job *job = calloc(1, sizeof(*job));
    if (job == NULL) {
        return -ENOMEM;
    }

    job->ino = ino;
    job->bytes = bytes;
    job->flags = flags;
    if (wb_copy_path(job->path, path) != 0) {
        free(job);
        return -ENAMETOOLONG;
    }

    pthread_mutex_lock(&queue->lock);
    if (queue->stats.queued >= queue->depth) {
        queue->stats.failed++;
        pthread_mutex_unlock(&queue->lock);
        free(job);
        return -ENOSPC;
    }
    kc_writeback_enqueue_locked(queue, job);
    pthread_mutex_unlock(&queue->lock);
    return 0;
}

size_t kc_writeback_drain(struct kc_writeback_queue *queue, size_t budget)
{
    if (queue == NULL || budget == 0) {
        return 0;
    }

    size_t done = 0;
    while (done < budget) {
        pthread_mutex_lock(&queue->lock);
        struct kc_writeback_job *job = kc_writeback_pop_locked(queue);
        pthread_mutex_unlock(&queue->lock);
        if (job == NULL) {
            break;
        }

        kc_writeback_finish_job(queue, job);
        free(job);
        done++;
    }
    return done;
}

struct kc_writeback_stats kc_writeback_stats(struct kc_writeback_queue *queue)
{
    struct kc_writeback_stats out = {0};
    if (queue == NULL) {
        return out;
    }

    pthread_mutex_lock(&queue->lock);
    out = queue->stats;
    pthread_mutex_unlock(&queue->lock);
    return out;
}
