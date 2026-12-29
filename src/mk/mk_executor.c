/*
 * @Author: Renascent Adore lizaterop@gmail.com
 * @Date: 2026-11
 * @LastEditors: Renascent Adore lizaterop@gmail.com
 * @LastEditTime: 2026-11
 * @Description: MK 动作执行
 * Copyright (c) 2026 by lizaterop@gmail.com, All Rights Reserved.
 */

#include "mk_executor.h"
#include "mk_process.h"
#include "mk_safe.h"

#include <ccalloc.h>
#include <cc_dyn.h>
#include <cc_encoding.h>
#include <cchost.h>

#include <stdio.h>
#include <string.h>

#define MK_EXECUTOR_COMMENT CC_DBG_REL_TAG(".mk 执行", NULL)

struct mk_executor {
    MKExecutionPolicy policy;
    MKDiagnostic *diagnostic;
    MKString message;
};

static CCUINT32 mk_executor_list_count(const MKList *list)
{
    return list ? mk_list_count(list) : 0;
}

static char **mk_executor_list_strings(const MKList *list)
{
    CCUINT32 count = mk_executor_list_count(list);
    char **items = ccalloc(
        NULL, (CCUINT64)(count + 1) * sizeof(char *),
        MK_EXECUTOR_COMMENT
    );
    if (!items)
        return NULL;
    memset(items, 0, (size_t)(count + 1) * sizeof(char *));
    for (CCUINT32 i = 0; i < count; i++)
    {
        const MKValue *value = mk_list_at(list, i);
        if (!value || value->type != MK_VALUE_STRING)
        {
            ccalloc(items, 0, NULL);
            return NULL;
        }
        items[i] = value->as.string.data;
    }
    return items;
}

static char *mk_executor_local_path(const char *path)
{
    return cc_utf8_to_local(path, CC_LOCAL_SYSTEM);
}

static CCBOOL mk_executor_append_text(
    MKString *message, const char *text
)
{
    return mk_string_append(
        message, text, (CCUINT32)strlen(text)
    );
}

static CCBOOL mk_executor_append_integer(
    MKString *message, CCINT64 value
)
{
    char text[32];
    int count = snprintf(
        text, sizeof(text), "%lld", (long long)value
    );
    if (count <= 0 || (CCUINT32)count >= sizeof(text))
        return CCFALSE;
    return mk_string_append(message, text, (CCUINT32)count);
}

static CCBOOL mk_executor_append_quoted(
    MKString *message, const char *data, CCUINT32 len
)
{
    if (!mk_string_append(message, "\"", 1))
        return CCFALSE;
    CCUINT32 start = 0;
    for (CCUINT32 i = 0; i < len; i++)
    {
        if (data[i] != '"')
            continue;
        if (i > start &&
            !mk_string_append(message, data + start, i - start))
            return CCFALSE;
        if (!mk_string_append(message, "\\\"", 2))
            return CCFALSE;
        start = i + 1;
    }
    if (len > start &&
        !mk_string_append(message, data + start, len - start))
        return CCFALSE;
    return mk_string_append(message, "\"", 1);
}

static CCBOOL mk_executor_build_process_message(
    MKExecutor *executor,
    const MKAction *action,
    const char *headline,
    const MKProcessResult *process_result,
    const char *reason,
    CCUINT32 os_error
)
{
    MKString *message = &executor->message;
    mk_string_clear(message);
    if (!mk_executor_append_text(message, headline) ||
        !mk_executor_append_text(message, "：程序=") ||
        !mk_executor_append_quoted(
            message, action->program.data, action->program.len
        ) ||
        !mk_executor_append_text(message, "；参数="))
        goto Failed;

    CCUINT32 argc = mk_executor_list_count(action->args);
    if (argc == 0 &&
        !mk_executor_append_text(message, "(无)"))
        goto Failed;
    for (CCUINT32 i = 0; i < argc; i++)
    {
        const MKValue *value = mk_list_at(action->args, i);
        if (i > 0 && !mk_executor_append_text(message, " "))
            goto Failed;
        if (!mk_executor_append_quoted(
                message, value->as.string.data,
                value->as.string.len
            ))
            goto Failed;
    }

    if (action->cwd.len > 0 &&
        (!mk_executor_append_text(message, "；工作目录=") ||
         !mk_executor_append_quoted(
             message, action->cwd.data, action->cwd.len
         )))
        goto Failed;

    if (process_result && process_result->signal != 0)
    {
        if (!mk_executor_append_text(message, "；信号=") ||
            !mk_executor_append_integer(
                message, (CCINT64)process_result->signal
            ))
            goto Failed;
    }
    else if (process_result && process_result->exited)
    {
        if (!mk_executor_append_text(message, "；退出码=") ||
            !mk_executor_append_integer(
                message, (CCINT64)process_result->exit_code
            ))
            goto Failed;
    }
    if (reason && *reason)
    {
        if (!mk_executor_append_text(message, "；原因=") ||
            !mk_executor_append_text(message, reason))
            goto Failed;
    }
    if (os_error != 0)
    {
        if (!mk_executor_append_text(message, "；系统错误码=") ||
            !mk_executor_append_integer(
                message, (CCINT64)os_error
            ))
            goto Failed;
    }
    return CCTRUE;

Failed:
    mk_string_clear(message);
    return CCFALSE;
}

