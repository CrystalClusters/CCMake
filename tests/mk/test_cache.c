/*
 * @Description: 构建缓存、显式提交与 .d 依赖解析测试。
 * Copyright (c) 2026 by lizaterop@gmail.com, All Rights Reserved.
 */

#include "test_cache_util.h"
#include "test_harness.h"

#include "build.h"
#include "ccmake_cache.h"
#include "ccmake_header.h"
#include "ccvar.h"
#include "mk/mk_depfile.h"

#include <cc_encoding.h>
#include <ccalloc.h>
#include <cchost.h>
#include <ccpath.h>

#include <stdio.h>
#include <string.h>

#define CACHE_TEST_COMMENT CC_DBG_REL_TAG("缓存测试", NULL)

static char *cache_test_hex(const char *text)
{
    static const char digits[] = "0123456789abcdef";
    CCUINT64 len = (CCUINT64)strlen(text);
    char *out = ccalloc(
        NULL, len * 2 + 1, CACHE_TEST_COMMENT
    );
    if (!out)
        return NULL;
    for (CCUINT64 i = 0; i < len; i++)
    {
        CCUINT8 byte = (CCUINT8)text[i];
        out[i * 2] = digits[byte >> 4];
        out[i * 2 + 1] = digits[byte & 0x0f];
    }
    out[len * 2] = '\0';
    return out;
}

static CCBOOL cache_test_stat_file(
    const char *path, CCHostStat *stat
)
{
    char *absolute = cache_test_absolute(path);
    if (!absolute)
        return CCFALSE;
    char *local = cc_utf8_to_local(
        absolute, CC_LOCAL_SYSTEM
    );
    ccalloc(absolute, 0, NULL);
    if (!local)
        return CCFALSE;
    CCINT32 result = cchost_stat(local, stat);
    ccalloc(local, 0, NULL);
    return result == CC_HOST_OK &&
        stat->kind == CC_HOST_FILE ? CCTRUE : CCFALSE;
}

static CCBOOL cache_test_header_is(
    const char *work_dir, const char *header
)
{
    char *state_path = cache_test_join(
        work_dir, ".ccmake_cache/state"
    );
    if (!state_path)
        return CCFALSE;
    void *data = NULL;
    CCUINT64 size = 0;
    CCBOOL ok = CCTRUE;
    if (!cache_test_read_file(state_path, &data, &size))
        ok = CCFALSE;
    else
    {
        CCUINT64 header_len = (CCUINT64)strlen(header);
        if (size < header_len ||
            memcmp(data, header, header_len) != 0)
        {
            ok = CCFALSE;
        }
    }
    if (data)
        ccalloc(data, 0, NULL);
    ccalloc(state_path, 0, NULL);
    return ok;
}

static CCBOOL cache_test_older_pair(
    const char *work_dir, const char *target_name,
    const char *dep_name, const char *target_text
)
{
    char *target = cache_test_join(work_dir, target_name);
    char *dep = cache_test_join(work_dir, dep_name);
    if (!target || !dep)
    {
        if (target)
            ccalloc(target, 0, NULL);
        if (dep)
            ccalloc(dep, 0, NULL);
        return CCFALSE;
    }
    CCBOOL ok = cache_test_write_text(dep, "old dependency");
    cache_test_sleep_ms(30);
    if (ok)
        ok = cache_test_write_text(target, target_text);
    ccalloc(dep, 0, NULL);
    ccalloc(target, 0, NULL);
    return ok;
}

static void test_cache_format_legacy(void)
{
    const char *work_dir = "out/cache_format_legacy";
    CC_CASE("CACHE-FORMAT-001", "非法缓存头忽略");
    cache_test_reset_path(work_dir);

    char *file = cache_test_join(work_dir, "legacy.h");
    CC_CHECK(
        file && cache_test_write_text(file, "abc"),
        "写入缓存对应文件"
    );
    char *absolute = cache_test_absolute(file);
    char *hex_path = absolute ? cache_test_hex(absolute) : NULL;
    CCHostStat stat;
    CC_CHECK(
        hex_path && cache_test_stat_file(file, &stat),
        "读取文件状态"
    );
    if (hex_path)
    {
        CCUINT64 capacity = (CCUINT64)strlen(hex_path) + 128;
        char *state = ccalloc(
            NULL, capacity, CACHE_TEST_COMMENT
        );
        CC_CHECK(state != NULL, "分配无效状态内容");
        if (state)
        {
            int written = snprintf(
                state, (size_t)capacity,
                "OLD0\n%s %llu %llu "
                "900150983cd24fb0d6963f7d28e17f72\n",
                hex_path,
                (unsigned long long)stat.mtime_ns,
                (unsigned long long)stat.size
            );
            CC_CHECK(
                written > 0 &&
                (CCUINT64)written < capacity,
                "生成无效头内容"
            );
            char *state_path = cache_test_join(
                work_dir, ".ccmake_cache/state"
            );
            CC_CHECK(
                state_path &&
                cache_test_write_text(state_path, state),
                "写入无效头状态文件"
            );
            if (state_path)
                ccalloc(state_path, 0, NULL);
            ccalloc(state, 0, NULL);
        }
    }

    CC_CHECK(ccmake_cache_init(work_dir), "初始化缓存");
    CCBOOL changed = CCFALSE;
    CC_CHECK(
        ccmake_cache_file_changed("legacy.h", &changed),
        "查询未命中缓存文件"
    );
    CC_CHECK_EQ_I64("无效头视为变更", CCTRUE, changed);
    ccmake_cache_shutdown();

    if (hex_path)
        ccalloc(hex_path, 0, NULL);
    if (absolute)
        ccalloc(absolute, 0, NULL);
    if (file)
        ccalloc(file, 0, NULL);
    CC_CASE_END();
}

