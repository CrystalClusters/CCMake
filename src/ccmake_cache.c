/*
 * @Description: CCMake 文件缓存与命令缓存持久化
 * Copyright (c) 2026 by lizaterop@gmail.com, All Rights Reserved.
 */

#include "ccmake_cache.h"
#include "mk/mk_safe.h"

#include <cc_dyn.h>
#include <cc_encoding.h>
#include <cc_hash.h>
#include <ccalloc.h>
#include <ccfiles.h>
#include <cchost.h>
#include <ccpath.h>
#include <ccthread.h>

#include <string.h>

#define CCMAKE_CACHE_COMMENT \
    CC_DBG_REL_TAG(".ccmake 缓存", NULL)

#define CCMAKE_CACHE_MAGIC "CCMC1"
#define CCMAKE_CACHE_U32_MAX ((CCUINT64)0xFFFFFFFFu)

typedef enum ccmake_cache_record_kind {
    CCMAKE_CACHE_RECORD_FILE = 0,
    CCMAKE_CACHE_RECORD_COMMAND
} CCMakeCacheRecordKind;

typedef struct ccmake_cache_entry {
    CCMakeCacheRecordKind kind;
    char *key;
    CCUINT64 mtime_ns;
    CCUINT64 size;
    CCMd5Digest digest;
    CCBOOL persisted;
} CCMakeCacheEntry;

typedef struct ccmake_cache_buffer {
    char *data;
    CCUINT64 size;
    CCUINT64 capacity;
} CCMakeCacheBuffer;

typedef enum ccmake_cache_file_state {
    CCMAKE_CACHE_FILE_OK = 0,
    CCMAKE_CACHE_FILE_MISSING,
    CCMAKE_CACHE_FILE_ERROR
} CCMakeCacheFileState;

static struct {
    CCBOOL enabled;
    CCBOOL explicit_dirty;
    CCLock lock;
    char *work_dir;
    char *dir;
    char *state_path;
    CCDyn entries; /* CCMakeCacheEntry[] */
} g_cache;

static CCBOOL cache_buffer_append(
    CCMakeCacheBuffer *buffer, const char *data, CCUINT64 size
)
{
    if (size > (CCUINT64)-1 - buffer->size - 1)
        return CCFALSE;
    CCUINT64 required = buffer->size + size + 1;
    if (required > buffer->capacity)
    {
        CCUINT64 capacity = buffer->capacity ? buffer->capacity : 256;
        while (capacity < required)
        {
            if (capacity > ((CCUINT64)-1) / 2)
            {
                capacity = required;
                break;
            }
            capacity *= 2;
        }
        char *grown = ccalloc(
            buffer->data, capacity, CCMAKE_CACHE_COMMENT
        );
        if (!grown)
            return CCFALSE;
        buffer->data = grown;
        buffer->capacity = capacity;
    }
    if (size > 0)
        memcpy(buffer->data + buffer->size, data, (CCUINT64)size);
    buffer->size += size;
    buffer->data[buffer->size] = '\0';
    return CCTRUE;
}

static CCBOOL cache_buffer_hex(
    CCMakeCacheBuffer *buffer, const char *text, CCUINT64 len
)
{
    static const char digits[] = "0123456789abcdef";
    for (CCUINT64 i = 0; i < len; i++)
    {
        char pair[2];
        CCUINT8 byte = (CCUINT8)text[i];
        pair[0] = digits[byte >> 4];
        pair[1] = digits[byte & 0x0f];
        if (!cache_buffer_append(buffer, pair, 2))
            return CCFALSE;
    }
    return CCTRUE;
}

static CCBOOL cache_buffer_u64(
    CCMakeCacheBuffer *buffer, CCUINT64 value
)
{
    char digits[32];
    CCUINT32 count = 0;
    do
    {
        digits[count++] = (char)('0' + (value % 10));
        value /= 10;
    } while (value != 0);

    char text[32];
    for (CCUINT32 i = 0; i < count; i++)
        text[i] = digits[count - i - 1];
    return cache_buffer_append(buffer, text, count);
}

