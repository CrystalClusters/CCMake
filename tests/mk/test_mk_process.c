/*
 * @Description: MK Process 测试（M7）
 * Copyright (c) 2026 by lizaterop@gmail.com, All Rights Reserved.
 */

#include "test_header.h"

#include "mk/mk_process.h"

#include <stdlib.h>
#include <string.h>

static CCBOOL process_run_stream(
    const char *stream,
    const char *exit_code,
    CCUINT64 capture_limit,
    MKProcessResult *result
)
{
    memset(result, 0, sizeof(*result));
    const char *args[] = {
        "--test-subprocess", stream, "131072", exit_code, NULL
    };
    MKProcessSpec spec;
    memset(&spec, 0, sizeof(spec));
    spec.program = test_program_path();
    spec.argv = args;
    spec.capture_limit = capture_limit;
    MKProcess *process = mk_process_create(&spec);
    if (!process)
        return CCFALSE;
    if (!mk_process_start(process))
    {
        mk_process_destroy(process);
        return CCFALSE;
    }
    CCBOOL ok = mk_process_wait(process, result);
    mk_process_destroy(process);
    return ok;
}

static CCBOOL process_output_has_markers(
    const MKProcessResult *result
)
{
    const CCUINT32 prefix_len =
        (CCUINT32)(sizeof(CC_TEST_STREAM_PREFIX) - 1);
    const CCUINT32 suffix_len =
        (CCUINT32)(sizeof(CC_TEST_STREAM_SUFFIX) - 1);
    if (!result->output.data ||
        result->output.len < prefix_len + suffix_len)
        return CCFALSE;
    if (memcmp(
            result->output.data,
            CC_TEST_STREAM_PREFIX, prefix_len
        ) != 0)
        return CCFALSE;
    return memcmp(
        result->output.data +
            result->output.len - suffix_len,
        CC_TEST_STREAM_SUFFIX, suffix_len
    ) == 0 ? CCTRUE : CCFALSE;
}

