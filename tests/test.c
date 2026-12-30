/*
 * @Description: CCMake 测试入口：套件表、命令行参数与退出码。
 * Copyright (c) 2026 by lizaterop@gmail.com, All Rights Reserved.
 */

#include "test_header.h"

#include <stdlib.h>
#include <string.h>

#ifdef CC_WINDOWS
#include <fcntl.h>
#include <io.h>
#endif

typedef struct test_suite {
    const char *name;
    const char *title;
    void (*run)(void);
} test_suite;

static const test_suite g_suites[] = {
    { "CMD", "命令行解析", test_cmd },
    { "CACHE", "构建缓存", test_cache },
    { "MC", "MC 文件检查与定位", test_mc_locate },
    { "PARSE", "MC 内容解析", test_mc_parse },
    { "VARS", "全局变量树", test_ccvar },
    { "MK", "MK 词法分析", test_mk_lexer },
    { "MKAST", "MK AST 模型", test_mk_ast },
    { "MKPARSER", "MK Parser 基础设施", test_mk_parser_base },
    { "MKEXPR", "MK 表达式解析", test_mk_parser_expr },
    { "MKSTMT", "MK 语句解析", test_mk_parser_stmt },
    { "MKSTRESS", "MK Parser 压力测试", test_mk_parser_stress },
    { "MKVALUE", "MK 值模型", test_mk_value },
    { "MKBUILTIN", "MK 内建函数", test_mk_builtin },
    { "MKSEMANTIC", "MK 语义分析", test_mk_semantic },
    { "MKRUNTIME", "MK Configure 运行时", test_mk_runtime },
    { "MKPROC", "MK Process", test_mk_process },
    { "MKEXEC", "MK Executor", test_mk_executor },
    { "MKPROGRAM", "MK 模块与 Configure 入口", test_mk_program },
    { "MKPOOL", "MK 函数级线程池", test_mk_pool }
};

#define SUITE_COUNT ((CCUINT32)(sizeof(g_suites) / sizeof(g_suites[0])))

static const char *g_test_program_path = NULL;

const char *test_program_path(void)
{
    return g_test_program_path;
}

char cc_test_stream_byte(CCUINT32 offset, CCUINT32 total)
{
    const CCUINT32 prefix_len =
        (CCUINT32)(sizeof(CC_TEST_STREAM_PREFIX) - 1);
    const CCUINT32 suffix_len =
        (CCUINT32)(sizeof(CC_TEST_STREAM_SUFFIX) - 1);
    if (offset < prefix_len)
        return CC_TEST_STREAM_PREFIX[offset];
    if (suffix_len <= total && offset >= total - suffix_len)
        return CC_TEST_STREAM_SUFFIX[
            offset - (total - suffix_len)
        ];
    return (char)('a' + (offset % 26u));
}

CCBOOL cc_test_stream_matches(
    const char *data, CCUINT32 len, CCUINT32 total
)
{
    if (!data || len != total)
        return CCFALSE;
    for (CCUINT32 i = 0; i < total; i++)
    {
        if (data[i] != cc_test_stream_byte(i, total))
            return CCFALSE;
    }
    return CCTRUE;
}

static CCBOOL inner_parse_u32(
    const char *text, CCUINT32 *out
)
{
    if (!text || !*text || !out)
        return CCFALSE;
    CCUINT64 value = 0;
    for (const char *p = text; *p; p++)
    {
        if (*p < '0' || *p > '9')
            return CCFALSE;
        value = value * 10 + (CCUINT64)(*p - '0');
        if (value > (CCUINT64)0xFFFFFFFFu)
            return CCFALSE;
    }
    *out = (CCUINT32)value;
    return CCTRUE;
}

static CCBOOL inner_write_stream(
    FILE *stream, const char *chunk, CCUINT32 len
)
{
    if (fwrite(chunk, 1, (size_t)len, stream) != (size_t)len)
        return CCFALSE;
    return fflush(stream) == 0 ? CCTRUE : CCFALSE;
}

static CCBOOL inner_subprocess_output(
    const char *target, CCUINT32 size
)
{
    char chunk[4096];
    CCUINT32 offset = 0;
    while (offset < size)
    {
        CCBOOL both = strcmp(target, "both") == 0;
        CCUINT32 step = both ? 2048u : (CCUINT32)sizeof(chunk);
        CCUINT32 len = size - offset;
        if (len > step)
            len = step;
        for (CCUINT32 i = 0; i < len; i++)
            chunk[i] = cc_test_stream_byte(offset + i, size);

        FILE *stream = stdout;
        if (strcmp(target, "stderr") == 0 ||
            (both && ((offset / 2048u) % 2u) != 0))
            stream = stderr;
        if (!inner_write_stream(stream, chunk, len))
            return CCFALSE;
        offset += len;
    }
    return CCTRUE;
}

