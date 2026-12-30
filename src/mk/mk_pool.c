/*
 * @Author: Renascent Adore lizaterop@gmail.com
 * @Date: 2026-12
 * @LastEditors: Renascent Adore lizaterop@gmail.com
 * @LastEditTime: 2026-12
 * @Description: MK 函数级线程池任务队列与输出缓冲
 * Copyright (c) 2026 by lizaterop@gmail.com, All Rights Reserved.
 */

#include "mk_pool.h"
#include "ccmake_console.h"
#include "mk_diagnostic.h"
#include "mk_safe.h"

#include <ccalloc.h>
#include <cc_dyn.h>
#include <ccthread.h>
#include <color_print.h>

#include <string.h>

#ifdef CC_WINDOWS
#include <windows.h>
#else
#include <unistd.h>
#endif

#define MK_POOL_COMMENT CC_DBG_REL_TAG(".mk 线程池", NULL)

typedef struct mk_pool_task {
    MKSemanticModule *owner_module;
    const MKRuntime *target_runtime_template;
    const MKFunctionInfo *function;
    MKValue *args;
    CCUINT32 argc;
    MKPoolOutput output;
    MKDiagnostic diagnostic;
    CCBOOL success;
} MKPoolTask;

typedef struct mk_pool_output_sink {
    MKPoolOutput *active;
} MKPoolOutputSink;

typedef struct mk_pool_run_state {
    MKPool *pool;
    CCLock lock;
    CCUINT32 next_index;
} MKPoolRunState;

typedef struct mk_pool_worker {
    MKPoolRunState *run;
    void *context;
    MKPoolOutputSink sink;
} MKPoolWorker;

struct mk_pool {
    CCDyn tasks; /* MKPoolTask[] */
    MKPoolRunHooks hooks;
};

static void pool_task_clear(MKPoolTask *task)
{
    if (!task)
        return;
    if (task->args)
    {
        for (CCUINT32 i = 0; i < task->argc; i++)
            mk_value_clear(&task->args[i]);
        ccalloc(task->args, 0, NULL);
    }
    MKPoolOutputSegment *segments =
        (MKPoolOutputSegment *)task->output.segments.array;
    CCUINT32 segment_count = task->output.segments.size /
        (CCUINT32)sizeof(MKPoolOutputSegment);
    for (CCUINT32 i = 0; i < segment_count; i++)
        mk_string_clear(&segments[i].text);
    if (task->output.segments.array)
        ccalloc(task->output.segments.array, 0, NULL);
    mk_diagnostic_clear(&task->diagnostic);
    memset(task, 0, sizeof(*task));
}

static CCBOOL pool_output_append(
    void *user, const char *text,
    const char *color, CCBOOL is_utf8
)
{
    MKPoolOutputSink *sink = (MKPoolOutputSink *)user;
    if (!sink || !sink->active || !text)
        return CCFALSE;

    size_t length = strlen(text);
    if (length > (size_t)0xFFFFFFFFu)
        return CCFALSE;

    MKPoolOutputSegment segment;
    memset(&segment, 0, sizeof(segment));
    segment.is_utf8 = is_utf8;
    segment.color = color;
    mk_string_init(&segment.text);
    if (!mk_string_set(
            &segment.text, text, (CCUINT32)length
        ))
        return CCFALSE;
    if (!mk_dyn_push(
            &sink->active->segments,
            (CCUINT32)sizeof(MKPoolOutputSegment),
            (CCINT32)sizeof(MKPoolOutputSegment),
            &segment
        ))
    {
        mk_string_clear(&segment.text);
        return CCFALSE;
    }
    return CCTRUE;
}

static void pool_flush_task(const MKPoolTask *task)
{
    const MKPoolOutputSegment *segments =
        (const MKPoolOutputSegment *)task->output.segments.array;
    CCUINT32 count = task->output.segments.size /
        (CCUINT32)sizeof(MKPoolOutputSegment);
    for (CCUINT32 i = 0; i < count; i++)
    {
        const char *text = segments[i].text.data
            ? segments[i].text.data : "";
        if (segments[i].is_utf8)
        {
            if (segments[i].color)
                ccmake_write_utf8_color(
                    text, segments[i].color
                );
            else
                ccmake_write_utf8(text);
        }
        else
        {
            color_print("%s", text);
        }
    }
    if (mk_diagnostic_has(&task->diagnostic))
        mk_diagnostic_print(&task->diagnostic, "构建");
}

static CCUINT32 pool_cpu_count(void)
{
#ifdef CC_WINDOWS
    SYSTEM_INFO info;
    memset(&info, 0, sizeof(info));
    GetSystemInfo(&info);
    return info.dwNumberOfProcessors > 0
        ? (CCUINT32)info.dwNumberOfProcessors : 1u;
#else
    long count = sysconf(_SC_NPROCESSORS_ONLN);
    if (count <= 0)
        return 1u;
    if ((CCUINT64)count > (CCUINT64)0xFFFFFFFFu)
        return 0xFFFFFFFFu;
    return (CCUINT32)count;
#endif
}

