#include <signal.h>
#include <stddef.h>

/* 原生系统 tag 与函数同名；unsafe 取消恒等规则后仍须保留 struct 拼写。 */
int main(void) {
    return sigaction(SIGUSR1, NULL, NULL) != 0;
}