static void test_cache_command_first(void)
{
    const char *work_dir = "out/cache_command_first";
    const char *args[] = {"-c", "a.c"};
    CC_CASE("CACHE-CMD-001", "命令记录首次查询");
    cache_test_reset_path(work_dir);
    CC_CHECK(ccmake_cache_init(work_dir), "初始化缓存");

    CCBOOL changed = CCFALSE;
    CC_CHECK(
        ccmake_cache_command_changed(
            "a.o", "cc", args, 2, &changed
        ),
        "首次查询"
    );
    CC_CHECK_EQ_I64("首次查询判定变更", CCTRUE, changed);
    CC_CHECK(
        ccmake_cache_command_save(
            "a.o", "cc", args, 2
        ),
        "保存命令"
    );
    CC_CHECK(
        ccmake_cache_command_changed(
            "a.o", "cc", args, 2, &changed
        ),
        "保存后查询"
    );
    CC_CHECK_EQ_I64("保存后判定一致", CCFALSE, changed);
    ccmake_cache_shutdown();
    CC_CASE_END();
}

static void test_cache_command_same(void)
{
    const char *work_dir = "out/cache_command_same";
    const char *args[] = {"-O2", "a.c"};
    CC_CASE("CACHE-CMD-002", "命令参数保持相同");
    cache_test_reset_path(work_dir);
    CC_CHECK(ccmake_cache_init(work_dir), "初始化缓存");
    CC_CHECK(
        ccmake_cache_command_save(
            "same.o", "cc", args, 2
        ),
        "保存命令"
    );
    CCBOOL changed = CCTRUE;
    CC_CHECK(
        ccmake_cache_command_changed(
            "same.o", "cc", args, 2, &changed
        ),
        "再次查询"
    );
    CC_CHECK_EQ_I64("相同参数判定一致", CCFALSE, changed);
    ccmake_cache_shutdown();
    CC_CASE_END();
}

static void test_cache_command_changed_args(void)
{
    const char *work_dir = "out/cache_command_changed";
    const char *saved[] = {"-O1", "a.c"};
    const char *changed_args[] = {"-O2", "a.c"};
    CC_CASE("CACHE-CMD-003", "命令参数发生变化");
    cache_test_reset_path(work_dir);
    CC_CHECK(ccmake_cache_init(work_dir), "初始化缓存");
    CC_CHECK(
        ccmake_cache_command_save(
            "changed.o", "cc", saved, 2
        ),
        "保存命令"
    );
    CCBOOL changed = CCFALSE;
    CC_CHECK(
        ccmake_cache_command_changed(
            "changed.o", "cc", changed_args, 2, &changed
        ),
        "参数变化查询"
    );
    CC_CHECK_EQ_I64("参数变化判定变更", CCTRUE, changed);
    ccmake_cache_shutdown();
    CC_CASE_END();
}

static void test_cache_command_collision(void)
{
    const char *work_dir = "out/cache_command_collision";
    const char *left[] = {"a b", "c"};
    const char *right[] = {"a", "b c"};
    CC_CASE("CACHE-CMD-004", "长度前缀阻止参数碰撞");
    cache_test_reset_path(work_dir);
    CC_CHECK(ccmake_cache_init(work_dir), "初始化缓存");
    CC_CHECK(
        ccmake_cache_command_save(
            "collision.o", "cc", left, 2
        ),
        "保存第一组参数"
    );
    CCBOOL changed = CCFALSE;
    CC_CHECK(
        ccmake_cache_command_changed(
            "collision.o", "cc", right, 2, &changed
        ),
        "查询边界重排参数"
    );
    CC_CHECK_EQ_I64("边界重排判定变更", CCTRUE, changed);
    ccmake_cache_shutdown();
    CC_CASE_END();
}