static const char *mk_executor_set_process_message(
    MKExecutor *executor,
    const MKAction *action,
    const char *headline,
    const MKProcessResult *process_result,
    const char *reason,
    CCUINT32 os_error
)
{
    if (mk_executor_build_process_message(
            executor, action, headline, process_result,
            reason, os_error
        ))
        return executor->message.data;
    return headline;
}

static CCBOOL mk_executor_file_action(const MKAction *action)
{
    CCBOOL ok = CCFALSE;
    char *from = NULL;
    char *to = NULL;
    char *path = NULL;
    switch (action->kind)
    {
    case MK_ACTION_COPY:
    case MK_ACTION_MOVE:
        from = mk_executor_local_path(action->from.data);
        to = mk_executor_local_path(action->to.data);
        if (from && to)
            ok = (action->kind == MK_ACTION_MOVE
                ? cchost_move(from, to)
                : cchost_copy(from, to)) == CC_HOST_OK
                ? CCTRUE : CCFALSE;
        break;

    case MK_ACTION_REMOVE:
        path = mk_executor_local_path(action->path.data);
        if (path)
            ok = cchost_remove(path) == CC_HOST_OK
                ? CCTRUE : CCFALSE;
        break;

    case MK_ACTION_MKDIR:
        path = mk_executor_local_path(action->path.data);
        if (path)
            ok = cchost_mkdirs(path) == CC_HOST_OK
                ? CCTRUE : CCFALSE;
        break;

    default:
        break;
    }
    if (from)
        ccalloc(from, 0, NULL);
    if (to)
        ccalloc(to, 0, NULL);
    if (path)
        ccalloc(path, 0, NULL);
    return ok;
}

