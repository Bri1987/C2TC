#include "kc_dirent.h"

#include <errno.h>
#include <stdio.h>
#include <string.h>

struct kc_dirent_wire_header {
    uint64_t ino;
    uint16_t name_len;
    uint16_t flags;
};

static size_t dirent_name_len(const char *name)
{
    size_t n = 0;
    while (name != NULL && name[n] != '\0' && n < KC_DIRENT_INLINE_NAME * 4u) {
        n++;
    }
    return n;
}

int kc_dirent_init(struct kc_dirent *entry, kc_ino_t ino, const char *name, unsigned flags)
{
    if (entry == NULL || name == NULL) {
        return -EINVAL;
    }

    size_t n = dirent_name_len(name);
    if (n >= sizeof(entry->name)) {
        return -ENAMETOOLONG;
    }

    entry->ino = ino;
    entry->flags = flags;
    memcpy(entry->name, name, n + 1);
    return 0;
}

size_t kc_dirent_wire_size(const struct kc_dirent_view *view)
{
    if (view == NULL || view->name == NULL) {
        return 0;
    }

    size_t name_len = dirent_name_len(view->name);
    size_t xattr = (view->flags & KC_DIRENT_FLAG_XATTR) != 0 ? sizeof(uint32_t) : 0;
    return sizeof(struct kc_dirent_wire_header) + name_len + xattr;
}

int kc_dirent_pack(const struct kc_dirent_view *view, unsigned char *out, size_t out_len)
{
    if (view == NULL || view->name == NULL || out == NULL) {
        return -EINVAL;
    }

    size_t name_len = dirent_name_len(view->name);
    size_t need = kc_dirent_wire_size(view);
    if (out_len < need) {
        return -ENOSPC;
    }

    struct kc_dirent_wire_header hdr = {
        .ino = view->ino,
        .name_len = (uint16_t)name_len,
        .flags = (uint16_t)view->flags,
    };
    memcpy(out, &hdr, sizeof(hdr));
    memcpy(out + sizeof(hdr), view->name, name_len + 1);
    if ((view->flags & KC_DIRENT_FLAG_XATTR) != 0) {
        uint32_t tag = 0x58415454u;
        memcpy(out + sizeof(hdr) + name_len + 1, &tag, sizeof(tag));
    }
    return 0;
}

int kc_dirent_make_journal_key(kc_ino_t dir, const char *name, char *out, size_t out_len)
{
    if (name == NULL || out == NULL || out_len == 0) {
        return -EINVAL;
    }
    int n = snprintf(out, out_len, "%llu:%s", (unsigned long long)dir, name);
    if (n < 0 || (size_t)n >= out_len) {
        return -ENOSPC;
    }
    return 0;
}

static void dirent_write_xattr_tail(unsigned char *record, size_t header, size_t name_len)
{
    uint32_t tag = 0x58415454u;
    memcpy(record + header + name_len + 1u, &tag, sizeof(tag));
}

int kc_dirent_replay_boundary_case(void)
{
    const char name[] = "abcdefghijklmnop";
    unsigned char packet[sizeof(struct kc_dirent_wire_header) + 16u + sizeof(uint32_t)];
    struct kc_dirent_wire_header hdr = {
        .ino = 99,
        .name_len = 16,
        .flags = KC_DIRENT_FLAG_XATTR,
    };
    memcpy(packet, &hdr, sizeof(hdr));
    memcpy(packet + sizeof(hdr), name, sizeof(name));
    dirent_write_xattr_tail(packet, sizeof(hdr), 16u);
    return (int)packet[0];
}