static CCINT32 cache_hex_value(char c)
{
    if (c >= '0' && c <= '9')
        return (CCINT32)(c - '0');
    if (c >= 'a' && c <= 'f')
        return (CCINT32)(c - 'a' + 10);
    if (c >= 'A' && c <= 'F')
        return (CCINT32)(c - 'A' + 10);
    return -1;
}

static char *cache_hex_decode(const char *text, CCUINT32 len)
{
    if (len == 0 || (len % 2) != 0)
        return NULL;
    char *out = ccalloc(
        NULL, (CCUINT64)(len / 2) + 1, CCMAKE_CACHE_COMMENT
    );
    if (!out)
        return NULL;
    for (CCUINT32 i = 0; i < len; i += 2)
    {
        CCINT32 high = cache_hex_value(text[i]);
        CCINT32 low = cache_hex_value(text[i + 1]);
        if (high < 0 || low < 0)
        {
            ccalloc(out, 0, NULL);
            return NULL;
        }
        out[i / 2] = (char)((high << 4) | low);
    }
    out[len / 2] = '\0';
    return out;
}

static void cache_digest_hex(
    const CCMd5Digest *digest, char out[33]
)
{
    static const char digits[] = "0123456789abcdef";
    for (CCUINT32 i = 0; i < CC_MD5_DIGEST_SIZE; i++)
    {
        out[i * 2] = digits[digest->bytes[i] >> 4];
        out[i * 2 + 1] = digits[digest->bytes[i] & 0x0f];
    }
    out[32] = '\0';
}

static CCBOOL cache_parse_digest(
    const char *text, CCUINT32 len, CCMd5Digest *digest
)
{
    if (len != 32)
        return CCFALSE;
    for (CCUINT32 i = 0; i < CC_MD5_DIGEST_SIZE; i++)
    {
        CCINT32 high = cache_hex_value(text[i * 2]);
        CCINT32 low = cache_hex_value(text[i * 2 + 1]);
        if (high < 0 || low < 0)
            return CCFALSE;
        digest->bytes[i] = (CCUINT8)((high << 4) | low);
    }
    return CCTRUE;
}

static CCBOOL cache_parse_u64(
    const char *text, CCUINT32 len, CCUINT64 *out
)
{
    if (len == 0)
        return CCFALSE;
    CCUINT64 value = 0;
    for (CCUINT32 i = 0; i < len; i++)
    {
        if (text[i] < '0' || text[i] > '9')
            return CCFALSE;
        CCUINT64 digit = (CCUINT64)(text[i] - '0');
        if (value > ((CCUINT64)-1 - digit) / 10)
            return CCFALSE;
        value = value * 10 + digit;
    }
    *out = value;
    return CCTRUE;
}

static CCBOOL cache_take_field(
    const char *line, CCUINT32 len, CCUINT32 *offset,
    const char **field, CCUINT32 *field_len
)
{
    CCUINT32 start = *offset;
    while (*offset < len && line[*offset] == ' ')
        (*offset)++;
    start = *offset;
    while (*offset < len && line[*offset] != ' ')
        (*offset)++;
    if (*offset == start)
        return CCFALSE;
    *field = line + start;
    *field_len = *offset - start;
    while (*offset < len && line[*offset] == ' ')
        (*offset)++;
    return CCTRUE;
}

static CCMakeCacheEntry *cache_find(
    CCMakeCacheRecordKind kind, const char *key
)
{
    CCMakeCacheEntry *items =
        (CCMakeCacheEntry *)g_cache.entries.array;
    CCUINT32 count = g_cache.entries.size /
        (CCUINT32)sizeof(CCMakeCacheEntry);
    for (CCUINT32 i = 0; i < count; i++)
    {
        if (items[i].kind != kind)
            continue;
        CCBOOL equal = kind == CCMAKE_CACHE_RECORD_FILE
            ? ccpath_equal(items[i].key, key)
            : (strcmp(items[i].key, key) == 0 ? CCTRUE : CCFALSE);
        if (equal)
            return &items[i];
    }
    return NULL;
}

