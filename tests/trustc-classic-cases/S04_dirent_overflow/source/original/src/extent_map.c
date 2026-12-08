#include "kc_extent_map.h"

#include <errno.h>
#include <stdlib.h>
#include <string.h>

struct kc_extent_map {
    kc_ino_t ino;
    size_t capacity;
    size_t count;
    unsigned generation;
    size_t holes_seen;
    struct kc_extent_record *records;
};

static int kc_extent_range_end(uint32_t start, uint32_t length, uint32_t *end_out)
{
    if (length == 0 || end_out == NULL) {
        return -EINVAL;
    }
    if (UINT32_MAX - start < length) {
        return -EOVERFLOW;
    }
    *end_out = start + length;
    return 0;
}

static uint32_t kc_extent_record_end(const struct kc_extent_record *record)
{
    return record->logical + record->length;
}

static int kc_extent_contains(const struct kc_extent_record *record, uint32_t logical)
{
    return record->logical <= logical && logical < kc_extent_record_end(record);
}

static int kc_extent_overlaps(uint32_t left_start,
                              uint32_t left_end,
                              uint32_t right_start,
                              uint32_t right_end)
{
    return left_start < right_end && right_start < left_end;
}

static int kc_extent_can_merge(const struct kc_extent_record *left,
                               const struct kc_extent_record *right)
{
    uint32_t left_end = kc_extent_record_end(left);
    uint32_t left_phys_end = left->physical + left->length;
    if (left_end != right->logical) {
        return 0;
    }
    if (left_phys_end != right->physical) {
        return 0;
    }
    return left->flags == right->flags;
}

static size_t kc_extent_find_insert_index(const struct kc_extent_map *map, uint32_t logical)
{
    size_t lo = 0;
    size_t hi = map->count;
    while (lo < hi) {
        size_t mid = lo + (hi - lo) / 2;
        if (map->records[mid].logical < logical) {
            lo = mid + 1;
        } else {
            hi = mid;
        }
    }
    return lo;
}

static int kc_extent_validate_gap(const struct kc_extent_map *map,
                                  size_t index,
                                  uint32_t start,
                                  uint32_t end)
{
    if (index > 0) {
        const struct kc_extent_record *prev = &map->records[index - 1];
        if (kc_extent_overlaps(prev->logical, kc_extent_record_end(prev), start, end)) {
            return -EEXIST;
        }
    }
    if (index < map->count) {
        const struct kc_extent_record *next = &map->records[index];
        if (kc_extent_overlaps(start, end, next->logical, kc_extent_record_end(next))) {
            return -EEXIST;
        }
    }
    return 0;
}

static void kc_extent_shift_right(struct kc_extent_map *map, size_t index)
{
    size_t move = map->count - index;
    if (move > 0) {
        memmove(&map->records[index + 1], &map->records[index], move * sizeof(map->records[0]));
    }
    map->count++;
}

static void kc_extent_shift_left(struct kc_extent_map *map, size_t index)
{
    size_t move = map->count - index - 1;
    if (move > 0) {
        memmove(&map->records[index], &map->records[index + 1], move * sizeof(map->records[0]));
    }
    map->count--;
}

static void kc_extent_try_merge_at(struct kc_extent_map *map, size_t index)
{
    if (map->count == 0 || index >= map->count) {
        return;
    }

    if (index > 0 && kc_extent_can_merge(&map->records[index - 1], &map->records[index])) {
        map->records[index - 1].length += map->records[index].length;
        kc_extent_shift_left(map, index);
        index--;
    }

    if (index + 1 < map->count && kc_extent_can_merge(&map->records[index], &map->records[index + 1])) {
        map->records[index].length += map->records[index + 1].length;
        kc_extent_shift_left(map, index + 1);
    }
}

static int kc_extent_find_index(const struct kc_extent_map *map, uint32_t logical, size_t *index_out)
{
    size_t index = kc_extent_find_insert_index(map, logical);
    if (index < map->count && kc_extent_contains(&map->records[index], logical)) {
        *index_out = index;
        return 0;
    }
    if (index > 0 && kc_extent_contains(&map->records[index - 1], logical)) {
        *index_out = index - 1;
        return 0;
    }
    return -ENOENT;
}

