/*
 * @Description: 缓存与依赖测试的输出目录夹具
 * Copyright (c) 2026 by lizaterop@gmail.com, All Rights Reserved.
 */

#ifndef _INCLUDE_TEST_CACHE_UTIL_H_
#define _INCLUDE_TEST_CACHE_UTIL_H_

#include "test_harness.h"

char *cache_test_join(const char *left, const char *right);
char *cache_test_absolute(const char *path);
void cache_test_reset_path(const char *path);
CCBOOL cache_test_write_file(
    const char *path, const void *data, CCUINT64 size
);
CCBOOL cache_test_write_text(const char *path, const char *text);
CCBOOL cache_test_read_file(
    const char *path, void **data, CCUINT64 *size
);
CCBOOL cache_test_exists(const char *path);
void cache_test_sleep_ms(CCUINT32 milliseconds);

#endif