// key 的所有权在成功时转移给动态数组；失败时仍由调用方释放。
static CCBOOL cache_upsert_owned(
    CCMakeCacheRecordKind kind, char *key,
    CCUINT64 mtime_ns, CCUINT64 size,
    const CCMd5Digest *digest, CCBOOL persisted
)
{
    CCMakeCacheEntry *existing = cache_find(kind, key);
    if (existing)
    {
        existing->mtime_ns = mtime_ns;
        existing->size = size;
        existing->digest = *digest;
        if (persisted)
            existing->persisted = CCTRUE;
        ccalloc(key, 0, NULL);
        return CCTRUE;
    }

    CCMakeCacheEntry item;
    memset(&item, 0, sizeof(item));
    item.kind = kind;
    item.key = key;
    item.mtime_ns = mtime_ns;
    item.size = size;
    item.digest = *digest;
    item.persisted = persisted;
    return mk_dyn_push(
        &g_cache.entries,
        (CCUINT32)sizeof(CCMakeCacheEntry),
        (CCINT32)sizeof(CCMakeCacheEntry),
        &item
    );
}

static CCBOOL cache_parse_file_record(
    const char *line, CCUINT32 len
)
{
    const char *field_hex = NULL;
    const char *field_mtime = NULL;
    const char *field_size = NULL;
    const char *field_digest = NULL;
    CCUINT32 len_hex = 0;
    CCUINT32 len_mtime = 0;
    CCUINT32 len_size = 0;
    CCUINT32 len_digest = 0;
    CCUINT32 offset = 0;
    if (!cache_take_field(
            line, len, &offset, &field_hex, &len_hex
        ) ||
        !cache_take_field(
            line, len, &offset, &field_mtime, &len_mtime
        ) ||
        !cache_take_field(
            line, len, &offset, &field_size, &len_size
        ) ||
        !cache_take_field(
            line, len, &offset, &field_digest, &len_digest
        ) ||
        offset != len)
    {
        return CCTRUE;
    }

    CCUINT64 mtime_ns = 0;
    CCUINT64 size = 0;
    CCMd5Digest digest;
    if (!cache_parse_u64(field_mtime, len_mtime, &mtime_ns) ||
        !cache_parse_u64(field_size, len_size, &size) ||
        !cache_parse_digest(field_digest, len_digest, &digest))
    {
        return CCTRUE;
    }

    char *key = cache_hex_decode(field_hex, len_hex);
    if (!key)
        return CCTRUE;
    if (!cache_upsert_owned(
            CCMAKE_CACHE_RECORD_FILE, key, mtime_ns, size,
            &digest, CCTRUE
        )
    )
    {
        ccalloc(key, 0, NULL);
        return CCFALSE;
    }
    return CCTRUE;
}

static CCBOOL cache_parse_command_record(
    const char *line, CCUINT32 len
)
{
    const char *field_hex = NULL;
    const char *field_digest = NULL;
    CCUINT32 len_hex = 0;
    CCUINT32 len_digest = 0;
    CCUINT32 offset = 0;
    if (!cache_take_field(
            line, len, &offset, &field_hex, &len_hex
        ) ||
        !cache_take_field(
            line, len, &offset, &field_digest, &len_digest
        ) ||
        offset != len)
    {
        return CCTRUE;
    }

    CCMd5Digest digest;
    if (!cache_parse_digest(field_digest, len_digest, &digest))
        return CCTRUE;
    char *key = cache_hex_decode(field_hex, len_hex);
    if (!key)
        return CCTRUE;
    if (!cache_upsert_owned(
            CCMAKE_CACHE_RECORD_COMMAND, key, 0, 0,
            &digest, CCTRUE
        )
    )
    {
        ccalloc(key, 0, NULL);
        return CCFALSE;
    }
    return CCTRUE;
}

static CCBOOL cache_parse(const char *text, CCUINT64 size)
{
    CCUINT64 offset = 0;
    CCBOOL have_header = CCFALSE;
    while (offset < size)
    {
        CCUINT64 start = offset;
        while (offset < size && text[offset] != '\n')
            offset++;
        CCUINT64 line_len = offset - start;
        if (offset < size)
            offset++;
        if (line_len > 0 &&
            text[start + line_len - 1] == '\r')
        {
            line_len--;
        }

        const char *line = text + start;
        if (!have_header)
        {
            if (line_len == (CCUINT64)strlen(CCMAKE_CACHE_MAGIC) &&
                memcmp(
                    line, CCMAKE_CACHE_MAGIC, (CCUINT64)line_len
                ) == 0)
            {
                have_header = CCTRUE;
                continue;
            }
            return CCFALSE;
        }

        if (line_len < 3 || line[1] != ' ')
            continue;
        if (line[0] == 'F')
        {
            if (!cache_parse_file_record(
                    line + 2, (CCUINT32)(line_len - 2)
                ))
            {
                return CCFALSE;
            }
        }
        else if (line[0] == 'C')
        {
            if (!cache_parse_command_record(
                    line + 2, (CCUINT32)(line_len - 2)
                ))
            {
                return CCFALSE;
            }
        }
    }
    return have_header ? CCTRUE : CCFALSE;
}

