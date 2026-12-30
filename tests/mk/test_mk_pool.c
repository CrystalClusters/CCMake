/*
 * @Description: MK 函数级线程池内建、并发隔离与输出顺序测试。
 * Copyright (c) 2026 by lizaterop@gmail.com, All Rights Reserved.
 */

#include "test_cache_util.h"
#include "test_header.h"
#include "test_harness.h"
#include "mk_test_context.h"

#include "build.h"
#include "ccmake_cache.h"
#include "ccmake_header.h"
#include "ccvar.h"

#include <ccalloc.h>

#include <stdio.h>
#include <string.h>

#define MK_POOL_TEST_COMMENT CC_DBG_REL_TAG("MK 线程池测试", NULL)

static CCBOOL pool_test_build(
    const char *work_dir, const char *script_name
)
{
    char *argv[] = {
        "ccmake", "-f", (char *)script_name,
        "-C", (char *)work_dir
    };
    init_global_var();
    CCBOOL ok = parse_cmd(5, argv);
    CCBOOL vars_ready = CCFALSE;
    if (ok)
    {
        vars_ready = ccvar_global_init();
        ok = vars_ready;
    }
    if (ok)
        ok = build_project();
    if (vars_ready)
        ccvar_global_deinit();
    clear_global_var();
    return ok;
}

static CCBOOL pool_test_write_script(
    const char *work_dir, const char *script_name,
    const char *source
)
{
    char *path = cache_test_join(work_dir, script_name);
    if (!path)
        return CCFALSE;
    CCBOOL ok = cache_test_write_text(path, source);
    ccalloc(path, 0, NULL);
    return ok;
}

static CCBOOL pool_test_run_script(
    const char *work_dir, const char *script_name,
    const char *source
)
{
    cache_test_reset_path(work_dir);
    if (!pool_test_write_script(work_dir, script_name, source))
        return CCFALSE;
    return pool_test_build(work_dir, script_name);
}

static CCBOOL pool_test_run_script_capture(
    const char *work_dir, const char *script_name,
    const char *source, char *output, size_t output_size
)
{
    if (!output || output_size == 0)
        return CCFALSE;
    output[0] = '\0';
    cache_test_reset_path(work_dir);
    if (!pool_test_write_script(work_dir, script_name, source))
        return CCFALSE;

    cc_test_capture capture;
    if (!cc_test_capture_begin(&capture))
        return CCFALSE;
    CCBOOL ok = pool_test_build(work_dir, script_name);
    cc_test_capture_end(&capture, output, output_size);
    return ok;
}

static char *pool_test_escape(const char *text)
{
    if (!text)
        return NULL;
    CCUINT64 len = (CCUINT64)strlen(text);
    char *out = ccalloc(
        NULL, len * 2 + 1, MK_POOL_TEST_COMMENT
    );
    if (!out)
        return NULL;
    CCUINT64 at = 0;
    for (CCUINT64 i = 0; i < len; i++)
    {
        if (text[i] == '\\' || text[i] == '"')
            out[at++] = '\\';
        out[at++] = text[i];
    }
    out[at] = '\0';
    return out;
}

static CCUINT32 pool_test_count_matches(
    const char *text, const char *needle
)
{
    if (!text || !needle || !needle[0])
        return 0;
    CCUINT32 count = 0;
    size_t needle_len = strlen(needle);
    const char *cursor = text;
    while ((cursor = strstr(cursor, needle)) != NULL)
    {
        count++;
        cursor += needle_len;
    }
    return count;
}

static void pool_test_semantic_reject(
    const char *source, const char *expected
)
{
    MKTestContext ctx;
    mk_test_context_init(&ctx);
    CCBOOL loaded = mk_test_context_load(&ctx, source);
    CC_CHECK(!loaded, "非法线程池调用被 Semantic 拒绝");
    const MKDiagnostic *diagnostic = mk_test_context_diag(&ctx);
    CC_CHECK(
        diagnostic && diagnostic->message &&
        strstr(diagnostic->message, expected) != NULL,
        "线程池语义诊断匹配"
    );
    mk_test_context_clear(&ctx);
}

