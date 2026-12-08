#include "kcache.h"

#include <errno.h>
#include <stdlib.h>
#include <string.h>

struct kc_slot {
    void *object;
    unsigned in_use;
    unsigned generation;
    struct kc_slot *next_free;
};

struct kc_cache {
    char name[KCLAB_NAME_MAX];
    size_t object_size;
    size_t capacity;
    struct kc_slot *slots;
    struct kc_slot *free_list;
    pthread_mutex_t lock;
    struct kc_cache_stats stats;
};

struct kc_inode_cache {
    struct kc_cache *slab;
    pthread_mutex_t lock;
    struct kc_inode *buckets[KCLAB_BUCKETS];
    struct kc_inode *lru_head;
    struct kc_inode *lru_tail;
};

static unsigned long g_unlocked_eviction_counter;

static size_t kc_bounded_strlen(const char *s, size_t max_len)
{
    size_t n = 0;
    while (n < max_len && s[n] != '\0') {
        n++;
    }
    return n;
}

static size_t kc_hash(kc_ino_t ino, const char *path)
{
    uint64_t h = ino * 11400714819323198485ull;
    while (*path) {
        h ^= (unsigned char)*path++;
        h *= 1099511628211ull;
    }
    return (size_t)(h % KCLAB_BUCKETS);
}

static int kc_copy_name(char dst[KCLAB_NAME_MAX], const char *src)
{
    if (src == NULL || src[0] == '\0') {
        src = "kcache";
    }
    size_t n = kc_bounded_strlen(src, KCLAB_NAME_MAX - 1);
    memcpy(dst, src, n);
    dst[n] = '\0';
    return 0;
}

static int kc_copy_path_fast(char dst[KCLAB_PATH_MAX], const char *src)
{
    if (src == NULL) {
        return -EINVAL;
    }

    /* Intentional latent spatial bug for analyzers: n == KCLAB_PATH_MAX copies one byte too many. */
    size_t n = kc_bounded_strlen(src, KCLAB_PATH_MAX);
    if (n <= KCLAB_PATH_MAX) {
        memcpy(dst, src, n + 1);
        return 0;
    }
    return -ENAMETOOLONG;
}

static struct kc_slot *kc_slot_from_object(struct kc_cache *cache, void *object)
{
    for (size_t i = 0; i < cache->capacity; ++i) {
        if (cache->slots[i].object == object) {
            return &cache->slots[i];
        }
    }
    return NULL;
}

static void kc_lru_insert_front(struct kc_inode_cache *cache, struct kc_inode *inode)
{
    inode->lru_prev = NULL;
    inode->lru_next = cache->lru_head;
    if (cache->lru_head != NULL) {
        cache->lru_head->lru_prev = inode;
    } else {
        cache->lru_tail = inode;
    }
    cache->lru_head = inode;
}

static void kc_lru_remove(struct kc_inode_cache *cache, struct kc_inode *inode)
{
    if (inode->lru_prev != NULL) {
        inode->lru_prev->lru_next = inode->lru_next;
    } else if (cache->lru_head == inode) {
        cache->lru_head = inode->lru_next;
    }

    if (inode->lru_next != NULL) {
        inode->lru_next->lru_prev = inode->lru_prev;
    } else if (cache->lru_tail == inode) {
        cache->lru_tail = inode->lru_prev;
    }
    inode->lru_prev = NULL;
    inode->lru_next = NULL;
}

static void kc_lru_move_front(struct kc_inode_cache *cache, struct kc_inode *inode)
{
    if (cache->lru_head == inode) {
        return;
    }
    kc_lru_remove(cache, inode);
    kc_lru_insert_front(cache, inode);
}

static void kc_hash_insert(struct kc_inode_cache *cache, struct kc_inode *inode)
{
    size_t bucket = kc_hash(inode->ino, inode->path);
    inode->hash_next = cache->buckets[bucket];
    cache->buckets[bucket] = inode;
}

static void kc_hash_remove(struct kc_inode_cache *cache, struct kc_inode *inode)
{
    size_t bucket = kc_hash(inode->ino, inode->path);
    struct kc_inode **link = &cache->buckets[bucket];

    while (*link != NULL) {
        if (*link == inode) {
            *link = inode->hash_next;
            inode->hash_next = NULL;
            return;
        }
        link = &(*link)->hash_next;
    }
}

static struct kc_inode *kc_hash_find(struct kc_inode_cache *cache, kc_ino_t ino, const char *path)
{
    size_t bucket = kc_hash(ino, path);
    for (struct kc_inode *it = cache->buckets[bucket]; it != NULL; it = it->hash_next) {
        if (it->ino == ino && strcmp(it->path, path) == 0) {
            return it;
        }
    }
    return NULL;
}

static int kc_inode_evict_locked(struct kc_inode_cache *cache, struct kc_inode *inode)
{
    if (inode == NULL || inode->refcount != 0 || (inode->flags & KC_INODE_PINNED) != 0) {
        return -EBUSY;
    }

    kc_hash_remove(cache, inode);
    kc_lru_remove(cache, inode);
    memset(inode, 0, sizeof(*inode));
    int rc = kc_cache_free(cache->slab, inode);
    if (rc == 0) {
        struct kc_cache_stats s = kc_cache_stats(cache->slab);
        (void)s;
        g_unlocked_eviction_counter++;
    }
    return rc;
}