static CCBOOL mk_executor_exec(
    MKExecutor *executor, const MKAction *action,
    MKExecutorResult *result
)
{
    CCUINT32 argc = mk_executor_list_count(action->args);
    CCUINT32 envc = mk_executor_list_count(action->env);
    char **argv = mk_executor_list_strings(action->args);
    char **envp = mk_executor_list_strings(action->env);
    if ((argc > 0 && !argv) || (envc > 0 && !envp))
    {
        if (argv)
            ccalloc(argv, 0, NULL);
        if (envp)
            ccalloc(envp, 0, NULL);
        result->success = CCFALSE;
        MKProcessResult no_result;
        memset(&no_result, 0, sizeof(no_result));
        result->message = mk_executor_set_process_message(
            executor, action, "进程参数准备失败", &no_result,
            "参数内存分配失败", 0
        );
        return CCFALSE;
    }

    MKProcessSpec spec;
    memset(&spec, 0, sizeof(spec));
    spec.program = action->program.data;
    spec.argv = (const char *const *)argv;
    spec.envp = envc > 0 ? (const char *const *)envp : NULL;
    spec.working_dir = action->cwd.len ? action->cwd.data : NULL;
    spec.capture_limit = executor->policy.max_output_capture;
    MKProcess *process = mk_process_create(&spec);
    MKProcessResult process_result;
    memset(&process_result, 0, sizeof(process_result));
    CCBOOL ok = CCFALSE;
    CCBOOL start_ok = CCFALSE;
    if (process)
        start_ok = mk_process_start(process);
    if (!process)
    {
        result->success = CCFALSE;
        result->message = mk_executor_set_process_message(
            executor, action, "进程创建失败", &process_result,
            "进程对象内存分配失败", 0
        );
    }
    else if (!start_ok)
    {
        CCUINT32 os_error = 0;
        const char *reason = mk_process_get_error(
            process, &os_error
        );
        result->success = CCFALSE;
        result->message = mk_executor_set_process_message(
            executor, action, "进程启动失败", &process_result,
            reason ? reason : "进程启动失败", os_error
        );
    }
    else
    {
        ok = mk_process_wait(process, &process_result);
    }

    if (process && start_ok)
    {
        if (process_result.output.len > 0 &&
            !mk_string_set(
                &result->output, process_result.output.data,
                process_result.output.len
            ))
        {
            result->success = CCFALSE;
            result->message = mk_executor_set_process_message(
                executor, action, "输出缓存失败", &process_result,
                "输出结果内存分配失败", 0
            );
        }
        else if (!ok)
        {
            const char *headline = process_result.exited
                ? "进程执行失败" : "进程等待失败";
            result->success = CCFALSE;
            result->message = mk_executor_set_process_message(
                executor, action, headline,
                &process_result,
                process_result.error
                    ? process_result.error : "等待子进程或输出失败",
                process_result.os_error
            );
        }
        else if (process_result.capture_failed)
        {
            result->success = CCFALSE;
            result->message = mk_executor_set_process_message(
                executor, action, "输出捕获失败",
                &process_result,
                process_result.error
                    ? process_result.error : "输出捕获超过限制",
                process_result.os_error
            );
        }
        else if (process_result.signal != 0)
        {
            result->success = CCFALSE;
            result->message = mk_executor_set_process_message(
                executor, action, "进程被信号终止",
                &process_result,
                process_result.error
                    ? process_result.error : "进程被信号终止",
                process_result.os_error
            );
        }
        else if (process_result.exit_code != 0)
        {
            result->success = CCFALSE;
            result->message = mk_executor_set_process_message(
                executor, action, "进程退出码非零",
                &process_result,
                process_result.error
                    ? process_result.error : "退出码非零",
                process_result.os_error
            );
        }
        else
        {
            result->success = CCTRUE;
        }
        if (process_result.exited)
            result->exit_code = process_result.exit_code;
    }
    mk_process_result_clear(&process_result);
    if (process)
        mk_process_destroy(process);
    if (argv)
        ccalloc(argv, 0, NULL);
    if (envp)
        ccalloc(envp, 0, NULL);
    return result->success;
}

CCBOOL mk_executor_run_actions(
    MKExecutor *executor, const MKAction *actions,
    CCUINT32 count, MKExecutorResult *result
)
{
    if (!executor || (!actions && count > 0) || !result)
        return CCFALSE;
    memset(result, 0, sizeof(*result));
    result->success = CCTRUE;
    for (CCUINT32 i = 0; i < count; i++)
    {
        if (actions[i].kind == MK_ACTION_EXEC)
        {
            if (!mk_executor_exec(executor, &actions[i], result))
                return CCFALSE;
        }
        else if (!mk_executor_file_action(&actions[i]))
        {
            result->success = CCFALSE;
            result->message = "文件动作失败";
            return CCFALSE;
        }
    }
    return CCTRUE;
}

MKExecutor *mk_executor_create(
    const MKExecutionPolicy *policy,
    MKDiagnostic *diagnostic
)
{
    MKExecutor *executor = ccalloc(
        NULL, sizeof(MKExecutor), MK_EXECUTOR_COMMENT
    );
    if (!executor)
        return NULL;
    if (policy)
        executor->policy = *policy;
    else
        mk_execution_policy_init(&executor->policy);
    executor->diagnostic = diagnostic;
    mk_string_init(&executor->message);
    return executor;
}

void mk_executor_destroy(MKExecutor *executor)
{
    if (executor)
    {
        mk_string_clear(&executor->message);
        ccalloc(executor, 0, NULL);
    }
}

void mk_executor_result_clear(MKExecutorResult *result)
{
    if (!result)
        return;
    mk_string_clear(&result->output);
    memset(result, 0, sizeof(*result));
}