static void test_cache_command_persist(void)
{
    const char *work_dir = "out/cache_command_persist";
    const char *args[] = {"--release"};
    CC_CASE("CACHE-CMD-005", "重新初始化后命令记录持久化");
    cache_test_reset_path(work_dir);
    CC_CHECK(ccmake_cache_init(work_dir), "初始化缓存");
    CC_CHECK(
        ccmake_cache_command_save(
            "persist.o", "cc", args, 1
        ),
        "保存命令"
    );
    CC_CHECK(ccmake_cache_commit(), "提交通常缓存");
    CC_CHECK(
        cache_test_header_is(work_dir, "CCMC1\n"),
        "状态头为 CCMC1"
    );
    ccmake_cache_shutdown();

    CC_CHECK(ccmake_cache_init(work_dir), "重新初始化缓存");
    CCBOOL changed = CCTRUE;
    CC_CHECK(
        ccmake_cache_command_changed(
            "persist.o", "cc", args, 1, &changed
        ),
        "重启后查询"
    );
    CC_CHECK_EQ_I64("重启后记录一致", CCFALSE, changed);
    ccmake_cache_shutdown();
    CC_CASE_END();
}

static void test_cache_file_readonly(void)
{
    const char *work_dir = "out/cache_file_readonly";
    CC_CASE("CACHE-FILE-001", "文件首次查询保持只读");
    cache_test_reset_path(work_dir);
    char *file = cache_test_join(work_dir, "input.c");
    char *state = cache_test_join(
        work_dir, ".ccmake_cache/state"
    );
    CC_CHECK(
        file && cache_test_write_text(file, "source"),
        "写入源文件"
    );
    CC_CHECK(ccmake_cache_init(work_dir), "初始化缓存");
    CCBOOL changed = CCFALSE;
    CC_CHECK(
        ccmake_cache_file_changed("input.c", &changed),
        "首次查询"
    );
    CC_CHECK_EQ_I64("首次查询判定变更", CCTRUE, changed);
    CC_CHECK(
        state && !cache_test_exists(state),
        "查询不写出状态文件"
    );
    ccmake_cache_shutdown();
    if (state)
        ccalloc(state, 0, NULL);
    if (file)
        ccalloc(file, 0, NULL);
    CC_CASE_END();
}

static void test_cache_file_same(void)
{
    const char *work_dir = "out/cache_file_same";
    CC_CASE("CACHE-FILE-002", "文件保存后内容一致");
    cache_test_reset_path(work_dir);
    char *file = cache_test_join(work_dir, "same.c");
    CC_CHECK(
        file && cache_test_write_text(file, "same"),
        "写入源文件"
    );
    CC_CHECK(ccmake_cache_init(work_dir), "初始化缓存");
    CC_CHECK(
        ccmake_cache_file_save("same.c"), "保存文件记录"
    );
    CCBOOL changed = CCTRUE;
    CC_CHECK(
        ccmake_cache_file_changed("same.c", &changed),
        "内容一致查询"
    );
    CC_CHECK_EQ_I64("内容一致判定不变", CCFALSE, changed);
    ccmake_cache_shutdown();
    if (file)
        ccalloc(file, 0, NULL);
    CC_CASE_END();
}

static void test_cache_file_same_size(void)
{
    const char *work_dir = "out/cache_file_same_size";
    CC_CASE("CACHE-FILE-003", "等长文件内容变化触发变更");
    cache_test_reset_path(work_dir);
    char *file = cache_test_join(work_dir, "equal.c");
    CC_CHECK(
        file && cache_test_write_text(file, "abc"),
        "写入初始内容"
    );
    CC_CHECK(ccmake_cache_init(work_dir), "初始化缓存");
    CC_CHECK(
        ccmake_cache_file_save("equal.c"), "保存文件记录"
    );
    CC_CHECK(
        cache_test_write_text(file, "xyz"),
        "写入等长新内容"
    );
    CCBOOL changed = CCFALSE;
    CC_CHECK(
        ccmake_cache_file_changed("equal.c", &changed),
        "等长改写查询"
    );
    CC_CHECK_EQ_I64("等长改写判定变更", CCTRUE, changed);
    ccmake_cache_shutdown();
    if (file)
        ccalloc(file, 0, NULL);
    CC_CASE_END();
}

static void test_cache_file_size_change(void)
{
    const char *work_dir = "out/cache_file_size_change";
    CC_CASE("CACHE-FILE-004", "不同文件尺寸触发变更");
    cache_test_reset_path(work_dir);
    char *file = cache_test_join(work_dir, "size.c");
    CC_CHECK(
        file && cache_test_write_text(file, "abc"),
        "写入初始内容"
    );
    CC_CHECK(ccmake_cache_init(work_dir), "初始化缓存");
    CC_CHECK(
        ccmake_cache_file_save("size.c"), "保存文件记录"
    );
    CC_CHECK(
        cache_test_write_text(file, "abcdef"),
        "写入更长内容"
    );
    CCBOOL changed = CCFALSE;
    CC_CHECK(
        ccmake_cache_file_changed("size.c", &changed),
        "尺寸变化查询"
    );
    CC_CHECK_EQ_I64("尺寸变化判定变更", CCTRUE, changed);
    ccmake_cache_shutdown();
    if (file)
        ccalloc(file, 0, NULL);
    CC_CASE_END();
}