static void cache_load(void)
{
    char *local = cc_utf8_to_local(
        g_cache.state_path, CC_LOCAL_SYSTEM
    );
    if (!local)
        return;
    void *data = NULL;
    CCUINT64 size = 0;
    if (cchost_read_all(local, &data, &size) == CC_HOST_OK)
    {
        (void)cache_parse((const char *)data, size);
        ccalloc(data, 0, NULL);
    }
    ccalloc(local, 0, NULL);
}

static CCBOOL cache_hash_file(
    const char *local_path, CCMd5Digest *digest
)
{
    void *data = NULL;
    CCUINT64 size = 0;
    if (cchost_read_all(local_path, &data, &size) != CC_HOST_OK)
        return CCFALSE;
    CCHashInput input;
    memset(&input, 0, sizeof(input));
    input.data = data;
    input.size = size;
    CCINT32 result = cc_md5(&input, digest);
    ccalloc(data, 0, NULL);
    return result == CC_FS_OK ? CCTRUE : CCFALSE;
}

static CCMakeCacheFileState cache_file_measure(
    const char *absolute, CCHostStat *stat, CCMd5Digest *digest
)
{
    char *local = cc_utf8_to_local(
        absolute, CC_LOCAL_SYSTEM
    );
    if (!local)
        return CCMAKE_CACHE_FILE_ERROR;
    if (cchost_stat(local, stat) != CC_HOST_OK ||
        stat->kind != CC_HOST_FILE)
    {
        ccalloc(local, 0, NULL);
        return CCMAKE_CACHE_FILE_MISSING;
    }

    void *data = NULL;
    CCUINT64 size = 0;
    if (cchost_read_all(local, &data, &size) != CC_HOST_OK)
    {
        ccalloc(local, 0, NULL);
        return CCMAKE_CACHE_FILE_ERROR;
    }
    CCHashInput input;
    memset(&input, 0, sizeof(input));
    input.data = data;
    input.size = size;
    CCINT32 result = cc_md5(&input, digest);
    ccalloc(data, 0, NULL);
    ccalloc(local, 0, NULL);
    return result == CC_FS_OK
        ? CCMAKE_CACHE_FILE_OK : CCMAKE_CACHE_FILE_ERROR;
}

static void cache_write_le32(CCUINT8 *dst, CCUINT32 value)
{
    dst[0] = (CCUINT8)(value & 0xffu);
    dst[1] = (CCUINT8)((value >> 8) & 0xffu);
    dst[2] = (CCUINT8)((value >> 16) & 0xffu);
    dst[3] = (CCUINT8)((value >> 24) & 0xffu);
}