static void pool_worker_entry(void *data, CCThread id_this)
{
    CC_UNUSED(id_this);
    MKPoolWorker *worker = (MKPoolWorker *)data;
    if (!worker || !worker->run || !worker->run->pool ||
        !worker->run->lock)
        return;

    MKPoolRunState *run = worker->run;
    const MKPoolRunHooks *hooks = &run->pool->hooks;
    MKPoolTask *tasks = (MKPoolTask *)run->pool->tasks.array;
    CCUINT32 task_count = run->pool->tasks.size /
        (CCUINT32)sizeof(MKPoolTask);

    for (;;)
    {
        cc_lock(run->lock);
        CCUINT32 index = run->next_index;
        if (index < task_count)
            run->next_index++;
        cc_unlock(run->lock);
        if (index >= task_count)
            break;

        MKPoolTask *task = &tasks[index];
        MKPoolTaskView view;
        memset(&view, 0, sizeof(view));
        view.owner_module = task->owner_module;
        view.target_runtime_template =
            task->target_runtime_template;
        view.function = task->function;
        view.args = task->args;
        view.argc = task->argc;

        worker->sink.active = &task->output;
        task->success = hooks->execute(worker->context, &view);
        worker->sink.active = NULL;

        if (!task->success)
        {
            const MKDiagnostic *diagnostic =
                hooks->get_diagnostic(worker->context);
            if (diagnostic && mk_diagnostic_has(diagnostic))
            {
                (void)mk_diagnostic_set(
                    &task->diagnostic, diagnostic->level,
                    diagnostic->file, diagnostic->line,
                    diagnostic->col, "%s", diagnostic->message
                );
            }
        }
    }
}

static void pool_run_cleanup(
    MKPool *pool, MKPoolWorker *workers, CCUINT32 worker_count,
    CCThread *threads, CCLock lock, void *run_context
)
{
    if (threads)
        ccalloc(threads, 0, NULL);
    if (workers)
    {
        for (CCUINT32 i = 0; i < worker_count; i++)
        {
            if (workers[i].context && pool->hooks.destroy_worker)
                pool->hooks.destroy_worker(workers[i].context);
        }
        ccalloc(workers, 0, NULL);
    }
    if (lock)
        (void)cc_destroy_lock(lock);
    if (run_context && pool->hooks.end)
        pool->hooks.end(pool->hooks.user, run_context);
    mk_pool_clear(pool);
}

MKPool *mk_pool_create(void)
{
    MKPool *pool = ccalloc(
        NULL, sizeof(MKPool), MK_POOL_COMMENT
    );
    if (!pool)
        return NULL;
    memset(pool, 0, sizeof(*pool));
    return pool;
}

void mk_pool_destroy(MKPool *pool)
{
    if (!pool)
        return;
    mk_pool_clear(pool);
    ccalloc(pool, 0, NULL);
}

void mk_pool_set_hooks(
    MKPool *pool, const MKPoolRunHooks *hooks
)
{
    if (!pool)
        return;
    if (hooks)
        pool->hooks = *hooks;
    else
        memset(&pool->hooks, 0, sizeof(pool->hooks));
}

CCBOOL mk_pool_add(
    MKPool *pool,
    MKSemanticModule *owner_module,
    const MKRuntime *target_runtime_template,
    const MKFunctionInfo *function,
    const MKValue *args, CCUINT32 argc
)
{
    if (!pool || !owner_module || !function ||
        (argc > 0 && !args))
        return CCFALSE;

    MKPoolTask task;
    memset(&task, 0, sizeof(task));
    mk_diagnostic_init(&task.diagnostic);
    task.owner_module = owner_module;
    task.target_runtime_template = target_runtime_template;
    task.function = function;
    task.argc = argc;

    if (argc > 0)
    {
        task.args = ccalloc(
            NULL, (CCUINT64)argc * sizeof(*task.args),
            MK_POOL_COMMENT
        );
        if (!task.args)
            goto FailedtoAllocArgs;
        for (CCUINT32 i = 0; i < argc; i++)
            mk_value_init(&task.args[i]);
        for (CCUINT32 i = 0; i < argc; i++)
        {
            if (!mk_value_copy(&task.args[i], &args[i]))
                goto FailedtoCopyArgs;
        }
    }

    if (!mk_dyn_push(
            &pool->tasks, (CCUINT32)sizeof(MKPoolTask),
            (CCINT32)sizeof(MKPoolTask), &task
        ))
        goto FailedtoPushTask;
    return CCTRUE;

FailedtoPushTask:
FailedtoCopyArgs:
    pool_task_clear(&task);
FailedtoAllocArgs:
    return CCFALSE;
}