static void test_cache_file_missing(void)
{
    const char *work_dir = "out/cache_file_missing";
    CC_CASE("CACHE-FILE-005", "缺失文件保存失败");
    cache_test_reset_path(work_dir);
    CC_CHECK(ccmake_cache_init(work_dir), "初始化缓存");
    CCBOOL changed = CCFALSE;
    CC_CHECK(
        ccmake_cache_file_changed("missing.c", &changed),
        "缺失文件查询"
    );
    CC_CHECK_EQ_I64("缺失文件判定变更", CCTRUE, changed);
    CC_CHECK(
        !ccmake_cache_file_save("missing.c"),
        "缺失文件保存失败"
    );
    ccmake_cache_shutdown();
    CC_CASE_END();
}

static void test_cache_commit_explicit(void)
{
    const char *work_dir = "out/cache_commit_explicit";
    const char *disk_args[] = {"disk.o"};
    const char *new_args[] = {"new.o"};
    CC_CASE("CACHE-COMMIT-001", "显式提交保留原有记录");
    cache_test_reset_path(work_dir);
    CC_CHECK(ccmake_cache_init(work_dir), "首次初始化缓存");
    CC_CHECK(
        ccmake_cache_command_save(
            "disk.o", "cc", disk_args, 1
        ),
        "保存磁盘既有命令"
    );
    CC_CHECK(ccmake_cache_commit(), "写出磁盘既有状态");
    ccmake_cache_shutdown();

    char *explicit_file = cache_test_join(
        work_dir, "explicit.bin"
    );
    char *implicit_file = cache_test_join(
        work_dir, "implicit.bin"
    );
    CC_CHECK(
        explicit_file &&
        cache_test_write_text(explicit_file, "explicit"),
        "写入显式保存文件"
    );
    CC_CHECK(
        implicit_file &&
        cache_test_write_text(implicit_file, "implicit"),
        "写入隐式检查文件"
    );
    CC_CHECK(ccmake_cache_init(work_dir), "二次初始化缓存");
    CC_CHECK(
        ccmake_cache_command_save(
            "new.o", "cc", new_args, 1
        ),
        "保存本轮命令"
    );
    CC_CHECK(
        ccmake_cache_file_save("explicit.bin"),
        "显式保存文件"
    );
    CCHostStat implicit_stat;
    CC_CHECK(
        cache_test_stat_file(implicit_file, &implicit_stat),
        "读取隐式文件状态"
    );
    CCBOOL implicit_changed = CCFALSE;
    CC_CHECK(
        ccmake_cache_check(
            "implicit.bin", implicit_stat.mtime_ns,
            implicit_stat.size, &implicit_changed
        ),
        "隐式检查文件"
    );
    CC_CHECK_EQ_I64(
        "隐式检查首次变更", CCTRUE, implicit_changed
    );
    CC_CHECK(
        ccmake_cache_commit_explicit(), "显式提交"
    );
    CC_CHECK(
        cache_test_header_is(work_dir, "CCMC1\n"),
        "显式提交写出 CCMC1"
    );
    ccmake_cache_shutdown();

    CC_CHECK(ccmake_cache_init(work_dir), "三次初始化缓存");
    CCBOOL changed = CCTRUE;
    CC_CHECK(
        ccmake_cache_command_changed(
            "disk.o", "cc", disk_args, 1, &changed
        ),
        "查询磁盘既有命令"
    );
    CC_CHECK_EQ_I64("磁盘既有记录保持", CCFALSE, changed);
    CC_CHECK(
        ccmake_cache_command_changed(
            "new.o", "cc", new_args, 1, &changed
        ),
        "查询本轮命令"
    );
    CC_CHECK_EQ_I64("本轮显式命令保持", CCFALSE, changed);
    CC_CHECK(
        ccmake_cache_file_changed("explicit.bin", &changed),
        "查询显式文件"
    );
    CC_CHECK_EQ_I64("显式文件保持", CCFALSE, changed);
    CC_CHECK(
        ccmake_cache_file_changed("implicit.bin", &changed),
        "查询隐式文件"
    );
    CC_CHECK_EQ_I64("隐式文件未持久化", CCTRUE, changed);
    ccmake_cache_shutdown();

    if (implicit_file)
        ccalloc(implicit_file, 0, NULL);
    if (explicit_file)
        ccalloc(explicit_file, 0, NULL);
    CC_CASE_END();
}

