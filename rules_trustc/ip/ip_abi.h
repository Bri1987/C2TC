#ifndef C2TC_RULE_SHIM_IP_ABI_H
#define C2TC_RULE_SHIM_IP_ABI_H
#include <netinet/in.h>
// 为缺少 IPPROTO_MPTCP 的 Linux 系统头补齐协议常量。
#if defined(__linux__) && !defined(IPPROTO_MPTCP)
enum { IPPROTO_MPTCP = 262 };
#define IPPROTO_MPTCP IPPROTO_MPTCP
#endif
#endif