static void pool_test_empty_queue(void)
{
    const char *source =
        "func main() -> void {\n"
        "    list<bool> results = pool_run();\n"
        "    if (len(results) != 0) {\n"
        "        copy(\"__pool_missing__\", \"__pool_bad__\");\n"
        "    }\n"
        "}\n";
    CC_CHECK(
        pool_test_run_script(
            "out/mkpool_empty", "main.mk", source
        ),
        "空队列返回空列表"
    );
}

static void pool_test_bool_result_order(void)
{
    const char *source =
        "func choose(int n) -> int { return n; }\n"
        "func task(int n) -> bool { return n != 1; }\n"
        "func main() -> void {\n"
        "    pool_add(task, choose(0));\n"
        "    pool_add(task, 1);\n"
        "    pool_add(task, 2);\n"
        "    list<bool> results = pool_run();\n"
        "    if (len(results) != 3 || !results[0] ||\n"
        "        results[1] || !results[2]) {\n"
        "        copy(\"__pool_missing__\", \"__pool_bad__\");\n"
        "    }\n"
        "}\n";
    CC_CHECK(
        pool_test_run_script(
            "out/mkpool_bool_order", "main.mk", source
        ),
        "布尔任务结果保持提交顺序"
    );
}

static void pool_test_non_bool_results(void)
{
    const char *source =
        "func zero() -> int { return 7; }\n"
        "func task_void(int n) -> void {}\n"
        "func task_int(int n) -> int { return n + 1; }\n"
        "func task_float(int n) -> float { return 1.5; }\n"
        "func task_string(int n) -> string { return \"ok\"; }\n"
        "func task_list(int n) -> list<int> { return {1, 2}; }\n"
        "func task_error(int n) -> void { error(\"task error\"); }\n"
        "func main() -> void {\n"
        "    pool_add(zero);\n"
        "    pool_add(task_void, 1);\n"
        "    pool_add(task_int, 2);\n"
        "    pool_add(task_float, 3);\n"
        "    pool_add(task_string, 4);\n"
        "    pool_add(task_list, 5);\n"
        "    pool_add(task_error, 6);\n"
        "    list<bool> results = pool_run();\n"
        "    if (len(results) != 7 || !results[0] ||\n"
        "        !results[1] || !results[2] || !results[3] ||\n"
        "        !results[4] || !results[5] || results[6]) {\n"
        "        copy(\"__pool_missing__\", \"__pool_bad__\");\n"
        "    }\n"
        "}\n";
    CC_CHECK(
        pool_test_run_script(
            "out/mkpool_non_bool", "main.mk", source
        ),
        "非布尔任务返回值判定"
    );
}

static void pool_test_parallel_command(void)
{
    char *program = pool_test_escape(test_program_path());
    CC_CHECK(program != NULL, "转义测试程序路径");
    if (!program)
        return;

    char source[4096];
    int written = snprintf(
        source, sizeof(source),
        "func build_task(int id) -> bool {\n"
        "    command(\"%s\", "
        "{\"--test-subprocess\", \"stderr\", "
        "\"131072\", \"0\"});\n"
        "    print(\"TASK-DONE-%%d\\n\", id);\n"
        "    return true;\n"
        "}\n"
        "func main() -> void {\n"
        "    pool_add(build_task, 0);\n"
        "    pool_add(build_task, 1);\n"
        "    list<bool> results = pool_run();\n"
        "    if (len(results) != 2 ||\n"
        "        !results[0] || !results[1]) {\n"
        "        copy(\"__pool_missing__\", \"__pool_bad__\");\n"
        "    }\n"
        "}\n",
        program
    );
    ccalloc(program, 0, NULL);
    CC_CHECK(
        written > 0 && (size_t)written < sizeof(source),
        "生成并发命令脚本"
    );
    if (written <= 0 || (size_t)written >= sizeof(source))
        return;
    CC_CHECK(
        pool_test_run_script(
            "out/mkpool_parallel_cmd", "main.mk", source
        ),
        "并发命令输出排空"
    );
}

