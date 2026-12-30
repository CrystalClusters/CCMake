/*
 * @Description: 缓存与依赖测试的输出目录夹具
 * Copyright (c) 2026 by lizaterop@gmail.com, All Rights Reserved.
 */

#include "test_cache_util.h"

#include <cc_encoding.h>
#include <ccalloc.h>
#include <ccfiles.h>
#include <cchost.h>
#include <ccpath.h>
#include <cctime.h>

#include <stdio.h>
#include <string.h>

#define CACHE_TEST_COMMENT CC_DBG_REL_TAG("缓存测试夹具", NULL)

char *cache_test_join(const char *left, const char *right)
{
    return ccpath_join(left, right);
}

char *cache_test_absolute(const char *path)
{
    return ccpath_resolve(path, NULL);
}

void cache_test_reset_path(const char *path)
{
    if (!path || path[0] == '\0')
        return;
    CCFiles *fs = ccfiles_create();
    if (!fs)
        return;
    char *local_root = cc_utf8_to_local(
        ".", CC_LOCAL_SYSTEM
    );
    if (!local_root)
    {
        ccfiles_destroy(fs);
        return;
    }
    if (ccfiles_mount(
            fs, "/cache_test_cwd", local_root,
            CC_FS_MOUNT_DIR
        ) == CC_FS_OK)
    {
        char *virtual_path = ccpath_join(
            "/cache_test_cwd", path
        );
        if (virtual_path)
        {
            (void)ccfiles_remove_recursive(fs, virtual_path);
            ccalloc(virtual_path, 0, NULL);
        }
    }
    ccalloc(local_root, 0, NULL);
    ccfiles_destroy(fs);
}

CCBOOL cache_test_write_file(
    const char *path, const void *data, CCUINT64 size
)
{
    if (!path || (size > 0 && !data))
        return CCFALSE;
    char *absolute = NULL;
    char *parent = NULL;
    char *local_parent = NULL;
    char *local_path = NULL;
    FILE *stream = NULL;

    absolute = ccpath_resolve(path, NULL);
    if (!absolute)
        goto FailedtoWrite;
    parent = ccpath_parent(absolute);
    if (!parent)
        goto FailedtoWrite;
    local_parent = cc_utf8_to_local(
        parent, CC_LOCAL_SYSTEM
    );
    if (!local_parent ||
        cchost_mkdirs(local_parent) != CC_HOST_OK)
    {
        goto FailedtoWrite;
    }
    local_path = cc_utf8_to_local(
        absolute, CC_LOCAL_SYSTEM
    );
    if (!local_path)
        goto FailedtoWrite;
    stream = fopen(local_path, "wb");
    if (!stream)
        goto FailedtoWrite;
    if (size > 0 &&
        fwrite(data, 1, (CCUINT64)size, stream) !=
            (CCUINT64)size)
    {
        (void)fclose(stream);
        stream = NULL;
        goto FailedtoWrite;
    }
    if (fclose(stream) != 0)
    {
        stream = NULL;
        goto FailedtoWrite;
    }

    ccalloc(local_path, 0, NULL);
    ccalloc(local_parent, 0, NULL);
    ccalloc(parent, 0, NULL);
    ccalloc(absolute, 0, NULL);
    return CCTRUE;

FailedtoWrite:
    if (stream)
        (void)fclose(stream);
    if (local_path)
        ccalloc(local_path, 0, NULL);
    if (local_parent)
        ccalloc(local_parent, 0, NULL);
    if (parent)
        ccalloc(parent, 0, NULL);
    if (absolute)
        ccalloc(absolute, 0, NULL);
    return CCFALSE;
}

CCBOOL cache_test_write_text(const char *path, const char *text)
{
    if (!text)
        return CCFALSE;
    return cache_test_write_file(
        path, text, (CCUINT64)strlen(text)
    );
}

CCBOOL cache_test_read_file(
    const char *path, void **data, CCUINT64 *size
)
{
    if (!path || !data || !size)
        return CCFALSE;
    *data = NULL;
    *size = 0;
    char *absolute = ccpath_resolve(path, NULL);
    if (!absolute)
        return CCFALSE;
    char *local = cc_utf8_to_local(
        absolute, CC_LOCAL_SYSTEM
    );
    ccalloc(absolute, 0, NULL);
    if (!local)
        return CCFALSE;
    CCBOOL ok = cchost_read_all(local, data, size) == CC_HOST_OK
        ? CCTRUE : CCFALSE;
    ccalloc(local, 0, NULL);
    return ok;
}

CCBOOL cache_test_exists(const char *path)
{
    if (!path)
        return CCFALSE;
    char *absolute = ccpath_resolve(path, NULL);
    if (!absolute)
        return CCFALSE;
    char *local = cc_utf8_to_local(
        absolute, CC_LOCAL_SYSTEM
    );
    ccalloc(absolute, 0, NULL);
    if (!local)
        return CCFALSE;
    CCHostStat stat;
    CCINT32 result = cchost_stat(local, &stat);
    ccalloc(local, 0, NULL);
    return result == CC_HOST_OK &&
        stat.kind != CC_HOST_MISSING &&
        stat.kind != CC_HOST_DENIED ? CCTRUE : CCFALSE;
}

void cache_test_sleep_ms(CCUINT32 milliseconds)
{
    ccsleep(milliseconds * 1000u);
}
