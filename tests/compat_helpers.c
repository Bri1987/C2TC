#include <arpa/inet.h>
#include <errno.h>
#include <sys/select.h>

/* 独立 C 编译，不包含 compat 目录；检查 helper 声明的真实链接名称。 */
uint32_t cpp2rust_ntohl(uint32_t value) { return ntohl(value); }
uint16_t cpp2rust_ntohs(uint16_t value) { return ntohs(value); }
uint32_t cpp2rust_htonl(uint32_t value) { return htonl(value); }
uint16_t cpp2rust_htons(uint16_t value) { return htons(value); }
int *cpp2rust_errno(void) { return &errno; }
void cpp2rust_fd_set(int fd, fd_set *set) { FD_SET(fd, set); }
void cpp2rust_fd_clr(int fd, fd_set *set) { FD_CLR(fd, set); }
int cpp2rust_fd_isset(int fd, const fd_set *set) { return FD_ISSET(fd, set); }
void cpp2rust_fd_zero(fd_set *set) { FD_ZERO(set); }