static void pool_test_cache_concurrent(void)
{
    const char *work_dir = "out/mkpool_cache";
    cache_test_reset_path(work_dir);
    char *input = cache_test_join(work_dir, "cache_input.txt");
    CC_CHECK(
        input && cache_test_write_text(input, "cache input\n"),
        "写入缓存输入文件"
    );
    if (input)
        ccalloc(input, 0, NULL);

    const char *source =
        "func cache_task(string key, string file, bool fail) -> bool {\n"
        "    if (fail) {\n"
        "        error(\"cache sibling failure\");\n"
        "        return false;\n"
        "    }\n"
        "    _ = cache_command_changed(key, \"cc\", {\"-c\", file});\n"
        "    cache_command_save(key, \"cc\", {\"-c\", file});\n"
        "    _ = cache_file_changed(file);\n"
        "    cache_file_save(file);\n"
        "    return true;\n"
        "}\n"
        "func main() -> void {\n"
        "    pool_add(cache_task, \"cache_a\", \"cache_input.txt\", false);\n"
        "    pool_add(cache_task, \"cache_b\", \"cache_input.txt\", false);\n"
        "    pool_add(cache_task, \"cache_fail\", \"cache_input.txt\", true);\n"
        "    list<bool> results = pool_run();\n"
        "    if (len(results) != 3 || !results[0] ||\n"
        "        !results[1] || results[2]) {\n"
        "        copy(\"__pool_missing__\", \"__pool_bad__\");\n"
        "    }\n"
        "    copy(\"__pool_missing_commit__\", \"__pool_bad__\");\n"
        "}\n";
    CC_CHECK(
        pool_test_write_script(work_dir, "main.mk", source),
        "写入缓存脚本"
    );
    CC_CHECK(
        !pool_test_build(work_dir, "main.mk"),
        "兄弟任务失败使构建失败"
    );

    CC_CHECK(ccmake_cache_init(work_dir), "重新初始化缓存");
    const char *args[] = {"-c", "cache_input.txt"};
    CCBOOL changed = CCTRUE;
    CC_CHECK(
        ccmake_cache_command_changed(
            "cache_a", "cc", args, 2, &changed
        ) && !changed,
        "成功任务 cache_a 显式保存保留"
    );
    changed = CCTRUE;
    CC_CHECK(
        ccmake_cache_command_changed(
            "cache_b", "cc", args, 2, &changed
        ) && !changed,
        "成功任务 cache_b 显式保存保留"
    );
    changed = CCTRUE;
    CC_CHECK(
        ccmake_cache_command_changed(
            "cache_fail", "cc", args, 2, &changed
        ) && changed,
        "失败任务无命令保存记录"
    );
    changed = CCTRUE;
    CC_CHECK(
        ccmake_cache_file_changed(
            "cache_input.txt", &changed
        ) && !changed,
        "成功任务文件保存保留"
    );
    ccmake_cache_shutdown();
}

static void pool_test_global_readonly(void)
{
    const char *source =
        "int counter = 0;\n"
        "func good(int n) -> bool {\n"
        "    print(\"good-%d\\n\", n);\n"
        "    return true;\n"
        "}\n"
        "func mutate(int n) -> int {\n"
        "    counter += n;\n"
        "    return n;\n"
        "}\n"
        "func main() -> void {\n"
        "    pool_add(good, 1);\n"
        "    pool_add(mutate, 2);\n"
        "    list<bool> results = pool_run();\n"
        "    if (len(results) != 2 || !results[0] ||\n"
        "        results[1] || counter != 0) {\n"
        "        copy(\"__pool_missing__\", \"__pool_bad__\");\n"
        "    }\n"
        "}\n";
    char output[4096];
    CC_CHECK(
        pool_test_run_script_capture(
            "out/mkpool_global", "main.mk",
            source, output, sizeof(output)
        ),
        "全局变量修改仅使当前任务失败"
    );
    CC_CHECK(
        strstr(output, "并发任务内不允许修改模块全局变量") != NULL,
        "全局变量只读诊断清晰"
    );
}

static void pool_test_nested_rejected(void)
{
    const char *source =
        "func target(int n) -> void {}\n"
        "func nested_add(int n) -> void {\n"
        "    pool_add(target, n);\n"
        "}\n"
        "func nested_run(int n) -> void {\n"
        "    list<bool> results = pool_run();\n"
        "}\n"
        "func nested_clear(int n) -> void {\n"
        "    pool_clear();\n"
        "}\n"
        "func main() -> void {\n"
        "    pool_add(nested_add, 1);\n"
        "    pool_add(nested_run, 2);\n"
        "    pool_add(nested_clear, 3);\n"
        "    list<bool> results = pool_run();\n"
        "    if (len(results) != 3 || results[0] ||\n"
        "        results[1] || results[2]) {\n"
        "        copy(\"__pool_missing__\", \"__pool_bad__\");\n"
        "    }\n"
        "}\n";
    char output[4096];
    CC_CHECK(
        pool_test_run_script_capture(
            "out/mkpool_nested", "main.mk",
            source, output, sizeof(output)
        ),
        "嵌套线程池调用仅使当前任务失败"
    );
    CC_CHECK_EQ_I64(
        "嵌套线程池诊断数量",
        3,
        pool_test_count_matches(
            output, "并发任务内不允许嵌套调用线程池"
        )
    );
}

