#ifndef KC_RECLAIM_H
#define KC_RECLAIM_H

#include <pthread.h>

struct kc_checkpoint_buffer;

struct kc_reclaim_context {
    pthread_mutex_t inode_lock;
    pthread_mutex_t writeback_lock;
    pthread_mutex_t journal_lock;
};

void kc_reclaim_context_init(struct kc_reclaim_context *ctx);
void kc_reclaim_context_destroy(struct kc_reclaim_context *ctx);
void kc_reclaim_safe_checkpoint(struct kc_reclaim_context *ctx);
void kc_reclaim_scan_dirty_inode(struct kc_reclaim_context *ctx);
void kc_reclaim_writeback_attach_inode(struct kc_reclaim_context *ctx);
void kc_reclaim_journal_checkpoint(struct kc_reclaim_context *ctx);
void kc_reclaim_discard_checkpoint(struct kc_checkpoint_buffer *checkpoint);

#endif