void test_mk_process(void)
{
#ifdef CC_WINDOWS
    const char *program = "cmd.exe";
    const char *args[] = {"/c", "echo", "hello", NULL};
#elif defined(CC_ANDROID)
    const char *program = "/system/bin/sh";
    const char *args[] = {"-c", "echo hello", NULL};
#else
    const char *program = "/bin/sh";
    const char *args[] = {"-c", "echo hello", NULL};
#endif

    CC_CASE("PROC-001", "进程输出与退出码");
    {
        MKProcessSpec spec;
        memset(&spec, 0, sizeof(spec));
        spec.program = program;
        spec.argv = args;
        MKProcess *process = mk_process_create(&spec);
        CC_CHECK(process != NULL, "进程创建");
        CC_CHECK(mk_process_start(process), "进程启动");
        MKProcessResult result;
        CC_CHECK(mk_process_wait(process, &result), "进程等待");
        CC_CHECK(result.exited, "进程退出");
        CC_CHECK_EQ_I64("退出码", 0, (CCINT64)result.exit_code);
        CC_CHECK(
            result.output.data &&
            strstr(result.output.data, "hello") != NULL,
            "输出捕获"
        );
        mk_process_result_clear(&result);
        mk_process_destroy(process);
    }
    CC_CASE_END();

    CC_CASE("PROC-002", "输出捕获上限");
    {
        MKProcessSpec spec;
        memset(&spec, 0, sizeof(spec));
        spec.program = program;
        spec.argv = args;
        spec.capture_limit = 2;
        MKProcess *process = mk_process_create(&spec);
        CC_CHECK(process != NULL, "进程创建");
        CC_CHECK(mk_process_start(process), "进程启动");
        MKProcessResult result;
        CC_CHECK(mk_process_wait(process, &result), "进程等待");
        CC_CHECK(result.capture_failed, "捕获超限被拒绝");
        CC_CHECK(
            result.output.len <= 2, "捕获长度受限"
        );
        mk_process_result_clear(&result);
        mk_process_destroy(process);
    }
    CC_CASE_END();

    CC_CASE("PROC-003", "大量 stderr 输出正常退出");
    {
        MKProcessResult result;
        CC_CHECK(
            process_run_stream("stderr", "0", 0, &result),
            "进程等待"
        );
        CC_CHECK(result.exited, "进程退出");
        CC_CHECK(!result.capture_failed, "输出未截断");
        CC_CHECK_EQ_I64(
            "退出码", 0, (CCINT64)result.exit_code
        );
        CC_CHECK_EQ_I64(
            "输出长度", CC_TEST_STREAM_SIZE,
            (CCINT64)result.output.len
        );
        CC_CHECK(
            process_output_has_markers(&result),
            "输出首尾标记"
        );
        CC_CHECK(
            cc_test_stream_matches(
                result.output.data, result.output.len,
                CC_TEST_STREAM_SIZE
            ),
            "输出字节流完整"
        );
        mk_process_result_clear(&result);
    }
    CC_CASE_END();

    CC_CASE("PROC-004", "大量 stderr 输出非零退出");
    {
        MKProcessResult result;
        CC_CHECK(
            process_run_stream("stderr", "7", 0, &result),
            "进程等待"
        );
        CC_CHECK(result.exited, "进程退出");
        CC_CHECK(!result.capture_failed, "输出未截断");
        CC_CHECK_EQ_I64(
            "退出码", 7, (CCINT64)result.exit_code
        );
        CC_CHECK_EQ_I64(
            "输出长度", CC_TEST_STREAM_SIZE,
            (CCINT64)result.output.len
        );
        CC_CHECK(
            process_output_has_markers(&result),
            "输出首尾标记"
        );
        CC_CHECK(
            cc_test_stream_matches(
                result.output.data, result.output.len,
                CC_TEST_STREAM_SIZE
            ),
            "输出字节流完整"
        );
        mk_process_result_clear(&result);
    }
    CC_CASE_END();

    CC_CASE("PROC-005", "双流合并输出完整排空");
    {
        MKProcessResult result;
        CC_CHECK(
            process_run_stream("both", "9", 0, &result),
            "进程等待"
        );
        CC_CHECK(result.exited, "进程退出");
        CC_CHECK(!result.capture_failed, "输出未截断");
        CC_CHECK_EQ_I64(
            "退出码", 9, (CCINT64)result.exit_code
        );
        CC_CHECK_EQ_I64(
            "输出长度", CC_TEST_STREAM_SIZE,
            (CCINT64)result.output.len
        );
        CC_CHECK(
            process_output_has_markers(&result),
            "输出首尾标记"
        );
        CC_CHECK(
            cc_test_stream_matches(
                result.output.data, result.output.len,
                CC_TEST_STREAM_SIZE
            ),
            "合并字节流顺序一致"
        );
        mk_process_result_clear(&result);
    }
    CC_CASE_END();

    CC_CASE("PROC-006", "输出捕获上限持续排空");
    {
        MKProcessResult result;
        CC_CHECK(
            process_run_stream("stderr", "11", 64, &result),
            "进程等待"
        );
        CC_CHECK(result.exited, "进程退出");
        CC_CHECK(result.capture_failed, "捕获超限标记");
        CC_CHECK(
            result.output.len <= 64,
            "捕获长度不超过上限"
        );
        CC_CHECK_EQ_I64(
            "捕获长度", 64, (CCINT64)result.output.len
        );
        CC_CHECK_EQ_I64(
            "退出码", 11, (CCINT64)result.exit_code
        );

        char expected[64];
        for (CCUINT32 i = 0; i < (CCUINT32)sizeof(expected); i++)
            expected[i] = cc_test_stream_byte(
                i, CC_TEST_STREAM_SIZE
            );
        CC_CHECK_EQ_MEM(
            "截断前缀",
            expected, sizeof(expected),
            result.output.data, result.output.len
        );
        mk_process_result_clear(&result);
    }
    CC_CASE_END();

#ifdef CC_WINDOWS
    CC_CASE("PROC-007", "Windows 环境变量合并覆盖");
    {
        const char *args[] = {
            "--test-subprocess", "env", "PATH",
            "SystemRoot", "CCMAKE_TEST_ENV", NULL
        };
        const char *envp[] = {
            "PATH=CCMAKE_TEST_OVERRIDE",
            "CCMAKE_TEST_ENV=child",
            NULL
        };
        MKProcessSpec spec;
        memset(&spec, 0, sizeof(spec));
        spec.program = test_program_path();
        spec.argv = args;
        spec.envp = envp;
        MKProcess *process = mk_process_create(&spec);
        CC_CHECK(process != NULL, "进程创建");
        CCBOOL started =
            process && mk_process_start(process)
                ? CCTRUE : CCFALSE;
        CC_CHECK(started, "进程启动");
        MKProcessResult result;
        memset(&result, 0, sizeof(result));
        if (started)
            CC_CHECK(
                mk_process_wait(process, &result),
                "进程等待"
            );
        CC_CHECK_EQ_I64(
            "退出码", 0, (CCINT64)result.exit_code
        );

        const char *system_root = getenv("SystemRoot");
        if (!system_root)
            system_root = "";
        char expected[1024];
        snprintf(
            expected, sizeof(expected),
            "PATH=CCMAKE_TEST_OVERRIDE|SystemRoot=%s|"
            "CCMAKE_TEST_ENV=child",
            system_root
        );
        CC_CHECK_EQ_STR(
            "环境合并结果", expected, result.output.data
        );
        mk_process_result_clear(&result);
        mk_process_destroy(process);
    }
    CC_CASE_END();
#endif
}
