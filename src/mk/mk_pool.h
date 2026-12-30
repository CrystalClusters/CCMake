/*
 * @Author: Renascent Adore lizaterop@gmail.com
 * @Date: 2026-12
 * @LastEditors: Renascent Adore lizaterop@gmail.com
 * @LastEditTime: 2026-12
 * @Description: MK 函数级线程池任务队列与输出缓冲
 * Copyright (c) 2026 by lizaterop@gmail.com, All Rights Reserved.
 */

#ifndef _INCLUDE_MK_POOL_H_
#define _INCLUDE_MK_POOL_H_

#include "mk_runtime.h"

typedef struct mk_pool MKPool;

typedef struct mk_pool_output_segment {
    CCBOOL is_utf8;
    const char *color;
    MKString text;
} MKPoolOutputSegment;

typedef struct mk_pool_output {
    CCDyn segments; /* MKPoolOutputSegment[] */
} MKPoolOutput;

typedef struct mk_pool_task_view {
    MKSemanticModule *owner_module;
    const MKRuntime *target_runtime_template;
    const MKFunctionInfo *function;
    const MKValue *args;
    CCUINT32 argc;
} MKPoolTaskView;

typedef struct mk_pool_run_hooks {
    void *user;
    void *(*begin)(
        void *user, MKPool *pool, CCUINT32 worker_count
    );
    void *(*create_worker)(
        void *run_context, MKPool *pool, CCUINT32 worker_index,
        MKRuntimeOutputFn output_fn, void *output_user
    );
    CCBOOL (*execute)(
        void *worker_context, const MKPoolTaskView *task
    );
    const MKDiagnostic *(*get_diagnostic)(void *worker_context);
    void (*destroy_worker)(void *worker_context);
    void (*end)(void *user, void *run_context);
} MKPoolRunHooks;

MKPool *mk_pool_create(void);
void mk_pool_destroy(MKPool *pool);
void mk_pool_set_hooks(MKPool *pool, const MKPoolRunHooks *hooks);
CCBOOL mk_pool_add(
    MKPool *pool,
    MKSemanticModule *owner_module,
    const MKRuntime *target_runtime_template,
    const MKFunctionInfo *function,
    const MKValue *args, CCUINT32 argc
);
void mk_pool_clear(MKPool *pool);
CCBOOL mk_pool_run(MKPool *pool, MKValue *out);

#endif