void mk_pool_clear(MKPool *pool)
{
    if (!pool)
        return;
    MKPoolTask *tasks = (MKPoolTask *)pool->tasks.array;
    CCUINT32 count = pool->tasks.size /
        (CCUINT32)sizeof(MKPoolTask);
    for (CCUINT32 i = 0; i < count; i++)
        pool_task_clear(&tasks[i]);
    if (pool->tasks.array)
        ccalloc(pool->tasks.array, 0, NULL);
    memset(&pool->tasks, 0, sizeof(pool->tasks));
}

CCBOOL mk_pool_run(MKPool *pool, MKValue *out)
{
    if (!pool || !out)
        return CCFALSE;

    CCUINT32 task_count = pool->tasks.size /
        (CCUINT32)sizeof(MKPoolTask);
    if (task_count == 0)
    {
        if (!mk_value_set_list(out, MK_VALUE_BOOL))
            return CCFALSE;
        mk_pool_clear(pool);
        return CCTRUE;
    }

    MKPoolWorker *workers = NULL;
    CCThread *threads = NULL;
    void *run_context = NULL;
    CCLock lock = NULL;
    MKPoolRunState run;
    memset(&run, 0, sizeof(run));
    run.pool = pool;

    CCUINT32 cpu_count = pool_cpu_count();
    CCUINT32 worker_count = cpu_count < task_count
        ? cpu_count : task_count;
    if (worker_count == 0)
        worker_count = 1;

    const MKPoolRunHooks *hooks = &pool->hooks;
    if (!hooks->begin || !hooks->create_worker || !hooks->execute ||
        !hooks->get_diagnostic || !hooks->destroy_worker ||
        !hooks->end)
        goto FailedtoCheckHooks;

    run_context = hooks->begin(
        hooks->user, pool, worker_count
    );
    if (!run_context)
        goto FailedtoBeginRun;

    lock = cc_create_lock();
    if (!lock)
        goto FailedtoCreateLock;
    run.lock = lock;

    workers = ccalloc(
        NULL, (CCUINT64)worker_count * sizeof(*workers),
        MK_POOL_COMMENT
    );
    if (!workers)
        goto FailedtoAllocWorkers;
    memset(
        workers, 0,
        (size_t)worker_count * sizeof(*workers)
    );
    for (CCUINT32 i = 0; i < worker_count; i++)
    {
        workers[i].run = &run;
        workers[i].context = hooks->create_worker(
            run_context, pool, i,
            pool_output_append, &workers[i].sink
        );
        if (!workers[i].context)
            goto FailedtoCreateWorker;
    }

    if (task_count == 1)
    {
        pool_worker_entry(&workers[0], 0);
    }
    else
    {
        threads = ccalloc(
            NULL, (CCUINT64)worker_count * sizeof(*threads),
            MK_POOL_COMMENT
        );
        if (!threads)
            goto FailedtoAllocThreads;
        memset(
            threads, 0,
            (size_t)worker_count * sizeof(*threads)
        );
        for (CCUINT32 i = 0; i < worker_count; i++)
            threads[i] = cc_thread_create(
                pool_worker_entry, &workers[i]
            );
        for (CCUINT32 i = 0; i < worker_count; i++)
        {
            if (threads[i] != 0)
                cc_thread_wait(threads[i], 0);
        }
        for (CCUINT32 i = 0; i < worker_count; i++)
        {
            if (threads[i] == 0)
                pool_worker_entry(&workers[i], 0);
        }
    }

    if (!mk_value_set_list(out, MK_VALUE_BOOL))
        goto FailedtoBuildResult;
    MKPoolTask *tasks = (MKPoolTask *)pool->tasks.array;
    for (CCUINT32 i = 0; i < task_count; i++)
    {
        pool_flush_task(&tasks[i]);
        MKValue result;
        mk_value_init(&result);
        if (!mk_value_set_bool(&result, tasks[i].success) ||
            !mk_list_append(out->as.list, &result))
        {
            mk_value_clear(&result);
            goto FailedtoAppendResult;
        }
        mk_value_clear(&result);
    }

    pool_run_cleanup(
        pool, workers, worker_count, threads,
        lock, run_context
    );
    return CCTRUE;

FailedtoAppendResult:
    mk_value_clear(out);
FailedtoBuildResult:
FailedtoAllocThreads:
FailedtoCreateWorker:
FailedtoAllocWorkers:
FailedtoCreateLock:
    pool_run_cleanup(
        pool, workers, worker_count, threads,
        lock, run_context
    );
    return CCFALSE;

FailedtoBeginRun:
FailedtoCheckHooks:
    mk_pool_clear(pool);
    return CCFALSE;
}
