#ifndef C2TC_TEST_QUERIES_SHIM_H
#define C2TC_TEST_QUERIES_SHIM_H
void c2tc_test_interfaces(int mode);
int c2tc_test_interface_frees(void);
void c2tc_test_dns_reset(void);
int c2tc_test_dns_calls(void);
int c2tc_test_dns_frees(void);
int c2tc_test_dns_hints(void);
#endif
