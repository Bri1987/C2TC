#ifndef KCACHE_H
#define KCACHE_H

#include <pthread.h>
#include <stddef.h>
#include <stdint.h>

#define KCLAB_NAME_MAX 32
#define KCLAB_PATH_MAX 128
#define KCLAB_BUCKETS 64
#define KCLAB_MAX_EXTENTS 8

typedef uint64_t kc_ino_t;

enum kc_inode_flags {
    KC_INODE_DIRTY = 1u << 0,
    KC_INODE_PINNED = 1u << 1,
    KC_INODE_TMP = 1u << 2,
};

struct kc_extent {
    uint32_t block;
    uint32_t length;
};

struct kc_inode {
    kc_ino_t ino;
    unsigned flags;
    unsigned refcount;
    unsigned generation;
    char path[KCLAB_PATH_MAX];
    struct kc_extent extents[KCLAB_MAX_EXTENTS];
    size_t extent_count;
    struct kc_inode *hash_next;
    struct kc_inode *lru_prev;
    struct kc_inode *lru_next;
};

struct kc_cache_stats {
    size_t capacity;
    size_t in_use;
    size_t high_watermark;
    size_t allocs;
    size_t frees;
    size_t cache_hits;
    size_t cache_misses;
    size_t evictions;
};

struct kc_cache *kc_cache_create(const char *name, size_t object_size, size_t capacity);
void kc_cache_destroy(struct kc_cache *cache);
void *kc_cache_alloc(struct kc_cache *cache);
int kc_cache_free(struct kc_cache *cache, void *object);
struct kc_cache_stats kc_cache_stats(struct kc_cache *cache);

struct kc_inode_cache *kc_inode_cache_create(size_t capacity);
void kc_inode_cache_destroy(struct kc_inode_cache *cache);
struct kc_inode *kc_inode_lookup_or_create(struct kc_inode_cache *cache, kc_ino_t ino, const char *path);
struct kc_inode *kc_inode_lookup(struct kc_inode_cache *cache, kc_ino_t ino, const char *path);
int kc_inode_put(struct kc_inode_cache *cache, struct kc_inode *inode);
int kc_inode_mark_dirty(struct kc_inode_cache *cache, struct kc_inode *inode, int dirty);
int kc_inode_add_extent(struct kc_inode_cache *cache, struct kc_inode *inode, uint32_t block, uint32_t length);
size_t kc_inode_shrink(struct kc_inode_cache *cache, size_t target);
struct kc_cache_stats kc_inode_cache_stats(struct kc_inode_cache *cache);


/* Static-analysis-only entry points. Functional tests intentionally do not call them. */
int kclab_bug_spatial_stack_overflow(void);
int kclab_bug_spatial_heap_overflow(size_t n);
int kclab_bug_temporal_use_after_free(void);
void kclab_bug_double_free(void);
void kclab_bug_lock_twice(void);
void kclab_bug_unlock_without_lock(void);
void *kclab_bug_data_race_worker(void *arg);
void kclab_bug_thread_safety_missing_lock(void);
int kclab_bug_leak_on_error(int fail);
int kclab_bug_journal_record_payload_leak(int fail);
int kclab_writeback_reserve_global_budget(size_t bytes);

#include "kc_writeback.h"
#include "kc_dirent.h"
#include "kc_journal.h"
#include "kc_reclaim.h"
#include "kc_extent_map.h"

#endif
