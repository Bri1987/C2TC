#ifndef C2TC_FRONTEND_NETINET_IN_H
#define C2TC_FRONTEND_NETINET_IN_H
#include_next <netinet/in.h>
// 源 C 解析也需看到同一 Linux ABI 常量。
#include "../../../rules_trustc/ip/ip_abi.h"
#endif