static size_t kc_extent_total_blocks(const struct kc_extent_map *map)
{
    size_t total = 0;
    for (size_t i = 0; i < map->count; ++i) {
        total += map->records[i].length;
    }
    return total;
}

static size_t kc_extent_largest_run(const struct kc_extent_map *map)
{
    size_t largest = 0;
    for (size_t i = 0; i < map->count; ++i) {
        if (map->records[i].length > largest) {
            largest = map->records[i].length;
        }
    }
    return largest;
}

struct kc_extent_map *kc_extent_map_create(kc_ino_t ino, size_t capacity)
{
    if (capacity == 0) {
        return NULL;
    }

    struct kc_extent_map *map = calloc(1, sizeof(*map));
    if (map == NULL) {
        return NULL;
    }

    map->records = calloc(capacity, sizeof(map->records[0]));
    if (map->records == NULL) {
        free(map);
        return NULL;
    }

    map->ino = ino;
    map->capacity = capacity;
    return map;
}

void kc_extent_map_destroy(struct kc_extent_map *map)
{
    if (map == NULL) {
        return;
    }
    free(map->records);
    free(map);
}

void kc_extent_map_clear(struct kc_extent_map *map)
{
    if (map == NULL) {
        return;
    }
    memset(map->records, 0, map->capacity * sizeof(map->records[0]));
    map->count = 0;
    map->holes_seen = 0;
    map->generation++;
}

int kc_extent_map_insert(struct kc_extent_map *map,
                         uint32_t logical,
                         uint32_t physical,
                         uint32_t length,
                         unsigned flags)
{
    uint32_t end;
    if (map == NULL) {
        return -EINVAL;
    }
    int rc = kc_extent_range_end(logical, length, &end);
    if (rc != 0) {
        return rc;
    }
    if (UINT32_MAX - physical < length) {
        return -EOVERFLOW;
    }

    size_t index = kc_extent_find_insert_index(map, logical);
    rc = kc_extent_validate_gap(map, index, logical, end);
    if (rc != 0) {
        return rc;
    }
    if (map->count == map->capacity) {
        return -ENOSPC;
    }

    kc_extent_shift_right(map, index);
    map->records[index].logical = logical;
    map->records[index].physical = physical;
    map->records[index].length = length;
    map->records[index].flags = flags;
    kc_extent_try_merge_at(map, index);
    map->generation++;
    return 0;
}

static void kc_extent_trim_left(struct kc_extent_record *record, uint32_t remove_end)
{
    uint32_t delta = remove_end - record->logical;
    record->logical += delta;
    record->physical += delta;
    record->length -= delta;
}

static void kc_extent_trim_right(struct kc_extent_record *record, uint32_t remove_start)
{
    record->length = remove_start - record->logical;
}

static int kc_extent_split_for_remove(struct kc_extent_map *map,
                                      size_t index,
                                      uint32_t remove_start,
                                      uint32_t remove_end)
{
    if (map->count == map->capacity) {
        return -ENOSPC;
    }

    struct kc_extent_record old = map->records[index];
    uint32_t old_end = kc_extent_record_end(&old);
    uint32_t right_delta = remove_end - old.logical;
    struct kc_extent_record right = old;
    right.logical = remove_end;
    right.physical += right_delta;
    right.length = old_end - remove_end;

    map->records[index].length = remove_start - old.logical;
    kc_extent_shift_right(map, index + 1);
    map->records[index + 1] = right;
    return 0;
}

int kc_extent_map_remove(struct kc_extent_map *map, uint32_t logical, uint32_t length)
{
    uint32_t remove_end;
    if (map == NULL) {
        return -EINVAL;
    }
    int rc = kc_extent_range_end(logical, length, &remove_end);
    if (rc != 0) {
        return rc;
    }

    size_t index = kc_extent_find_insert_index(map, logical);
    if (index > 0 && kc_extent_record_end(&map->records[index - 1]) > logical) {
        index--;
    }

    int changed = 0;
    while (index < map->count) {
        struct kc_extent_record *record = &map->records[index];
        uint32_t record_end = kc_extent_record_end(record);
        if (record->logical >= remove_end) {
            break;
        }
        if (!kc_extent_overlaps(record->logical, record_end, logical, remove_end)) {
            index++;
            continue;
        }

        if (logical <= record->logical && record_end <= remove_end) {
            kc_extent_shift_left(map, index);
            changed = 1;
            continue;
        }
        if (record->logical < logical && remove_end < record_end) {
            rc = kc_extent_split_for_remove(map, index, logical, remove_end);
            if (rc != 0) {
                return rc;
            }
            changed = 1;
            break;
        }
        if (logical <= record->logical) {
            kc_extent_trim_left(record, remove_end);
            changed = 1;
            index++;
            continue;
        }
        kc_extent_trim_right(record, logical);
        changed = 1;
        index++;
    }

    if (changed) {
        map->generation++;
        return 0;
    }
    return -ENOENT;
}

