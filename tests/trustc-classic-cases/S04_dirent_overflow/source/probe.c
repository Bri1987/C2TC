// 只补测试入口. original/ 中的业务源码与原项目逐字节一致.
#include "original/src/dirent.c"

#include <stdlib.h>

static int normal_cases(void)
{
    struct kc_dirent entry;
    if (kc_dirent_init(&entry, 55, "shadow", KC_DIRENT_FLAG_XATTR) != 0)
        return 1;
    if (entry.ino != 55 || entry.flags != KC_DIRENT_FLAG_XATTR ||
        strcmp(entry.name, "shadow") != 0)
        return 2;
    if (kc_dirent_init(NULL, 55, "name", 0) != -EINVAL ||
        kc_dirent_init(&entry, 55, NULL, 0) != -EINVAL)
        return 3;
    char long_name[KC_DIRENT_INLINE_NAME + 1];
    memset(long_name, 'x', KC_DIRENT_INLINE_NAME);
    long_name[KC_DIRENT_INLINE_NAME] = '\0';
    if (kc_dirent_init(&entry, 55, long_name, 0) != -ENAMETOOLONG)
        return 4;

    struct kc_dirent_view view = {
        .ino = entry.ino, .flags = entry.flags, .name = entry.name
    };
    size_t need = kc_dirent_wire_size(&view);
    if (need != sizeof(struct kc_dirent_wire_header) + 6 + sizeof(uint32_t))
        return 5;
    if (kc_dirent_wire_size(NULL) != 0)
        return 6;
    unsigned char packet[128] = {0};
    if (kc_dirent_pack(&view, packet, sizeof(packet)) != 0)
        return 7;
    struct kc_dirent_wire_header decoded;
    memcpy(&decoded, packet, sizeof(decoded));
    if (decoded.ino != 55 || decoded.name_len != 6 ||
        decoded.flags != KC_DIRENT_FLAG_XATTR)
        return 8;
    if (memcmp(packet + sizeof(decoded), "shadow", 7) != 0)
        return 9;
    uint32_t tag = 0;
    memcpy(&tag, packet + sizeof(decoded) + 7, sizeof(tag));
    if (tag != 0x58415454u)
        return 10;
    if (kc_dirent_pack(&view, packet, need - 1) != -ENOSPC ||
        kc_dirent_pack(NULL, packet, sizeof(packet)) != -EINVAL ||
        kc_dirent_pack(&view, NULL, sizeof(packet)) != -EINVAL)
        return 11;

    char key[64];
    if (kc_dirent_make_journal_key(55, entry.name, key, sizeof(key)) != 0 ||
        strcmp(key, "55:shadow") != 0)
        return 12;
    char short_key[4];
    if (kc_dirent_make_journal_key(55, entry.name, short_key, sizeof(short_key))
            != -ENOSPC || strcmp(short_key, "55:") != 0)
        return 13;
    if (kc_dirent_make_journal_key(55, entry.name, key, 0) != -EINVAL)
        return 14;
    puts("dirent normal cases passed");
    return 0;
}

int main(int argc, char **argv)
{
    (void)argv;
    if (argc > 1)
        return kc_dirent_replay_boundary_case();
    return normal_cases();
}