static CCBOOL cache_command_digest(
    const char *key, const char *program,
    const char *const *argv, CCUINT32 argc,
    CCMd5Digest *digest
)
{
    if (!key || key[0] == '\0' || !program || program[0] == '\0' ||
        (argc > 0 && !argv))
    {
        return CCFALSE;
    }
    CCUINT64 program_len = (CCUINT64)strlen(program);
    if (program_len > CCMAKE_CACHE_U32_MAX)
        return CCFALSE;
    CCUINT64 total = 8 + program_len;
    if (total > CCMAKE_CACHE_U32_MAX)
        return CCFALSE;

    for (CCUINT32 i = 0; i < argc; i++)
    {
        if (!argv[i])
            return CCFALSE;
        CCUINT64 arg_len = (CCUINT64)strlen(argv[i]);
        if (arg_len > CCMAKE_CACHE_U32_MAX - 4 ||
            total > CCMAKE_CACHE_U32_MAX - 4 - arg_len)
        {
            return CCFALSE;
        }
        total += 4 + arg_len;
    }

    CCUINT8 *serialized = (CCUINT8 *)ccalloc(
        NULL, total, CCMAKE_CACHE_COMMENT
    );
    if (!serialized)
        return CCFALSE;

    CCUINT64 offset = 0;
    cache_write_le32(serialized + offset, argc);
    offset += 4;
    cache_write_le32(serialized + offset, (CCUINT32)program_len);
    offset += 4;
    memcpy(serialized + offset, program, program_len);
    offset += program_len;
    for (CCUINT32 i = 0; i < argc; i++)
    {
        CCUINT64 arg_len = (CCUINT64)strlen(argv[i]);
        cache_write_le32(serialized + offset, (CCUINT32)arg_len);
        offset += 4;
        memcpy(serialized + offset, argv[i], arg_len);
        offset += arg_len;
    }

    CCHashInput input;
    memset(&input, 0, sizeof(input));
    input.data = serialized;
    input.size = total;
    CCINT32 result = cc_md5(&input, digest);
    ccalloc(serialized, 0, NULL);
    return result == CC_FS_OK ? CCTRUE : CCFALSE;
}

CCBOOL ccmake_cache_init(const char *work_dir)
{
    ccmake_cache_shutdown();
    g_cache.lock = cc_create_lock();
    if (!g_cache.lock)
        return CCFALSE;
    char *base = ccpath_resolve(
        work_dir && work_dir[0] ? work_dir : ".", NULL
    );
    if (!base)
    {
        ccmake_cache_shutdown();
        return CCFALSE;
    }
    g_cache.work_dir = base;
    g_cache.dir = ccpath_join(base, ".ccmake_cache");
    g_cache.state_path = g_cache.dir
        ? ccpath_join(g_cache.dir, "state") : NULL;
    if (!g_cache.dir || !g_cache.state_path)
    {
        ccmake_cache_shutdown();
        return CCFALSE;
    }
    char *local_dir = cc_utf8_to_local(
        g_cache.dir, CC_LOCAL_SYSTEM
    );
    if (!local_dir ||
        cchost_mkdirs(local_dir) != CC_HOST_OK)
    {
        if (local_dir)
            ccalloc(local_dir, 0, NULL);
        ccmake_cache_shutdown();
        return CCFALSE;
    }
    ccalloc(local_dir, 0, NULL);
    g_cache.enabled = CCTRUE;
    cc_lock(g_cache.lock);
    cache_load();
    cc_unlock(g_cache.lock);
    return CCTRUE;
}

void ccmake_cache_shutdown(void)
{
    CCLock lock = g_cache.lock;
    if (lock)
        cc_lock(lock);
    CCMakeCacheEntry *items =
        (CCMakeCacheEntry *)g_cache.entries.array;
    CCUINT32 count = g_cache.entries.size /
        (CCUINT32)sizeof(CCMakeCacheEntry);
    for (CCUINT32 i = 0; i < count; i++)
        ccalloc(items[i].key, 0, NULL);
    if (g_cache.entries.array)
        ccalloc(g_cache.entries.array, 0, NULL);
    if (g_cache.work_dir)
        ccalloc(g_cache.work_dir, 0, NULL);
    if (g_cache.dir)
        ccalloc(g_cache.dir, 0, NULL);
    if (g_cache.state_path)
        ccalloc(g_cache.state_path, 0, NULL);
    memset(&g_cache, 0, sizeof(g_cache));
    if (lock)
    {
        cc_unlock(lock);
        (void)cc_destroy_lock(lock);
    }
}

CCBOOL ccmake_cache_available(void)
{
    return g_cache.enabled;
}

