#ifndef NATIVE_EXTERNAL_API_H
#define NATIVE_EXTERNAL_API_H
#include <stddef.h>

const char *native_api_echo(const char *text);
int native_api_is_echo(const char *(*candidate)(const char *));
int native_api_apply(int *values, size_t count, int (*transform)(int));
int native_api_format(char *buffer, size_t size, const char *format, ...);
#endif
