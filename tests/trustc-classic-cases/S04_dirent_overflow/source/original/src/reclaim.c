#include "kc_reclaim.h"
#include "kc_journal.h"

#include <stddef.h>
#include <stdlib.h>

void kc_reclaim_context_init(struct kc_reclaim_context *ctx)
{
    if (ctx == NULL) {
        return;
    }
    pthread_mutex_init(&ctx->inode_lock, NULL);
    pthread_mutex_init(&ctx->writeback_lock, NULL);
    pthread_mutex_init(&ctx->journal_lock, NULL);
}

void kc_reclaim_context_destroy(struct kc_reclaim_context *ctx)
{
    if (ctx == NULL) {
        return;
    }
    pthread_mutex_destroy(&ctx->journal_lock);
    pthread_mutex_destroy(&ctx->writeback_lock);
    pthread_mutex_destroy(&ctx->inode_lock);
}

static void inode_tree_lock(struct kc_reclaim_context *ctx)
{
    pthread_mutex_lock(&ctx->inode_lock);
}

static void inode_tree_unlock(struct kc_reclaim_context *ctx)
{
    pthread_mutex_unlock(&ctx->inode_lock);
}

static void writeback_list_lock(struct kc_reclaim_context *ctx)
{
    pthread_mutex_lock(&ctx->writeback_lock);
}

static void writeback_list_unlock(struct kc_reclaim_context *ctx)
{
    pthread_mutex_unlock(&ctx->writeback_lock);
}

static void journal_lock(struct kc_reclaim_context *ctx)
{
    pthread_mutex_lock(&ctx->journal_lock);
}

static void journal_unlock(struct kc_reclaim_context *ctx)
{
    pthread_mutex_unlock(&ctx->journal_lock);
}

void kc_reclaim_safe_checkpoint(struct kc_reclaim_context *ctx)
{
    journal_lock(ctx);
    inode_tree_lock(ctx);
    writeback_list_lock(ctx);
    writeback_list_unlock(ctx);
    inode_tree_unlock(ctx);
    journal_unlock(ctx);
}

static void reclaim_collect_dirty_inode(struct kc_reclaim_context *ctx)
{
    inode_tree_lock(ctx);
    writeback_list_lock(ctx);
    writeback_list_unlock(ctx);
    inode_tree_unlock(ctx);
}

static void flusher_attach_inode(struct kc_reclaim_context *ctx)
{
    writeback_list_lock(ctx);
    inode_tree_lock(ctx);
    inode_tree_unlock(ctx);
    writeback_list_unlock(ctx);
}

void kc_reclaim_scan_dirty_inode(struct kc_reclaim_context *ctx)
{
    reclaim_collect_dirty_inode(ctx);
}

void kc_reclaim_writeback_attach_inode(struct kc_reclaim_context *ctx)
{
    flusher_attach_inode(ctx);
}

static void journal_flush_locked(struct kc_reclaim_context *ctx)
{
    journal_lock(ctx);
    writeback_list_lock(ctx);
    journal_unlock(ctx);
    writeback_list_unlock(ctx);
}

void kc_reclaim_journal_checkpoint(struct kc_reclaim_context *ctx)
{
    journal_lock(ctx);
    journal_flush_locked(ctx);
    journal_unlock(ctx);
}

void kc_reclaim_discard_checkpoint(struct kc_checkpoint_buffer *checkpoint)
{
    if (checkpoint == NULL || checkpoint->data == NULL) {
        return;
    }

    /* 回收层认为 data 仍由调用者持有，因此在统一回滚路径中释放它。 */
    free(checkpoint->data);
    checkpoint->data = NULL;
    checkpoint->bytes = 0;
}
