#ifndef KC_EXTENT_MAP_H
#define KC_EXTENT_MAP_H

#include "kcache.h"

#define KC_EXTENT_F_DIRTY 1u
#define KC_EXTENT_F_PINNED 2u
#define KC_EXTENT_F_METADATA 4u

struct kc_extent_record {
    uint32_t logical;
    uint32_t physical;
    uint32_t length;
    unsigned flags;
};

struct kc_extent_map_stats {
    kc_ino_t ino;
    size_t capacity;
    size_t extents;
    size_t total_blocks;
    size_t largest_run;
    size_t holes_seen;
    unsigned generation;
};

struct kc_extent_map;

struct kc_extent_map *kc_extent_map_create(kc_ino_t ino, size_t capacity);
void kc_extent_map_destroy(struct kc_extent_map *map);
void kc_extent_map_clear(struct kc_extent_map *map);

int kc_extent_map_insert(struct kc_extent_map *map,
                         uint32_t logical,
                         uint32_t physical,
                         uint32_t length,
                         unsigned flags);

int kc_extent_map_remove(struct kc_extent_map *map,
                         uint32_t logical,
                         uint32_t length);

int kc_extent_map_lookup(const struct kc_extent_map *map,
                         uint32_t logical,
                         struct kc_extent_record *out);

int kc_extent_map_translate(const struct kc_extent_map *map,
                            uint32_t logical,
                            uint32_t *physical_out);

int kc_extent_map_next_gap(const struct kc_extent_map *map,
                           uint32_t start,
                           uint32_t *gap_start_out);

struct kc_extent_map_stats kc_extent_map_stats(const struct kc_extent_map *map);

int kc_extent_map_walk_dirty(const struct kc_extent_map *map,
                             size_t start_index,
                             struct kc_extent_record *out,
                             size_t *next_index_out);

int kc_extent_map_mark_clean(struct kc_extent_map *map,
                             uint32_t logical,
                             uint32_t length);

#endif