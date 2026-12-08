#ifndef C2TC_TEST_CSTRING_SHIM_H
#define C2TC_TEST_CSTRING_SHIM_H

/* 测试原生返回静态消息、写入 buffer 两条路径，包含非 UTF-8 字节。 */
#define C2TC_TEST_ERROR_STATIC 25001
#define C2TC_TEST_ERROR_BUFFER 25002
extern const char c2tc_test_static_error[];
extern const char c2tc_test_buffer_error[];

/* 检查原生字符折叠委托，不依赖机器是否安装单字节 locale。 */
void c2tc_test_casefold_begin(void);
unsigned int c2tc_test_casefold_end(void);

#endif
