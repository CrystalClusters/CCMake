/*
 * @Description: 解析 .d 依赖文件并比较目标时间
 * Copyright (c) 2026 by lizaterop@gmail.com, All Rights Reserved.
 */

#include "mk_depfile.h"

#include <ccalloc.h>
#include <cc_encoding.h>
#include <cchost.h>
#include <ccpath.h>

#include <string.h>

#define MK_DEPFILE_COMMENT CC_DBG_REL_TAG(".d 依赖解析", NULL)

static CCBOOL dep_is_alpha(char c)
{
    return (c >= 'A' && c <= 'Z') ||
        (c >= 'a' && c <= 'z') ? CCTRUE : CCFALSE;
}

static CCBOOL dep_is_space(char c)
{
    return c == ' ' || c == '\t' ? CCTRUE : CCFALSE;
}

static CCBOOL dep_path_stat(
    const char *path, const char *work_dir,
    CCHostStat *stat, CCBOOL *exists
)
{
    char *absolute = NULL;
    char *local = NULL;
    *exists = CCFALSE;

    absolute = ccpath_resolve(path, work_dir);
    if (!absolute)
        goto FailedtoCheck;
    local = cc_utf8_to_local(absolute, CC_LOCAL_SYSTEM);
    if (!local)
        goto FailedtoCheck;
    if (cchost_stat(local, stat) == CC_HOST_OK &&
        stat->kind == CC_HOST_FILE)
    {
        *exists = CCTRUE;
    }
    ccalloc(local, 0, NULL);
    ccalloc(absolute, 0, NULL);
    return CCTRUE;

FailedtoCheck:
    if (local)
        ccalloc(local, 0, NULL);
    if (absolute)
        ccalloc(absolute, 0, NULL);
    return CCFALSE;
}

static CCBOOL dep_dependency_newer(
    const char *path, const char *work_dir,
    CCUINT64 target_mtime_ns, CCBOOL *is_newer
)
{
    CCHostStat stat;
    CCBOOL exists = CCFALSE;
    if (!dep_path_stat(path, work_dir, &stat, &exists))
        return CCFALSE;
    *is_newer = !exists || stat.mtime_ns > target_mtime_ns
        ? CCTRUE : CCFALSE;
    return CCTRUE;
}

static CCBOOL dep_is_drive_colon(
    const char *token, CCUINT64 token_len,
    const char *data, CCUINT64 size, CCUINT64 pos
)
{
    if (token_len != 1 || !dep_is_alpha(token[0]) ||
        pos + 1 >= size)
    {
        return CCFALSE;
    }
    return data[pos + 1] == '/' || data[pos + 1] == '\\'
        ? CCTRUE : CCFALSE;
}