static void pool_test_queue_clear(void)
{
    const char *source =
        "func mark(int n) -> bool {\n"
        "    print(\"MARK-%d\\n\", n);\n"
        "    return true;\n"
        "}\n"
        "func main() -> void {\n"
        "    pool_add(mark, 1);\n"
        "    pool_clear();\n"
        "    list<bool> empty = pool_run();\n"
        "    pool_add(mark, 2);\n"
        "    list<bool> one = pool_run();\n"
        "    list<bool> after = pool_run();\n"
        "    if (len(empty) != 0 || len(one) != 1 ||\n"
        "        !one[0] || len(after) != 0) {\n"
        "        copy(\"__pool_missing__\", \"__pool_bad__\");\n"
        "    }\n"
        "}\n";
    char output[4096];
    CC_CHECK(
        pool_test_run_script_capture(
            "out/mkpool_clear", "main.mk",
            source, output, sizeof(output)
        ),
        "显式清空与运行后自动清空"
    );
    CC_CHECK(strstr(output, "MARK-2") != NULL, "清空后新任务执行");
    CC_CHECK(strstr(output, "MARK-1") == NULL, "显式清空阻止旧任务");
}

static void pool_test_imported_function(void)
{
    const char *work_dir = "out/mkpool_import";
    cache_test_reset_path(work_dir);
    const char *helper =
        "func helper_value(int n) -> bool {\n"
        "    return n > 1;\n"
        "}\n";
    const char *library =
        "@import func helper_value from \"helper.mk\";\n"
        "func imported_task(int n) -> bool {\n"
        "    print(\"IMPORT-%d\\n\", n);\n"
        "    return helper_value(n);\n"
        "}\n";
    const char *root =
        "@import func imported_task from \"lib.mk\";\n"
        "func main() -> void {\n"
        "    pool_add(imported_task, 2);\n"
        "    pool_add(imported_task, 0);\n"
        "    list<bool> results = pool_run();\n"
        "    if (len(results) != 2 || !results[0] || results[1]) {\n"
        "        copy(\"__pool_missing__\", \"__pool_bad__\");\n"
        "    }\n"
        "}\n";
    CC_CHECK(
        pool_test_write_script(work_dir, "helper.mk", helper) &&
        pool_test_write_script(work_dir, "lib.mk", library) &&
        pool_test_write_script(work_dir, "main.mk", root),
        "写入跨模块脚本"
    );

    char output[4096];
    cc_test_capture capture;
    CC_CHECK(cc_test_capture_begin(&capture), "开始捕获导入任务输出");
    CCBOOL ok = pool_test_build(work_dir, "main.mk");
    cc_test_capture_end(&capture, output, sizeof(output));
    CC_CHECK(ok, "导入函数并发执行");
    CC_CHECK(
        strstr(output, "IMPORT-2") != NULL &&
        strstr(output, "IMPORT-0") != NULL,
        "导入任务日志可见"
    );
}

static void pool_test_semantic_validation(void)
{
    pool_test_semantic_reject(
        "func task() -> void {}\n"
        "func main() -> void { pool_add(); }\n",
        "参数数量"
    );
    pool_test_semantic_reject(
        "func task() -> void {}\n"
        "func main() -> void { pool_add(\"task\"); }\n",
        "第一个实参必须是函数标识符"
    );
    pool_test_semantic_reject(
        "func task() -> void {}\n"
        "func main() -> void { pool_add(\"a\" + \"b\"); }\n",
        "第一个实参必须是函数标识符"
    );
    pool_test_semantic_reject(
        "func task(int n) -> void {}\n"
        "func main() -> void {\n"
        "    int task = 1;\n"
        "    pool_add(task, 1);\n"
        "}\n",
        "目标不能是变量"
    );
    pool_test_semantic_reject(
        "func main() -> void { pool_add(print, \"x\"); }\n",
        "不能接收内建函数"
    );
    pool_test_semantic_reject(
        "func main() -> void { pool_add(missing, 1); }\n",
        "目标函数未定义"
    );
    pool_test_semantic_reject(
        "func task(int a, int b) -> void {}\n"
        "func main() -> void { pool_add(task, 1); }\n",
        "需要 2 个参数，实际 1"
    );
    pool_test_semantic_reject(
        "func task(string value) -> void {}\n"
        "func main() -> void { pool_add(task, 1); }\n",
        "类型不匹配"
    );
}