static void test_cache_build_failure_commit(void)
{
    const char *work_dir = "out/cache_program_failure";
    CC_CASE("CACHE-COMMIT-002", "失败脚本保留显式保存记录");
    cache_test_reset_path(work_dir);
    char *script = cache_test_join(work_dir, "failure.mk");
    const char *source =
        "func main() -> void {\n"
        "    cache_command_save(\"a.o\", \"cc\", {\"-c\", \"a.c\"});\n"
        "    copy(\"missing.src\", \"dest.bin\");\n"
        "}\n";
    CC_CHECK(
        script && cache_test_write_text(script, source),
        "写入失败脚本"
    );

    char *argv[] = {
        "ccmake", "-f", "failure.mk", "-C", (char *)work_dir
    };
    init_global_var();
    CC_CHECK(parse_cmd(5, argv), "解析无配置构建参数");
    CC_CHECK(ccvar_global_init(), "初始化全局变量树");
    CC_CHECK(!build_project(), "脚本在保存后失败");
    ccvar_global_deinit();
    clear_global_var();

    CC_CHECK(ccmake_cache_init(work_dir), "重新初始化缓存");
    const char *args[] = {"-c", "a.c"};
    CCBOOL changed = CCTRUE;
    CC_CHECK(
        ccmake_cache_command_changed(
            "a.o", "cc", args, 2, &changed
        ),
        "查询失败前保存的命令"
    );
    CC_CHECK_EQ_I64("显式保存记录保留", CCFALSE, changed);
    ccmake_cache_shutdown();
    if (script)
        ccalloc(script, 0, NULL);
    CC_CASE_END();
}

static void test_cache_dep_single(void)
{
    const char *work_dir = "out/cache_dep_single";
    CC_CASE("CACHE-DEP-001", "单目标依赖未更新");
    cache_test_reset_path(work_dir);
    CC_CHECK(
        cache_test_older_pair(
            work_dir, "target.o", "source.h", "object"
        ),
        "写入较新目标"
    );
    char *depfile = cache_test_join(work_dir, "target.d");
    CC_CHECK(
        depfile &&
        cache_test_write_text(
            depfile, "target.o: source.h\n"
        ),
        "写入单目标依赖"
    );
    CCBOOL newer = CCTRUE;
    CC_CHECK(
        mk_depfile_newer(
            "target.o", "target.d", work_dir, &newer
        ),
        "解析单目标依赖"
    );
    CC_CHECK_EQ_I64("依赖未更新", CCFALSE, newer);
    if (depfile)
        ccalloc(depfile, 0, NULL);
    CC_CASE_END();
}

static void test_cache_dep_lf(void)
{
    const char *work_dir = "out/cache_dep_lf";
    CC_CASE("CACHE-DEP-002", "LF 续行折叠");
    cache_test_reset_path(work_dir);
    char *old_dep = cache_test_join(work_dir, "old.h");
    char *target = cache_test_join(work_dir, "target.o");
    char *new_dep = cache_test_join(work_dir, "new.h");
    char *depfile = cache_test_join(work_dir, "target.d");
    CC_CHECK(
        old_dep && target &&
        cache_test_write_text(old_dep, "old") &&
        cache_test_write_text(target, "object"),
        "写入目标与旧依赖"
    );
    cache_test_sleep_ms(30);
    CC_CHECK(
        new_dep && cache_test_write_text(new_dep, "new"),
        "写入新依赖"
    );
    CC_CHECK(
        depfile &&
        cache_test_write_text(
            depfile,
            "target.o: old.h \\\n    new.h\n"
        ),
        "写入 LF 续行依赖"
    );
    CCBOOL newer = CCFALSE;
    CC_CHECK(
        mk_depfile_newer(
            "target.o", "target.d", work_dir, &newer
        ),
        "解析 LF 续行"
    );
    CC_CHECK_EQ_I64("LF 续行依赖更新", CCTRUE, newer);
    if (depfile)
        ccalloc(depfile, 0, NULL);
    if (new_dep)
        ccalloc(new_dep, 0, NULL);
    if (target)
        ccalloc(target, 0, NULL);
    if (old_dep)
        ccalloc(old_dep, 0, NULL);
    CC_CASE_END();
}

static void test_cache_dep_crlf(void)
{
    const char *work_dir = "out/cache_dep_crlf";
    CC_CASE("CACHE-DEP-003", "CRLF 续行折叠");
    cache_test_reset_path(work_dir);
    char *old_dep = cache_test_join(work_dir, "old.h");
    char *target = cache_test_join(work_dir, "target.o");
    char *new_dep = cache_test_join(work_dir, "new.h");
    char *depfile = cache_test_join(work_dir, "target.d");
    CC_CHECK(
        old_dep && target &&
        cache_test_write_text(old_dep, "old") &&
        cache_test_write_text(target, "object"),
        "写入目标与旧依赖"
    );
    cache_test_sleep_ms(30);
    CC_CHECK(
        new_dep && cache_test_write_text(new_dep, "new"),
        "写入新依赖"
    );
    CC_CHECK(
        depfile &&
        cache_test_write_text(
            depfile,
            "target.o: old.h \\\r\n    new.h\n"
        ),
        "写入 CRLF 续行依赖"
    );
    CCBOOL newer = CCFALSE;
    CC_CHECK(
        mk_depfile_newer(
            "target.o", "target.d", work_dir, &newer
        ),
        "解析 CRLF 续行"
    );
    CC_CHECK_EQ_I64("CRLF 续行依赖更新", CCTRUE, newer);
    if (depfile)
        ccalloc(depfile, 0, NULL);
    if (new_dep)
        ccalloc(new_dep, 0, NULL);
    if (target)
        ccalloc(target, 0, NULL);
    if (old_dep)
        ccalloc(old_dep, 0, NULL);
    CC_CASE_END();
}

