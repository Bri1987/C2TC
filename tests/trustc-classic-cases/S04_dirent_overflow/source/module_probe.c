// 目录项模块隔离对照, 不是完整项目头文件通过的证据.
// kcache.h 为 dirent 提供的业务类型只有 kc_ino_t; 保留其原始定义,
// 不引入与本次目录项调用无关的缓存/锁/日志声明. 业务 .c/.h 不修改.
#include <stddef.h>
#include <stdint.h>
typedef uint64_t kc_ino_t;
#define KCACHE_H
#include "probe.c"