CCBOOL ccmake_cache_check(
    const char *path, CCUINT64 mtime_ns, CCUINT64 size,
    CCBOOL *changed
)
{
    if (!changed || !g_cache.enabled)
        return CCFALSE;
    *changed = CCTRUE;
    char *absolute = ccpath_resolve(path, g_cache.work_dir);
    if (!absolute)
        return CCFALSE;
    char *local = cc_utf8_to_local(absolute, CC_LOCAL_SYSTEM);
    CCMd5Digest digest;
    CCBOOL hashed = local ? cache_hash_file(local, &digest) : CCFALSE;
    if (local)
        ccalloc(local, 0, NULL);
    if (!hashed)
    {
        ccalloc(absolute, 0, NULL);
        return CCFALSE;
    }

    CCBOOL ok = CCTRUE;
    cc_lock(g_cache.lock);
    CCMakeCacheEntry *entry = cache_find(
        CCMAKE_CACHE_RECORD_FILE, absolute
    );
    if (!entry)
    {
        if (!cache_upsert_owned(
                CCMAKE_CACHE_RECORD_FILE, absolute,
                mtime_ns, size, &digest, CCFALSE
            ))
        {
            ok = CCFALSE;
        }
        else
        {
            absolute = NULL;
            *changed = CCTRUE;
        }
    }
    else
    {
        if (entry->mtime_ns != mtime_ns || entry->size != size)
            *changed = CCTRUE;
        else
            *changed = memcmp(
                entry->digest.bytes, digest.bytes,
                CC_MD5_DIGEST_SIZE
            ) != 0 ? CCTRUE : CCFALSE;
        entry->mtime_ns = mtime_ns;
        entry->size = size;
        entry->digest = digest;
    }
    cc_unlock(g_cache.lock);
    if (absolute)
        ccalloc(absolute, 0, NULL);
    return ok;
}

CCBOOL ccmake_cache_command_changed(
    const char *key, const char *program,
    const char *const *argv, CCUINT32 argc,
    CCBOOL *changed
)
{
    if (!changed)
        return CCFALSE;
    *changed = CCTRUE;
    if (!g_cache.enabled)
        return CCTRUE;
    CCMd5Digest digest;
    if (!cache_command_digest(
            key, program, argv, argc, &digest
        ))
    {
        return CCFALSE;
    }
    cc_lock(g_cache.lock);
    CCMakeCacheEntry *entry = cache_find(
        CCMAKE_CACHE_RECORD_COMMAND, key
    );
    if (entry)
    {
        *changed = memcmp(
            entry->digest.bytes, digest.bytes,
            CC_MD5_DIGEST_SIZE
        ) != 0 ? CCTRUE : CCFALSE;
    }
    cc_unlock(g_cache.lock);
    return CCTRUE;
}

CCBOOL ccmake_cache_command_save(
    const char *key, const char *program,
    const char *const *argv, CCUINT32 argc
)
{
    if (!g_cache.enabled)
        return CCFALSE;
    CCMd5Digest digest;
    if (!cache_command_digest(
            key, program, argv, argc, &digest
        ))
    {
        return CCFALSE;
    }
    CCUINT64 key_len = (CCUINT64)strlen(key);
    char *owned_key = ccalloc(
        NULL, key_len + 1, CCMAKE_CACHE_COMMENT
    );
    if (!owned_key)
        return CCFALSE;
    memcpy(owned_key, key, (size_t)key_len + 1);

    CCBOOL ok = CCTRUE;
    cc_lock(g_cache.lock);
    CCMakeCacheEntry *existing = cache_find(
        CCMAKE_CACHE_RECORD_COMMAND, key
    );
    if (existing)
    {
        existing->digest = digest;
        existing->persisted = CCTRUE;
        g_cache.explicit_dirty = CCTRUE;
    }
    else if (cache_upsert_owned(
            CCMAKE_CACHE_RECORD_COMMAND, owned_key,
            0, 0, &digest, CCTRUE
        ))
    {
        owned_key = NULL;
        g_cache.explicit_dirty = CCTRUE;
    }
    else
    {
        ok = CCFALSE;
    }
    cc_unlock(g_cache.lock);
    if (owned_key)
        ccalloc(owned_key, 0, NULL);
    return ok;
}