static void test_cache_dep_escaped_space(void)
{
    const char *work_dir = "out/cache_dep_space";
    CC_CASE("CACHE-DEP-004", "转义空格路径解析");
    cache_test_reset_path(work_dir);
    CC_CHECK(
        cache_test_older_pair(
            work_dir, "target.o", "dep with space.h", "object"
        ),
        "写入带空格依赖"
    );
    char *depfile = cache_test_join(work_dir, "target.d");
    CC_CHECK(
        depfile &&
        cache_test_write_text(
            depfile,
            "target.o: dep\\ with\\ space.h\n"
        ),
        "写入转义空格依赖"
    );
    CCBOOL newer = CCTRUE;
    CC_CHECK(
        mk_depfile_newer(
            "target.o", "target.d", work_dir, &newer
        ),
        "解析转义空格"
    );
    CC_CHECK_EQ_I64("带空格依赖未更新", CCFALSE, newer);
    if (depfile)
        ccalloc(depfile, 0, NULL);
    CC_CASE_END();
}

static void test_cache_dep_empty_rule(void)
{
    const char *work_dir = "out/cache_dep_empty_rule";
    CC_CASE("CACHE-DEP-005", "-MP 空依赖规则解析");
    cache_test_reset_path(work_dir);
    char *target = cache_test_join(work_dir, "target.o");
    char *depfile = cache_test_join(work_dir, "target.d");
    CC_CHECK(
        target && cache_test_write_text(target, "object"),
        "写入目标"
    );
    CC_CHECK(
        depfile &&
        cache_test_write_text(depfile, "foo.h:\n"),
        "写入空依赖规则"
    );
    CCBOOL newer = CCTRUE;
    CC_CHECK(
        mk_depfile_newer(
            "target.o", "target.d", work_dir, &newer
        ),
        "解析空依赖规则"
    );
    CC_CHECK_EQ_I64("空依赖规则有效", CCFALSE, newer);
    if (depfile)
        ccalloc(depfile, 0, NULL);
    if (target)
        ccalloc(target, 0, NULL);
    CC_CASE_END();
}

static void test_cache_dep_drive(void)
{
    const char *work_dir = "out/cache_dep_drive";
    CC_CASE("CACHE-DEP-006", "盘符冒号跳过");
    cache_test_reset_path(work_dir);
    char *target = cache_test_join(work_dir, "target.o");
    char *depfile = cache_test_join(work_dir, "target.d");
#ifdef CC_WINDOWS
    char *dep_full = cache_test_join(work_dir, "dep.h");
    char *dep_absolute = dep_full
        ? cache_test_absolute(dep_full) : NULL;
    CC_CHECK(
        dep_full && dep_absolute &&
        cache_test_write_text(dep_full, "old") &&
        cache_test_write_text(target, "object"),
        "写入盘符依赖"
    );
    cache_test_sleep_ms(30);
    CC_CHECK(
        cache_test_write_text(target, "new object"),
        "刷新目标时间"
    );
    if (dep_absolute)
    {
        CCUINT64 capacity = (CCUINT64)strlen(dep_absolute) + 32;
        char *line = ccalloc(
            NULL, capacity, CACHE_TEST_COMMENT
        );
        if (line)
        {
            (void)snprintf(
                line, (size_t)capacity,
                "target.o: %s\n", dep_absolute
            );
            CC_CHECK(
                depfile && cache_test_write_text(depfile, line),
                "写入盘符依赖文件"
            );
            ccalloc(line, 0, NULL);
        }
    }
    if (dep_absolute)
        ccalloc(dep_absolute, 0, NULL);
    if (dep_full)
        ccalloc(dep_full, 0, NULL);
#else
    CC_CHECK(
        cache_test_older_pair(
            work_dir, "target.o", "C:/dep.h", "object"
        ),
        "写入 POSIX 盘符文本依赖"
    );
    CC_CHECK(
        depfile &&
        cache_test_write_text(
            depfile, "target.o: C:/dep.h\n"
        ),
        "写入盘符依赖文件"
    );
#endif
    CCBOOL newer = CCTRUE;
    CC_CHECK(
        mk_depfile_newer(
            "target.o", "target.d", work_dir, &newer
        ),
        "解析盘符路径"
    );
    CC_CHECK_EQ_I64("盘符依赖未更新", CCFALSE, newer);
    if (depfile)
        ccalloc(depfile, 0, NULL);
    if (target)
        ccalloc(target, 0, NULL);
    CC_CASE_END();
}