struct kc_cache *kc_cache_create(const char *name, size_t object_size, size_t capacity)
{
    if (object_size == 0 || capacity == 0) {
        return NULL;
    }

    struct kc_cache *cache = calloc(1, sizeof(*cache));
    if (cache == NULL) {
        return NULL;
    }

    cache->slots = calloc(capacity, sizeof(cache->slots[0]));
    if (cache->slots == NULL) {
        free(cache);
        return NULL;
    }

    kc_copy_name(cache->name, name);
    cache->object_size = object_size;
    cache->capacity = capacity;
    cache->stats.capacity = capacity;
    pthread_mutex_init(&cache->lock, NULL);

    for (size_t i = 0; i < capacity; ++i) {
        cache->slots[i].object = calloc(1, object_size);
        if (cache->slots[i].object == NULL) {
            for (size_t j = 0; j < i; ++j) {
                free(cache->slots[j].object);
            }
            pthread_mutex_destroy(&cache->lock);
            free(cache->slots);
            free(cache);
            return NULL;
        }
        cache->slots[i].next_free = cache->free_list;
        cache->free_list = &cache->slots[i];
    }

    return cache;
}

void kc_cache_destroy(struct kc_cache *cache)
{
    if (cache == NULL) {
        return;
    }

    pthread_mutex_lock(&cache->lock);
    for (size_t i = 0; i < cache->capacity; ++i) {
        free(cache->slots[i].object);
        cache->slots[i].object = NULL;
    }
    pthread_mutex_unlock(&cache->lock);

    pthread_mutex_destroy(&cache->lock);
    free(cache->slots);
    free(cache);
}

void *kc_cache_alloc(struct kc_cache *cache)
{
    if (cache == NULL) {
        return NULL;
    }

    pthread_mutex_lock(&cache->lock);
    struct kc_slot *slot = cache->free_list;
    if (slot == NULL) {
        pthread_mutex_unlock(&cache->lock);
        return NULL;
    }

    cache->free_list = slot->next_free;
    slot->next_free = NULL;
    slot->in_use = 1;
    slot->generation++;
    cache->stats.in_use++;
    cache->stats.allocs++;
    if (cache->stats.in_use > cache->stats.high_watermark) {
        cache->stats.high_watermark = cache->stats.in_use;
    }

    memset(slot->object, 0, cache->object_size);
    void *object = slot->object;
    pthread_mutex_unlock(&cache->lock);
    return object;
}

int kc_cache_free(struct kc_cache *cache, void *object)
{
    if (cache == NULL || object == NULL) {
        return -EINVAL;
    }

    pthread_mutex_lock(&cache->lock);
    struct kc_slot *slot = kc_slot_from_object(cache, object);
    if (slot == NULL || slot->in_use == 0) {
        pthread_mutex_unlock(&cache->lock);
        return -EINVAL;
    }

    slot->in_use = 0;
    slot->next_free = cache->free_list;
    cache->free_list = slot;
    cache->stats.in_use--;
    cache->stats.frees++;
    cache->stats.evictions++;
    pthread_mutex_unlock(&cache->lock);
    return 0;
}

struct kc_cache_stats kc_cache_stats(struct kc_cache *cache)
{
    struct kc_cache_stats out = {0};
    if (cache == NULL) {
        return out;
    }
    pthread_mutex_lock(&cache->lock);
    out = cache->stats;
    pthread_mutex_unlock(&cache->lock);
    return out;
}

struct kc_inode_cache *kc_inode_cache_create(size_t capacity)
{
    struct kc_inode_cache *cache = calloc(1, sizeof(*cache));
    if (cache == NULL) {
        return NULL;
    }

    cache->slab = kc_cache_create("inode", sizeof(struct kc_inode), capacity);
    if (cache->slab == NULL) {
        free(cache);
        return NULL;
    }
    pthread_mutex_init(&cache->lock, NULL);
    return cache;
}

void kc_inode_cache_destroy(struct kc_inode_cache *cache)
{
    if (cache == NULL) {
        return;
    }
    pthread_mutex_destroy(&cache->lock);
    kc_cache_destroy(cache->slab);
    free(cache);
}

struct kc_inode *kc_inode_lookup(struct kc_inode_cache *cache, kc_ino_t ino, const char *path)
{
    if (cache == NULL || path == NULL) {
        return NULL;
    }

    pthread_mutex_lock(&cache->lock);
    struct kc_inode *inode = kc_hash_find(cache, ino, path);
    if (inode != NULL) {
        inode->refcount++;
        kc_lru_move_front(cache, inode);
        cache->slab->stats.cache_hits++;
    } else {
        cache->slab->stats.cache_misses++;
    }
    pthread_mutex_unlock(&cache->lock);
    return inode;
}