int kc_extent_map_lookup(const struct kc_extent_map *map,
                         uint32_t logical,
                         struct kc_extent_record *out)
{
    if (map == NULL || out == NULL) {
        return -EINVAL;
    }

    size_t index;
    int rc = kc_extent_find_index(map, logical, &index);
    if (rc != 0) {
        return rc;
    }
    *out = map->records[index];
    return 0;
}

int kc_extent_map_translate(const struct kc_extent_map *map,
                            uint32_t logical,
                            uint32_t *physical_out)
{
    struct kc_extent_record record;
    if (physical_out == NULL) {
        return -EINVAL;
    }
    int rc = kc_extent_map_lookup(map, logical, &record);
    if (rc != 0) {
        return rc;
    }
    *physical_out = record.physical + (logical - record.logical);
    return 0;
}

int kc_extent_map_next_gap(const struct kc_extent_map *map,
                           uint32_t start,
                           uint32_t *gap_start_out)
{
    if (map == NULL || gap_start_out == NULL) {
        return -EINVAL;
    }

    uint32_t cursor = start;
    for (size_t i = 0; i < map->count; ++i) {
        const struct kc_extent_record *record = &map->records[i];
        if (cursor < record->logical) {
            *gap_start_out = cursor;
            return 0;
        }
        if (kc_extent_contains(record, cursor)) {
            cursor = kc_extent_record_end(record);
        }
    }

    *gap_start_out = cursor;
    return 0;
}

struct kc_extent_map_stats kc_extent_map_stats(const struct kc_extent_map *map)
{
    struct kc_extent_map_stats stats;
    memset(&stats, 0, sizeof(stats));
    if (map == NULL) {
        return stats;
    }
    stats.ino = map->ino;
    stats.capacity = map->capacity;
    stats.extents = map->count;
    stats.total_blocks = kc_extent_total_blocks(map);
    stats.largest_run = kc_extent_largest_run(map);
    stats.holes_seen = map->holes_seen;
    stats.generation = map->generation;
    return stats;
}

int kc_extent_map_walk_dirty(const struct kc_extent_map *map,
                             size_t start_index,
                             struct kc_extent_record *out,
                             size_t *next_index_out)
{
    if (map == NULL || out == NULL || next_index_out == NULL) {
        return -EINVAL;
    }

    for (size_t i = start_index; i < map->count; ++i) {
        if ((map->records[i].flags & KC_EXTENT_F_DIRTY) != 0) {
            *out = map->records[i];
            *next_index_out = i + 1;
            return 0;
        }
    }
    return -ENOENT;
}

int kc_extent_map_mark_clean(struct kc_extent_map *map,
                             uint32_t logical,
                             uint32_t length)
{
    uint32_t end;
    if (map == NULL) {
        return -EINVAL;
    }
    int rc = kc_extent_range_end(logical, length, &end);
    if (rc != 0) {
        return rc;
    }

    int changed = 0;
    for (size_t i = 0; i < map->count; ++i) {
        struct kc_extent_record *record = &map->records[i];
        if (record->logical >= end) {
            break;
        }
        if (kc_extent_overlaps(record->logical, kc_extent_record_end(record), logical, end)) {
            if ((record->flags & KC_EXTENT_F_DIRTY) != 0) {
                record->flags &= ~KC_EXTENT_F_DIRTY;
                changed = 1;
            }
        }
    }
    if (!changed) {
        return -ENOENT;
    }
    map->generation++;
    return 0;
}