static void test_cache_dep_updated(void)
{
    const char *work_dir = "out/cache_dep_updated";
    CC_CASE("CACHE-DEP-007", "依赖时间更新触发变更");
    cache_test_reset_path(work_dir);
    char *target = cache_test_join(work_dir, "target.o");
    char *dep = cache_test_join(work_dir, "source.h");
    char *depfile = cache_test_join(work_dir, "target.d");
    CC_CHECK(
        target && dep &&
        cache_test_write_text(dep, "old"),
        "写入初始目标与依赖"
    );
    cache_test_sleep_ms(30);
    CC_CHECK(
        target && cache_test_write_text(target, "object"),
        "刷新目标时间"
    );
    CC_CHECK(
        depfile &&
        cache_test_write_text(depfile, "target.o: source.h\n"),
        "写入依赖文件"
    );
    CCBOOL newer = CCTRUE;
    CC_CHECK(
        mk_depfile_newer(
            "target.o", "target.d", work_dir, &newer
        ),
        "初始依赖查询"
    );
    CC_CHECK_EQ_I64("初始依赖未更新", CCFALSE, newer);
    cache_test_sleep_ms(30);
    CC_CHECK(
        cache_test_write_text(dep, "new"),
        "改写依赖"
    );
    CC_CHECK(
        mk_depfile_newer(
            "target.o", "target.d", work_dir, &newer
        ),
        "更新后依赖查询"
    );
    CC_CHECK_EQ_I64("依赖更新触发", CCTRUE, newer);
    if (depfile)
        ccalloc(depfile, 0, NULL);
    if (dep)
        ccalloc(dep, 0, NULL);
    if (target)
        ccalloc(target, 0, NULL);
    CC_CASE_END();
}

static void test_cache_dep_missing(void)
{
    const char *work_dir = "out/cache_dep_missing";
    CC_CASE("CACHE-DEP-008", "缺失依赖触发变更");
    cache_test_reset_path(work_dir);
    char *target = cache_test_join(work_dir, "target.o");
    char *depfile = cache_test_join(work_dir, "target.d");
    CC_CHECK(
        target && cache_test_write_text(target, "object"),
        "写入目标"
    );
    CC_CHECK(
        depfile &&
        cache_test_write_text(
            depfile, "target.o: absent.h\n"
        ),
        "写入缺失依赖规则"
    );
    CCBOOL newer = CCFALSE;
    CC_CHECK(
        mk_depfile_newer(
            "target.o", "target.d", work_dir, &newer
        ),
        "解析缺失依赖"
    );
    CC_CHECK_EQ_I64("缺失依赖触发", CCTRUE, newer);
    if (depfile)
        ccalloc(depfile, 0, NULL);
    if (target)
        ccalloc(target, 0, NULL);
    CC_CASE_END();
}

static void test_cache_dep_missing_target(void)
{
    const char *work_dir = "out/cache_dep_missing_target";
    CC_CASE("CACHE-DEP-009", "缺失目标触发变更");
    cache_test_reset_path(work_dir);
    char *dep = cache_test_join(work_dir, "source.h");
    char *depfile = cache_test_join(work_dir, "target.d");
    CC_CHECK(
        dep && cache_test_write_text(dep, "source"),
        "写入依赖"
    );
    CC_CHECK(
        depfile &&
        cache_test_write_text(depfile, "target.o: source.h\n"),
        "写入依赖文件"
    );
    CCBOOL newer = CCFALSE;
    CC_CHECK(
        mk_depfile_newer(
            "target.o", "target.d", work_dir, &newer
        ),
        "缺失目标查询"
    );
    CC_CHECK_EQ_I64("缺失目标触发", CCTRUE, newer);
    if (depfile)
        ccalloc(depfile, 0, NULL);
    if (dep)
        ccalloc(dep, 0, NULL);
    CC_CASE_END();
}

static void test_cache_dep_missing_depfile(void)
{
    const char *work_dir = "out/cache_dep_missing_file";
    CC_CASE("CACHE-DEP-010", "缺失依赖文件触发变更");
    cache_test_reset_path(work_dir);
    char *target = cache_test_join(work_dir, "target.o");
    CC_CHECK(
        target && cache_test_write_text(target, "object"),
        "写入目标"
    );
    CCBOOL newer = CCFALSE;
    CC_CHECK(
        mk_depfile_newer(
            "target.o", "target.d", work_dir, &newer
        ),
        "缺失依赖文件查询"
    );
    CC_CHECK_EQ_I64("缺失依赖文件触发", CCTRUE, newer);
    if (target)
        ccalloc(target, 0, NULL);
    CC_CASE_END();
}