static int inner_subprocess_env(int argc, char **argv)
{
    for (int i = 3; i < argc; i++)
    {
        const char *value = getenv(argv[i]);
        if (!value)
            value = "";
        if (fputs(argv[i], stdout) == EOF ||
            fputc('=', stdout) == EOF ||
            fputs(value, stdout) == EOF)
            return 125;
        if (i + 1 < argc && fputc('|', stdout) == EOF)
            return 125;
    }
    return fflush(stdout) == 0 ? 0 : 125;
}

static int inner_test_subprocess(int argc, char **argv)
{
    if (argc < 4)
        return 2;
    if (strcmp(argv[2], "env") == 0)
        return inner_subprocess_env(argc, argv);

    if (argc != 5)
        return 2;
    CCUINT32 size = 0;
    CCUINT32 exit_code = 0;
    if (!inner_parse_u32(argv[3], &size) ||
        !inner_parse_u32(argv[4], &exit_code) ||
        exit_code > 255u)
        return 2;
    if (!inner_subprocess_output(argv[2], size))
        return 125;
    return (int)exit_code;
}

static void inner_print_usage(void)
{
    color_print(
        CC_TEXT_COLOR(CC_BCYAN, CC_DEFAULT)
        "用法: ccmake_test [all|<套件名>] [--help]\n"
    );
    color_print("套件名: ");
    for (CCUINT32 i = 0; i < SUITE_COUNT; i++)
        color_print("%s%s", i ? "|" : "", g_suites[i].name);
    color_print("\n无参数时运行全部套件。\n");
}

static int inner_find_suite(const char *name)
{
    if (!name || !*name) return -1;
    if (!strcmp(name, "all")) return 100;
    for (CCUINT32 i = 0; i < SUITE_COUNT; i++)
        if (!strcmp(name, g_suites[i].name)) return (int)i;
    return -1;
}

static int inner_run_one(CCUINT32 index)
{
    cc_test_suite_begin(g_suites[index].name, g_suites[index].title);
    g_suites[index].run();
    cc_test_suite_end();
    return cc_test_suite_failures() ? 1 : 0;
}

static int inner_run_all(void)
{
    int failed = 0;
    for (CCUINT32 i = 0; i < SUITE_COUNT; i++)
    {
        if (inner_run_one(i)) failed = 1;
    }
    return failed;
}

int main(int argc, char **argv)
{
    const char *suite = NULL;
    int index;
    int failed;

    g_test_program_path = argv[0];
    if (argc > 1 && strcmp(argv[1], "--test-subprocess") == 0)
    {
#ifdef CC_WINDOWS
        _setmode(_fileno(stdout), _O_BINARY);
        _setmode(_fileno(stderr), _O_BINARY);
#endif
        return inner_test_subprocess(argc, argv);
    }

    for (int i = 1; i < argc; i++)
    {
        if (!strcmp(argv[i], "--help") || !strcmp(argv[i], "-h"))
        {
            inner_print_usage();
            return 0;
        }
        if (argv[i][0] == '-')
        {
            color_print(
                CC_TEXT_COLOR(CC_BRED, CC_DEFAULT)
                "[错误] 未知选项: %s\n", argv[i]
            );
            inner_print_usage();
            return 2;
        }
        if (suite)
        {
            color_print(
                CC_TEXT_COLOR(CC_BRED, CC_DEFAULT)
                "[错误] 多余的套件参数: %s\n", argv[i]
            );
            inner_print_usage();
            return 2;
        }
        suite = argv[i];
    }

    if (!suite)
        suite = "all";

    index = inner_find_suite(suite);
    if (index < 0)
    {
        color_print(
            CC_TEXT_COLOR(CC_BRED, CC_DEFAULT)
            "[错误] 未知套件: %s\n", suite
        );
        inner_print_usage();
        return 2;
    }

#ifdef CC_RELEASE
    cc_test_begin("CCMake release");
#else
    cc_test_begin("CCMake debug");
#endif

    failed = (index == 100) ? inner_run_all() : inner_run_one((CCUINT32)index);

    cc_test_print_summary();
    return (failed || cc_test_failures()) ? 1 : 0;
}