static CCBOOL depfile_parse_newer(
    const char *data, CCUINT64 size,
    const char *work_dir, CCUINT64 target_mtime_ns,
    CCBOOL *newer
)
{
    char *token = ccalloc(
        NULL, size + 1, MK_DEPFILE_COMMENT
    );
    if (!token)
        return CCFALSE;

    CCUINT64 token_len = 0;
    CCUINT64 pos = 0;
    CCUINT32 target_count = 0;
    CCBOOL seen_colon = CCFALSE;
    CCBOOL found_rule = CCFALSE;
    CCBOOL found_newer = CCFALSE;

    while (pos < size && !found_newer)
    {
        char c = data[pos];
        if (c == '\\' && pos + 1 < size &&
            (data[pos + 1] == '\n' ||
             (data[pos + 1] == '\r' &&
              pos + 2 < size && data[pos + 2] == '\n')))
        {
            if (token_len > 0)
            {
                if (seen_colon)
                {
                    token[token_len] = '\0';
                    if (!dep_dependency_newer(
                            token, work_dir,
                            target_mtime_ns, &found_newer
                        ))
                    {
                        goto FailedtoParse;
                    }
                }
                else
                {
                    target_count++;
                }
                token_len = 0;
            }
            pos += data[pos + 1] == '\r' ? 3 : 2;
            continue;
        }
        if (c == '\\' && pos + 1 < size &&
            (data[pos + 1] == ' ' ||
             data[pos + 1] == '#' ||
             data[pos + 1] == '\\'))
        {
            token[token_len++] = data[pos + 1];
            pos += 2;
            continue;
        }
        if (c == '$' && pos + 1 < size && data[pos + 1] == '$')
        {
            token[token_len++] = '$';
            pos += 2;
            continue;
        }
        if (c == '#')
        {
            if (seen_colon && token_len > 0)
            {
                token[token_len] = '\0';
                if (!dep_dependency_newer(
                        token, work_dir,
                        target_mtime_ns, &found_newer
                    ))
                {
                    goto FailedtoParse;
                }
                token_len = 0;
            }
            while (pos < size &&
                   data[pos] != '\n' && data[pos] != '\r')
            {
                pos++;
            }
            continue;
        }
        if (c == '\r' || c == '\n')
        {
            if (seen_colon && token_len > 0)
            {
                token[token_len] = '\0';
                if (!dep_dependency_newer(
                        token, work_dir,
                        target_mtime_ns, &found_newer
                    ))
                {
                    goto FailedtoParse;
                }
            }
            token_len = 0;
            target_count = 0;
            seen_colon = CCFALSE;
            pos++;
            if (c == '\r' && pos < size && data[pos] == '\n')
                pos++;
            continue;
        }
        if (dep_is_space(c))
        {
            if (seen_colon && token_len > 0)
            {
                token[token_len] = '\0';
                if (!dep_dependency_newer(
                        token, work_dir,
                        target_mtime_ns, &found_newer
                    ))
                {
                    goto FailedtoParse;
                }
            }
            else if (!seen_colon && token_len > 0)
            {
                target_count++;
            }
            token_len = 0;
            pos++;
            continue;
        }
        if (c == ':' &&
            (seen_colon ||
             dep_is_drive_colon(
                 token, token_len, data, size, pos
             )))
        {
            token[token_len++] = c;
            pos++;
            continue;
        }
        if (c == ':' && !seen_colon)
        {
            if (token_len > 0)
            {
                target_count++;
                token_len = 0;
            }
            if (target_count > 0)
            {
                seen_colon = CCTRUE;
                found_rule = CCTRUE;
            }
            pos++;
            continue;
        }

        token[token_len++] = c;
        pos++;
    }

    if (!found_newer && seen_colon && token_len > 0)
    {
        token[token_len] = '\0';
        if (!dep_dependency_newer(
                token, work_dir,
                target_mtime_ns, &found_newer
            ))
        {
            goto FailedtoParse;
        }
    }

    *newer = !found_rule || found_newer ? CCTRUE : CCFALSE;
    ccalloc(token, 0, NULL);
    return CCTRUE;

FailedtoParse:
    ccalloc(token, 0, NULL);
    return CCFALSE;
}

CCBOOL mk_depfile_newer(
    const char *target, const char *depfile,
    const char *work_dir, CCBOOL *newer
)
{
    if (!newer)
        return CCFALSE;
    *newer = CCTRUE;
    if (!target || !depfile)
        return CCTRUE;

    CCHostStat target_stat;
    CCBOOL target_exists = CCFALSE;
    if (!dep_path_stat(
            target, work_dir, &target_stat, &target_exists
        ))
    {
        return CCFALSE;
    }
    if (!target_exists)
        return CCTRUE;

    CCHostStat depfile_stat;
    CCBOOL depfile_exists = CCFALSE;
    if (!dep_path_stat(
            depfile, work_dir, &depfile_stat, &depfile_exists
        ))
    {
        return CCFALSE;
    }
    if (!depfile_exists)
        return CCTRUE;

    char *absolute = NULL;
    char *local = NULL;
    void *data = NULL;
    CCUINT64 size = 0;
    CCBOOL ok = CCTRUE;
    absolute = ccpath_resolve(depfile, work_dir);
    if (!absolute)
    {
        ok = CCFALSE;
        goto FailedtoReadDepfile;
    }
    local = cc_utf8_to_local(absolute, CC_LOCAL_SYSTEM);
    if (!local)
    {
        ok = CCFALSE;
        goto FailedtoReadDepfile;
    }
    if (cchost_read_all(local, &data, &size) != CC_HOST_OK)
        goto FailedtoReadDepfile;
    if (!depfile_parse_newer(
            (const char *)data, size, work_dir,
            target_stat.mtime_ns, newer
        ))
    {
        ok = CCFALSE;
        goto FailedtoReadDepfile;
    }

FailedtoReadDepfile:
    if (data)
        ccalloc(data, 0, NULL);
    if (local)
        ccalloc(local, 0, NULL);
    if (absolute)
        ccalloc(absolute, 0, NULL);
    return ok;
}
