#ifndef KC_DIRENT_H
#define KC_DIRENT_H

#include "kcache.h"

#define KC_DIRENT_INLINE_NAME 48
#define KC_DIRENT_FLAG_XATTR 1u
#define KC_DIRENT_FLAG_WHITEOUT 2u

struct kc_dirent {
    kc_ino_t ino;
    unsigned flags;
    char name[KC_DIRENT_INLINE_NAME];
};

struct kc_dirent_view {
    kc_ino_t ino;
    unsigned flags;
    const char *name;
};

int kc_dirent_init(struct kc_dirent *entry, kc_ino_t ino, const char *name, unsigned flags);
size_t kc_dirent_wire_size(const struct kc_dirent_view *view);
int kc_dirent_pack(const struct kc_dirent_view *view, unsigned char *out, size_t out_len);
int kc_dirent_make_journal_key(kc_ino_t dir, const char *name, char *out, size_t out_len);
int kc_dirent_replay_boundary_case(void);

#endif