static void pool_test_output_blocks(void)
{
    char *program = pool_test_escape(test_program_path());
    CC_CHECK(program != NULL, "转义输出测试程序路径");
    if (!program)
        return;

    char source[4096];
    int written = snprintf(
        source, sizeof(source),
        "func emit(int id, string tag) -> bool {\n"
        "    print(\"BEGIN-%%s\\n\", tag);\n"
        "    command(\"%s\", "
        "{\"--test-subprocess\", \"stderr\", \"4096\", \"0\"});\n"
        "    print(\"END-%%s\\n\", tag);\n"
        "    return true;\n"
        "}\n"
        "func main() -> void {\n"
        "    pool_add(emit, 0, \"0\");\n"
        "    pool_add(emit, 1, \"1\");\n"
        "    list<bool> results = pool_run();\n"
        "    if (len(results) != 2 ||\n"
        "        !results[0] || !results[1]) {\n"
        "        copy(\"__pool_missing__\", \"__pool_bad__\");\n"
        "    }\n"
        "}\n",
        program
    );
    ccalloc(program, 0, NULL);
    CC_CHECK(
        written > 0 && (size_t)written < sizeof(source),
        "生成输出顺序脚本"
    );
    if (written <= 0 || (size_t)written >= sizeof(source))
        return;

    char output[16384];
    CC_CHECK(
        pool_test_run_script_capture(
            "out/mkpool_output", "main.mk",
            source, output, sizeof(output)
        ),
        "顺序日志脚本执行"
    );
    const char *begin0 = strstr(output, "BEGIN-0");
    const char *end0 = begin0 ? strstr(begin0, "END-0") : NULL;
    const char *begin1 = end0 ? strstr(end0, "BEGIN-1") : NULL;
    const char *end1 = begin1 ? strstr(begin1, "END-1") : NULL;
    CC_CHECK(
        begin0 && end0 && begin1 && end1,
        "任务日志按提交顺序整块输出"
    );
}

void test_mk_pool(void)
{
    CC_CASE("MKPOOL-RUN-001", "空任务队列");
    pool_test_empty_queue();
    CC_CASE_END();

    CC_CASE("MKPOOL-RESULT-001", "布尔任务结果保持提交顺序");
    pool_test_bool_result_order();
    CC_CASE_END();

    CC_CASE("MKPOOL-RESULT-002", "非布尔任务返回值的失败判定");
    pool_test_non_bool_results();
    CC_CASE_END();

    CC_CASE("MKPOOL-PARALLEL-001", "并发命令管道排空");
    pool_test_parallel_command();
    CC_CASE_END();

    CC_CASE("MKPOOL-CACHE-001", "并发任务缓存保存持久化");
    pool_test_cache_concurrent();
    CC_CASE_END();

    CC_CASE("MKPOOL-ISOLATION-001", "并发任务拒绝修改模块全局变量");
    pool_test_global_readonly();
    CC_CASE_END();

    CC_CASE("MKPOOL-ISOLATION-002", "并发任务拒绝嵌套线程池调用");
    pool_test_nested_rejected();
    CC_CASE_END();

    CC_CASE("MKPOOL-QUEUE-001", "任务队列清空行为");
    pool_test_queue_clear();
    CC_CASE_END();

    CC_CASE("MKPOOL-IMPORT-001", "导入函数并发执行");
    pool_test_imported_function();
    CC_CASE_END();

    CC_CASE("MKPOOL-SEMANTIC-001", "线程池调用的语义校验");
    pool_test_semantic_validation();
    CC_CASE_END();

    CC_CASE("MKPOOL-OUTPUT-001", "提交顺序决定整块日志输出");
    pool_test_output_blocks();
    CC_CASE_END();
}