static void test_cache_dep_comment(void)
{
    const char *work_dir = "out/cache_dep_comment";
    CC_CASE("CACHE-DEP-011", "注释行忽略");
    cache_test_reset_path(work_dir);
    CC_CHECK(
        cache_test_older_pair(
            work_dir, "target.o", "real.h", "object"
        ),
        "写入较新目标"
    );
    char *depfile = cache_test_join(work_dir, "target.d");
    CC_CHECK(
        depfile &&
        cache_test_write_text(
            depfile,
            "# target.o: missing.h\n"
            "target.o: real.h\n"
        ),
        "写入注释依赖文件"
    );
    CCBOOL newer = CCTRUE;
    CC_CHECK(
        mk_depfile_newer(
            "target.o", "target.d", work_dir, &newer
        ),
        "解析注释"
    );
    CC_CHECK_EQ_I64("注释依赖被忽略", CCFALSE, newer);
    if (depfile)
        ccalloc(depfile, 0, NULL);
    CC_CASE_END();
}

static void test_cache_dep_hash(void)
{
    const char *work_dir = "out/cache_dep_hash";
    CC_CASE("CACHE-DEP-012", "转义井号路径解析");
    cache_test_reset_path(work_dir);
    CC_CHECK(
        cache_test_older_pair(
            work_dir, "target.o", "dep#hash.h", "object"
        ),
        "写入井号依赖"
    );
    char *depfile = cache_test_join(work_dir, "target.d");
    CC_CHECK(
        depfile &&
        cache_test_write_text(
            depfile, "target.o: dep\\#hash.h\n"
        ),
        "写入转义井号依赖"
    );
    CCBOOL newer = CCTRUE;
    CC_CHECK(
        mk_depfile_newer(
            "target.o", "target.d", work_dir, &newer
        ),
        "解析转义井号"
    );
    CC_CHECK_EQ_I64("井号依赖未更新", CCFALSE, newer);
    if (depfile)
        ccalloc(depfile, 0, NULL);
    CC_CASE_END();
}

static void test_cache_dep_dollar(void)
{
    const char *work_dir = "out/cache_dep_dollar";
    CC_CASE("CACHE-DEP-013", "美元符路径解析");
    cache_test_reset_path(work_dir);
    CC_CHECK(
        cache_test_older_pair(
            work_dir, "target.o", "dep$dollar.h", "object"
        ),
        "写入美元符依赖"
    );
    char *depfile = cache_test_join(work_dir, "target.d");
    CC_CHECK(
        depfile &&
        cache_test_write_text(
            depfile, "target.o: dep$$dollar.h\n"
        ),
        "写入美元符转义依赖"
    );
    CCBOOL newer = CCTRUE;
    CC_CHECK(
        mk_depfile_newer(
            "target.o", "target.d", work_dir, &newer
        ),
        "解析美元符转义"
    );
    CC_CHECK_EQ_I64("美元符依赖未更新", CCFALSE, newer);
    if (depfile)
        ccalloc(depfile, 0, NULL);
    CC_CASE_END();
}

static void test_cache_dep_no_rule(void)
{
    const char *work_dir = "out/cache_dep_no_rule";
    CC_CASE("CACHE-DEP-014", "无规则依赖文件触发变更");
    cache_test_reset_path(work_dir);
    char *target = cache_test_join(work_dir, "target.o");
    char *depfile = cache_test_join(work_dir, "target.d");
    CC_CHECK(
        target && cache_test_write_text(target, "object"),
        "写入目标"
    );
    CC_CHECK(
        depfile &&
        cache_test_write_text(depfile, "# no rule\n"),
        "写入无规则依赖文件"
    );
    CCBOOL newer = CCFALSE;
    CC_CHECK(
        mk_depfile_newer(
            "target.o", "target.d", work_dir, &newer
        ),
        "解析无规则文件"
    );
    CC_CHECK_EQ_I64("无规则触发", CCTRUE, newer);
    if (depfile)
        ccalloc(depfile, 0, NULL);
    if (target)
        ccalloc(target, 0, NULL);
    CC_CASE_END();
}

void test_cache(void)
{
    test_cache_format_legacy();
    test_cache_command_first();
    test_cache_command_same();
    test_cache_command_changed_args();
    test_cache_command_collision();
    test_cache_command_persist();
    test_cache_file_readonly();
    test_cache_file_same();
    test_cache_file_same_size();
    test_cache_file_size_change();
    test_cache_file_missing();
    test_cache_commit_explicit();
    test_cache_build_failure_commit();
    test_cache_dep_single();
    test_cache_dep_lf();
    test_cache_dep_crlf();
    test_cache_dep_escaped_space();
    test_cache_dep_empty_rule();
    test_cache_dep_drive();
    test_cache_dep_updated();
    test_cache_dep_missing();
    test_cache_dep_missing_target();
    test_cache_dep_missing_depfile();
    test_cache_dep_comment();
    test_cache_dep_hash();
    test_cache_dep_dollar();
    test_cache_dep_no_rule();
}