CCBOOL ccmake_cache_file_changed(
    const char *path, CCBOOL *changed
)
{
    if (!changed)
        return CCFALSE;
    *changed = CCTRUE;
    if (!g_cache.enabled)
        return CCTRUE;
    if (!path || path[0] == '\0')
        return CCTRUE;

    char *absolute = ccpath_resolve(path, g_cache.work_dir);
    if (!absolute)
        return CCFALSE;
    cc_lock(g_cache.lock);
    CCMakeCacheEntry *entry = cache_find(
        CCMAKE_CACHE_RECORD_FILE, absolute
    );
    if (!entry)
    {
        cc_unlock(g_cache.lock);
        ccalloc(absolute, 0, NULL);
        return CCTRUE;
    }
    CCUINT64 entry_size = entry->size;
    CCMd5Digest entry_digest = entry->digest;
    cc_unlock(g_cache.lock);

    char *local = cc_utf8_to_local(
        absolute, CC_LOCAL_SYSTEM
    );
    if (!local)
    {
        ccalloc(absolute, 0, NULL);
        return CCFALSE;
    }
    CCHostStat stat;
    if (cchost_stat(local, &stat) != CC_HOST_OK ||
        stat.kind != CC_HOST_FILE)
    {
        ccalloc(local, 0, NULL);
        ccalloc(absolute, 0, NULL);
        return CCTRUE;
    }
    if (entry_size != stat.size)
    {
        ccalloc(local, 0, NULL);
        ccalloc(absolute, 0, NULL);
        return CCTRUE;
    }

    CCMd5Digest digest;
    CCBOOL hashed = cache_hash_file(local, &digest);
    ccalloc(local, 0, NULL);
    ccalloc(absolute, 0, NULL);
    if (!hashed)
        return CCFALSE;
    *changed = memcmp(
        entry_digest.bytes, digest.bytes,
        CC_MD5_DIGEST_SIZE
    ) != 0 ? CCTRUE : CCFALSE;
    return CCTRUE;
}

CCBOOL ccmake_cache_file_save(const char *path)
{
    if (!g_cache.enabled || !path || path[0] == '\0')
        return CCFALSE;
    char *absolute = ccpath_resolve(path, g_cache.work_dir);
    if (!absolute)
        return CCFALSE;
    CCHostStat stat;
    CCMd5Digest digest;
    CCMakeCacheFileState state = cache_file_measure(
        absolute, &stat, &digest
    );
    if (state != CCMAKE_CACHE_FILE_OK)
    {
        ccalloc(absolute, 0, NULL);
        return CCFALSE;
    }
    cc_lock(g_cache.lock);
    CCBOOL ok = cache_upsert_owned(
        CCMAKE_CACHE_RECORD_FILE, absolute,
        stat.mtime_ns, stat.size, &digest, CCTRUE
    );
    if (ok)
    {
        absolute = NULL;
        g_cache.explicit_dirty = CCTRUE;
    }
    cc_unlock(g_cache.lock);
    if (absolute)
        ccalloc(absolute, 0, NULL);
    return ok;
}