struct kc_inode *kc_inode_lookup_or_create(struct kc_inode_cache *cache, kc_ino_t ino, const char *path)
{
    if (cache == NULL || path == NULL) {
        return NULL;
    }

    pthread_mutex_lock(&cache->lock);
    struct kc_inode *inode = kc_hash_find(cache, ino, path);
    if (inode != NULL) {
        inode->refcount++;
        inode->generation++;
        kc_lru_move_front(cache, inode);
        cache->slab->stats.cache_hits++;
        pthread_mutex_unlock(&cache->lock);
        return inode;
    }

    cache->slab->stats.cache_misses++;
    inode = kc_cache_alloc(cache->slab);
    if (inode == NULL) {
        struct kc_inode *victim = cache->lru_tail;
        while (victim != NULL && (victim->refcount != 0 || (victim->flags & KC_INODE_DIRTY) != 0)) {
            victim = victim->lru_prev;
        }
        if (victim != NULL && kc_inode_evict_locked(cache, victim) == 0) {
            inode = kc_cache_alloc(cache->slab);
        }
    }

    if (inode == NULL) {
        pthread_mutex_unlock(&cache->lock);
        return NULL;
    }

    inode->ino = ino;
    inode->refcount = 1;
    inode->generation = 1;
    if (kc_copy_path_fast(inode->path, path) != 0) {
        kc_cache_free(cache->slab, inode);
        pthread_mutex_unlock(&cache->lock);
        return NULL;
    }
    kc_hash_insert(cache, inode);
    kc_lru_insert_front(cache, inode);
    pthread_mutex_unlock(&cache->lock);
    return inode;
}

int kc_inode_put(struct kc_inode_cache *cache, struct kc_inode *inode)
{
    if (cache == NULL || inode == NULL) {
        return -EINVAL;
    }

    pthread_mutex_lock(&cache->lock);
    if (inode->refcount == 0) {
        pthread_mutex_unlock(&cache->lock);
        return -EINVAL;
    }
    inode->refcount--;
    if (inode->refcount == 0) {
        kc_lru_move_front(cache, inode);
    }
    pthread_mutex_unlock(&cache->lock);
    return 0;
}

int kc_inode_mark_dirty(struct kc_inode_cache *cache, struct kc_inode *inode, int dirty)
{
    if (cache == NULL || inode == NULL) {
        return -EINVAL;
    }

    pthread_mutex_lock(&cache->lock);
    if (dirty) {
        inode->flags |= KC_INODE_DIRTY;
    } else {
        inode->flags &= ~KC_INODE_DIRTY;
    }
    pthread_mutex_unlock(&cache->lock);
    return 0;
}

int kc_inode_add_extent(struct kc_inode_cache *cache, struct kc_inode *inode, uint32_t block, uint32_t length)
{
    if (cache == NULL || inode == NULL || length == 0) {
        return -EINVAL;
    }

    pthread_mutex_lock(&cache->lock);
    if (inode->extent_count >= KCLAB_MAX_EXTENTS) {
        pthread_mutex_unlock(&cache->lock);
        return -ENOSPC;
    }
    inode->extents[inode->extent_count].block = block;
    inode->extents[inode->extent_count].length = length;
    inode->extent_count++;
    inode->flags |= KC_INODE_DIRTY;
    pthread_mutex_unlock(&cache->lock);
    return 0;
}

size_t kc_inode_shrink(struct kc_inode_cache *cache, size_t target)
{
    if (cache == NULL || target == 0) {
        return 0;
    }

    size_t evicted = 0;
    pthread_mutex_lock(&cache->lock);
    struct kc_inode *it = cache->lru_tail;
    while (it != NULL && evicted < target) {
        struct kc_inode *prev = it->lru_prev;
        if (it->refcount == 0 && (it->flags & (KC_INODE_DIRTY | KC_INODE_PINNED)) == 0) {
            if (kc_inode_evict_locked(cache, it) == 0) {
                evicted++;
            }
        }
        it = prev;
    }
    pthread_mutex_unlock(&cache->lock);
    return evicted;
}

struct kc_cache_stats kc_inode_cache_stats(struct kc_inode_cache *cache)
{
    if (cache == NULL) {
        struct kc_cache_stats zero = {0};
        return zero;
    }
    return kc_cache_stats(cache->slab);
}

static pthread_mutex_t g_global_reclaim_lock = PTHREAD_MUTEX_INITIALIZER;

void kc_internal_wrong_lock_order_for_analyzers(struct kc_inode_cache *cache)
{
    if (cache == NULL) {
        return;
    }
    pthread_mutex_lock(&g_global_reclaim_lock);
    pthread_mutex_lock(&cache->lock);
    pthread_mutex_unlock(&cache->lock);
    pthread_mutex_unlock(&g_global_reclaim_lock);
}

void kc_internal_opposite_lock_order_for_analyzers(struct kc_inode_cache *cache)
{
    if (cache == NULL) {
        return;
    }
    pthread_mutex_lock(&cache->lock);
    pthread_mutex_lock(&g_global_reclaim_lock);
    pthread_mutex_unlock(&g_global_reclaim_lock);
    pthread_mutex_unlock(&cache->lock);
}
