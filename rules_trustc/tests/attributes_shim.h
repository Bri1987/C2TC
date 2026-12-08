#ifndef C2TC_TEST_ATTRIBUTES_SHIM_H
#define C2TC_TEST_ATTRIBUTES_SHIM_H
#include <termios.h>
void c2tc_test_terminal_unknown(int enabled);
const struct termios *c2tc_test_terminal_snapshot(void);
int c2tc_test_terminal_action(void);
void c2tc_test_xattr_close_source(int logical);
int c2tc_test_xattr_fd(void);
#endif