static CCBOOL cache_write(CCBOOL explicit_only)
{
    CCMakeCacheBuffer buffer;
    memset(&buffer, 0, sizeof(buffer));
    char *local_dir = NULL;
    char *local_state = NULL;
    char *local_temp_utf8 = NULL;
    char *local_temp = NULL;
    CCFiles *fs = NULL;

    if (!cache_buffer_append(
            &buffer, CCMAKE_CACHE_MAGIC "\n",
            (CCUINT64)strlen(CCMAKE_CACHE_MAGIC) + 1
        ))
    {
        goto FailedtoCommit;
    }

    CCMakeCacheEntry *items =
        (CCMakeCacheEntry *)g_cache.entries.array;
    CCUINT32 count = g_cache.entries.size /
        (CCUINT32)sizeof(CCMakeCacheEntry);
    for (CCUINT32 i = 0; i < count; i++)
    {
        if (explicit_only && !items[i].persisted)
            continue;
        char hex_digest[33];
        cache_digest_hex(&items[i].digest, hex_digest);
        if (items[i].kind == CCMAKE_CACHE_RECORD_FILE)
        {
            if (!cache_buffer_append(&buffer, "F ", 2) ||
                !cache_buffer_hex(
                    &buffer, items[i].key,
                    (CCUINT64)strlen(items[i].key)
                ) ||
                !cache_buffer_append(&buffer, " ", 1) ||
                !cache_buffer_u64(&buffer, items[i].mtime_ns) ||
                !cache_buffer_append(&buffer, " ", 1) ||
                !cache_buffer_u64(&buffer, items[i].size) ||
                !cache_buffer_append(&buffer, " ", 1) ||
                !cache_buffer_append(&buffer, hex_digest, 32) ||
                !cache_buffer_append(&buffer, "\n", 1))
            {
                goto FailedtoCommit;
            }
        }
        else if (
            !cache_buffer_append(&buffer, "C ", 2) ||
            !cache_buffer_hex(
                &buffer, items[i].key,
                (CCUINT64)strlen(items[i].key)
            ) ||
            !cache_buffer_append(&buffer, " ", 1) ||
            !cache_buffer_append(&buffer, hex_digest, 32) ||
            !cache_buffer_append(&buffer, "\n", 1)
        )
        {
            goto FailedtoCommit;
        }
    }

    local_dir = cc_utf8_to_local(
        g_cache.dir, CC_LOCAL_SYSTEM
    );
    if (!local_dir)
        goto FailedtoCommit;
    local_state = cc_utf8_to_local(
        g_cache.state_path, CC_LOCAL_SYSTEM
    );
    if (!local_state)
        goto FailedtoCommit;
    local_temp_utf8 = ccpath_join(
        g_cache.dir, "state.tmp"
    );
    if (!local_temp_utf8)
        goto FailedtoCommit;
    local_temp = cc_utf8_to_local(
        local_temp_utf8, CC_LOCAL_SYSTEM
    );
    if (!local_temp)
        goto FailedtoCommit;

    fs = ccfiles_create();
    if (!fs ||
        ccfiles_mount(
            fs, "/cache", local_dir, CC_FS_MOUNT_DIR
        ) != CC_FS_OK)
    {
        goto FailedtoCommit;
    }
    (void)ccfiles_remove(fs, "/cache/state.tmp");
    if (ccfiles_create_file(fs, "/cache/state.tmp") != CC_FS_OK ||
        (buffer.size > 0 &&
         ccfiles_write(
             fs, buffer.data, 0, buffer.size
         ) != (CCINT64)buffer.size))
    {
        goto FailedtoCommit;
    }
    (void)ccfiles_flush(fs);
    ccfiles_destroy(fs);
    fs = NULL;
    if (cchost_move(local_temp, local_state) != CC_HOST_OK)
        goto FailedtoCommit;

    ccalloc(local_temp, 0, NULL);
    ccalloc(local_temp_utf8, 0, NULL);
    ccalloc(local_state, 0, NULL);
    ccalloc(local_dir, 0, NULL);
    ccalloc(buffer.data, 0, NULL);
    return CCTRUE;

FailedtoCommit:
    if (fs)
        ccfiles_destroy(fs);
    if (local_temp)
        ccalloc(local_temp, 0, NULL);
    if (local_temp_utf8)
        ccalloc(local_temp_utf8, 0, NULL);
    if (local_state)
        ccalloc(local_state, 0, NULL);
    if (local_dir)
        ccalloc(local_dir, 0, NULL);
    if (buffer.data)
        ccalloc(buffer.data, 0, NULL);
    return CCFALSE;
}

CCBOOL ccmake_cache_commit(void)
{
    if (!g_cache.enabled)
        return CCFALSE;
    cc_lock(g_cache.lock);
    if (!cache_write(CCFALSE))
    {
        cc_unlock(g_cache.lock);
        return CCFALSE;
    }
    CCMakeCacheEntry *items =
        (CCMakeCacheEntry *)g_cache.entries.array;
    CCUINT32 count = g_cache.entries.size /
        (CCUINT32)sizeof(CCMakeCacheEntry);
    for (CCUINT32 i = 0; i < count; i++)
        items[i].persisted = CCTRUE;
    g_cache.explicit_dirty = CCFALSE;
    cc_unlock(g_cache.lock);
    return CCTRUE;
}

CCBOOL ccmake_cache_commit_explicit(void)
{
    if (!g_cache.enabled)
        return CCFALSE;
    cc_lock(g_cache.lock);
    if (!g_cache.explicit_dirty)
    {
        cc_unlock(g_cache.lock);
        return CCTRUE;
    }
    if (!cache_write(CCTRUE))
    {
        cc_unlock(g_cache.lock);
        return CCFALSE;
    }
    g_cache.explicit_dirty = CCFALSE;
    cc_unlock(g_cache.lock);
    return CCTRUE;
}
