/*
 * @Author: Renascent Adore lizaterop@gmail.com
 * @Date: 2026-11
 * @LastEditors: Renascent Adore lizaterop@gmail.com
 * @LastEditTime: 2026-11
 * @Description: MK 进程抽象
 * Copyright (c) 2026 by lizaterop@gmail.com, All Rights Reserved.
 */

#ifndef _POSIX_C_SOURCE
#define _POSIX_C_SOURCE 200809L
#endif

#include "mk_process.h"
#include "mk_safe.h"
#include "mk_value.h"

#include <ccalloc.h>
#include <cc_dyn.h>

#include <string.h>

#define MK_PROCESS_COMMENT CC_DBG_REL_TAG(".mk 进程", NULL)

struct mk_process {
#ifdef CC_WINDOWS
    void *process_handle;
    void *read_handle;
    void *job_handle;
#else
    int pid;
    int read_fd;
    int error_fd;
#endif
    CCBOOL started;
    CCBOOL waited;
    CCUINT32 os_error;
    const char *error;
    MKProcessSpec spec;
};

typedef struct mk_process_buffer {
    char *data;
    CCUINT32 len;
    CCUINT32 cap;
    CCBOOL failed;
} MKProcessBuffer;

static void mk_process_set_error(
    MKProcess *process, const char *error, CCUINT32 os_error
)
{
    process->error = error;
    process->os_error = os_error;
}

static void mk_process_buffer_clear(MKProcessBuffer *buffer)
{
    if (buffer->data)
        ccalloc(buffer->data, 0, NULL);
    memset(buffer, 0, sizeof(*buffer));
}

static void mk_process_buffer_append(
    MKProcessBuffer *buffer,
    const char *data,
    CCUINT32 len,
    CCUINT64 capture_limit,
    CCBOOL *capture_failed
)
{
    if (buffer->failed || len == 0)
        return;

    CCUINT32 keep = len;
    if (capture_limit != 0)
    {
        if ((CCUINT64)buffer->len >= capture_limit)
        {
            *capture_failed = CCTRUE;
            return;
        }
        CCUINT64 remain = capture_limit - (CCUINT64)buffer->len;
        if ((CCUINT64)keep > remain)
        {
            keep = (CCUINT32)remain;
            *capture_failed = CCTRUE;
        }
    }
    if (keep == 0)
        return;

    CCUINT64 required = (CCUINT64)buffer->len + (CCUINT64)keep;
    if (required > (CCUINT64)0xFFFFFFFFu)
    {
        buffer->failed = CCTRUE;
        *capture_failed = CCTRUE;
        return;
    }
    if (required > (CCUINT64)buffer->cap)
    {
        CCUINT64 cap = buffer->cap ? (CCUINT64)buffer->cap : 4096;
        while (cap < required)
        {
            if (cap > (CCUINT64)0xFFFFFFFFu / 2)
                cap = required;
            else
                cap *= 2;
        }
        char *grown = (char *)ccalloc(
            buffer->data, cap + 1, MK_PROCESS_COMMENT
        );
        if (!grown)
        {
            buffer->failed = CCTRUE;
            *capture_failed = CCTRUE;
            return;
        }
        buffer->data = grown;
        buffer->cap = (CCUINT32)cap;
    }

    memcpy(buffer->data + buffer->len, data, keep);
    buffer->len += keep;
    buffer->data[buffer->len] = '\0';
}

static void mk_process_buffer_move(
    MKProcessBuffer *buffer, MKString *output
)
{
    if (buffer->len > 0)
    {
        output->data = buffer->data;
        output->len = buffer->len;
        buffer->data = NULL;
        buffer->len = 0;
        buffer->cap = 0;
    }
    else if (buffer->data)
    {
        ccalloc(buffer->data, 0, NULL);
        buffer->data = NULL;
    }
}

MKProcess *mk_process_create(const MKProcessSpec *spec)
{
    if (!spec || !spec->program)
        return NULL;
    MKProcess *process = ccalloc(
        NULL, sizeof(MKProcess), MK_PROCESS_COMMENT
    );
    if (!process)
        return NULL;
    memset(process, 0, sizeof(*process));
    process->spec = *spec;
#ifndef CC_WINDOWS
    process->read_fd = -1;
    process->error_fd = -1;
#endif
    return process;
}

const char *mk_process_get_error(
    const MKProcess *process, CCUINT32 *os_error
)
{
    if (!process)
    {
        if (os_error)
            *os_error = 0;
        return NULL;
    }
    if (os_error)
        *os_error = process->os_error;
    return process->error;
}

#ifdef CC_WINDOWS

#include <ccthread.h>
#include <windows.h>

typedef struct mk_process_reader {
    HANDLE handle;
    CCUINT64 capture_limit;
    MKProcessBuffer buffer;
    CCBOOL capture_failed;
    CCBOOL io_failed;
    CCUINT32 os_error;
    const char *error;
} MKProcessReader;

static CCBOOL mk_process_quote(
    MKString *command, const char *text
)
{
    CCBOOL need = (text[0] == '\0');
    for (const char *p = text; *p; p++)
    {
        if (*p == ' ' || *p == '\t' || *p == '"')
            need = CCTRUE;
    }
    if (!need)
    {
        return mk_string_append(
            command, text, (CCUINT32)strlen(text)
        );
    }
    if (!mk_string_append(command, "\"", 1))
        return CCFALSE;
    CCUINT32 backslashes = 0;
    for (const char *p = text; *p; p++)
    {
        if (*p == '\\')
        {
            backslashes++;
            continue;
        }
        if (*p == '"')
        {
            for (CCUINT32 i = 0; i < backslashes * 2 + 1; i++)
            {
                if (!mk_string_append(command, "\\", 1))
                    return CCFALSE;
            }
            if (!mk_string_append(command, "\"", 1))
                return CCFALSE;
        }
        else
        {
            for (CCUINT32 i = 0; i < backslashes; i++)
            {
                if (!mk_string_append(command, "\\", 1))
                    return CCFALSE;
            }
            if (!mk_string_append(command, p, 1))
                return CCFALSE;
        }
        backslashes = 0;
    }
    for (CCUINT32 i = 0; i < backslashes * 2; i++)
    {
        if (!mk_string_append(command, "\\", 1))
            return CCFALSE;
    }
    return mk_string_append(command, "\"", 1);
}

static CCBOOL mk_process_windows_env_matches(
    const char *name, CCUINT32 name_len, const char *item
)
{
    const char *eq = item ? strchr(item, '=') : NULL;
    return (eq && eq > item &&
        (CCUINT32)(eq - item) == name_len &&
        _strnicmp(name, item, name_len) == 0)
        ? CCTRUE : CCFALSE;
}

static CCBOOL mk_process_build_windows_env(
    const MKProcessSpec *spec,
    char **out_block,
    CCUINT32 *out_error
)
{
    *out_block = NULL;
    *out_error = 0;
    char *parent = GetEnvironmentStringsA();
    if (!parent)
    {
        *out_error = (CCUINT32)GetLastError();
        return CCFALSE;
    }

    CCDyn merged;
    memset(&merged, 0, sizeof(merged));
    CCBOOL ok = CCTRUE;
    for (const char *item = parent; *item;)
    {
        const char *eq = strchr(item, '=');
        CCBOOL overridden = CCFALSE;
        if (eq && eq > item)
        {
            CCUINT32 key_len = (CCUINT32)(eq - item);
            for (CCUINT32 i = 0; spec->envp && spec->envp[i]; i++)
            {
                if (mk_process_windows_env_matches(
                        item, key_len, spec->envp[i]
                    ))
                {
                    overridden = CCTRUE;
                    break;
                }
            }
        }
        CCUINT32 len = (CCUINT32)strlen(item) + 1;
        if (!overridden &&
            !mk_dyn_push(&merged, 1, (CCINT32)len, item))
        {
            ok = CCFALSE;
            break;
        }
        item += len;
    }
    FreeEnvironmentStringsA(parent);
    if (!ok)
        goto FailedtoBuildEnv;

    for (CCUINT32 i = 0; spec->envp && spec->envp[i]; i++)
    {
        const char *item = spec->envp[i];
        const char *eq = strchr(item, '=');
        if (!eq || eq == item)
            continue;
        CCUINT32 key_len = (CCUINT32)(eq - item);
        CCBOOL shadowed = CCFALSE;
        for (CCUINT32 j = i + 1; spec->envp[j]; j++)
        {
            if (mk_process_windows_env_matches(
                    item, key_len, spec->envp[j]
                ))
            {
                shadowed = CCTRUE;
                break;
            }
        }
        CCUINT32 len = (CCUINT32)strlen(item) + 1;
        if (!shadowed &&
            !mk_dyn_push(&merged, 1, (CCINT32)len, item))
            goto FailedtoBuildEnv;
    }

    char zero[2] = {'\0', '\0'};
    CCINT32 zero_len = merged.size == 0 ? 2 : 1;
    if (!mk_dyn_push(&merged, 1, zero_len, zero))
        goto FailedtoBuildEnv;
    *out_block = (char *)merged.array;
    return CCTRUE;

FailedtoBuildEnv:
    if (merged.array)
        ccalloc(merged.array, 0, NULL);
    return CCFALSE;
}

static void mk_process_reader_entry(void *data, CCThread id_this)
{
    CC_UNUSED(id_this);
    MKProcessReader *reader = (MKProcessReader *)data;
    char buffer[4096];
    for (;;)
    {
        DWORD read = 0;
        BOOL ok = ReadFile(
            reader->handle, buffer, (DWORD)sizeof(buffer),
            &read, NULL
        );
        if (!ok)
        {
            DWORD error = GetLastError();
            if (error != ERROR_BROKEN_PIPE && error != ERROR_NO_DATA)
            {
                reader->io_failed = CCTRUE;
                reader->os_error = (CCUINT32)error;
                reader->error = "读取输出失败";
            }
            break;
        }
        if (read == 0)
            break;
        mk_process_buffer_append(
            &reader->buffer, buffer, (CCUINT32)read,
            reader->capture_limit, &reader->capture_failed
        );
    }
}

CCBOOL mk_process_start(MKProcess *process)
{
    if (!process || process->started)
        return CCFALSE;
    mk_process_set_error(process, NULL, 0);

    HANDLE read_handle = NULL;
    HANDLE write_handle = NULL;
    HANDLE job = NULL;
    char *env_block = NULL;
    MKString command;
    mk_string_init(&command);
    if (!mk_process_quote(&command, process->spec.program))
    {
        mk_process_set_error(process, "命令行构建失败", 0);
        goto FailedtoCommand;
    }
    for (CCUINT32 i = 0;
         process->spec.argv && process->spec.argv[i]; i++)
    {
        if (!mk_string_append(&command, " ", 1) ||
            !mk_process_quote(&command, process->spec.argv[i]))
        {
            mk_process_set_error(process, "命令行构建失败", 0);
            goto FailedtoCommand;
        }
    }

    if (process->spec.envp)
    {
        CCUINT32 error = 0;
        if (!mk_process_build_windows_env(
                &process->spec, &env_block, &error
            ))
        {
            mk_process_set_error(
                process, "环境变量构建失败", error
            );
            goto FailedtoCommand;
        }
    }

    SECURITY_ATTRIBUTES sa;
    memset(&sa, 0, sizeof(sa));
    sa.nLength = sizeof(sa);
    sa.bInheritHandle = TRUE;
    if (!CreatePipe(&read_handle, &write_handle, &sa, 0))
    {
        mk_process_set_error(
            process, "创建管道失败", (CCUINT32)GetLastError()
        );
        goto FailedtoEnv;
    }
    if (!SetHandleInformation(
            read_handle, HANDLE_FLAG_INHERIT, 0
        ))
    {
        mk_process_set_error(
            process, "设置管道句柄失败", (CCUINT32)GetLastError()
        );
        goto FailedtoPipe;
    }

    STARTUPINFOA startup;
    PROCESS_INFORMATION info;
    memset(&startup, 0, sizeof(startup));
    memset(&info, 0, sizeof(info));
    startup.cb = sizeof(startup);
    startup.dwFlags = STARTF_USESTDHANDLES;
    startup.hStdOutput = write_handle;
    startup.hStdError = write_handle;
    startup.hStdInput = GetStdHandle(STD_INPUT_HANDLE);

    job = CreateJobObjectA(NULL, NULL);
    if (job)
    {
        JOBOBJECT_EXTENDED_LIMIT_INFORMATION limits;
        memset(&limits, 0, sizeof(limits));
        limits.BasicLimitInformation.LimitFlags =
            JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE;
        if (!SetInformationJobObject(
                job, JobObjectExtendedLimitInformation,
                &limits, sizeof(limits)
            ))
        {
            CloseHandle(job);
            job = NULL;
        }
    }

    BOOL ok = CreateProcessA(
        NULL, command.data, NULL, NULL, TRUE,
        CREATE_NO_WINDOW | CREATE_SUSPENDED, env_block,
        process->spec.working_dir, &startup, &info
    );
    if (!ok)
    {
        mk_process_set_error(
            process, "进程创建失败", (CCUINT32)GetLastError()
        );
        goto FailedtoCreateProcess;
    }
    if (job && !AssignProcessToJobObject(job, info.hProcess))
    {
        mk_process_set_error(
            process, "进程加入作业失败", (CCUINT32)GetLastError()
        );
        TerminateProcess(info.hProcess, 1);
        CloseHandle(info.hThread);
        CloseHandle(info.hProcess);
        goto FailedtoCreateProcess;
    }
    if (ResumeThread(info.hThread) == (DWORD)-1)
    {
        mk_process_set_error(
            process, "恢复进程执行失败", (CCUINT32)GetLastError()
        );
        if (job)
            TerminateJobObject(job, 1);
        else
            TerminateProcess(info.hProcess, 1);
        CloseHandle(info.hThread);
        CloseHandle(info.hProcess);
        goto FailedtoCreateProcess;
    }

    CloseHandle(write_handle);
    CloseHandle(info.hThread);
    if (env_block)
        ccalloc(env_block, 0, NULL);
    mk_string_clear(&command);
    process->process_handle = info.hProcess;
    process->read_handle = read_handle;
    process->job_handle = job;
    process->started = CCTRUE;
    return CCTRUE;

FailedtoCreateProcess:
    if (job)
        CloseHandle(job);
FailedtoPipe:
    CloseHandle(write_handle);
    CloseHandle(read_handle);
FailedtoEnv:
    if (env_block)
        ccalloc(env_block, 0, NULL);
FailedtoCommand:
    mk_string_clear(&command);
    return CCFALSE;
}

CCBOOL mk_process_wait(MKProcess *process, MKProcessResult *out)
{
    if (!process || !process->started || !out || process->waited)
        return CCFALSE;
    memset(out, 0, sizeof(*out));
    mk_string_init(&out->output);
    out->started = CCTRUE;
    mk_process_set_error(process, NULL, 0);

    MKProcessReader reader;
    memset(&reader, 0, sizeof(reader));
    reader.handle = (HANDLE)process->read_handle;
    reader.capture_limit = process->spec.capture_limit;
    const char *error = NULL;
    CCUINT32 os_error = 0;

    CCThread thread = cc_thread_create(
        mk_process_reader_entry, &reader
    );
    if (!thread)
    {
        error = "输出读取线程创建失败";
        if (process->job_handle)
            TerminateJobObject((HANDLE)process->job_handle, 0);
        else
            TerminateProcess((HANDLE)process->process_handle, 1);
        WaitForSingleObject(
            (HANDLE)process->process_handle, 1000
        );
    }
    else
    {
        DWORD wait_result = WaitForSingleObject(
            (HANDLE)process->process_handle, INFINITE
        );
        DWORD code = 0;
        if (wait_result == WAIT_FAILED)
        {
            error = "等待进程失败";
            os_error = (CCUINT32)GetLastError();
            if (process->job_handle)
                TerminateJobObject(
                    (HANDLE)process->job_handle, 0
                );
            else
                TerminateProcess(
                    (HANDLE)process->process_handle, 1
                );
        }
        else if (wait_result != WAIT_OBJECT_0)
        {
            error = "等待进程失败";
            if (process->job_handle)
                TerminateJobObject(
                    (HANDLE)process->job_handle, 0
                );
            else
                TerminateProcess(
                    (HANDLE)process->process_handle, 1
                );
        }
        else if (!GetExitCodeProcess(
                     (HANDLE)process->process_handle, &code
                 ))
        {
            error = "获取退出码失败";
            os_error = (CCUINT32)GetLastError();
        }
        else
        {
            out->exited = CCTRUE;
            out->exit_code = (CCINT32)code;
        }
        if (process->job_handle)
        {
            TerminateJobObject(
                (HANDLE)process->job_handle, 0
            );
        }
        cc_thread_wait(thread, 0);
    }

    if (!error && reader.io_failed)
    {
        error = reader.error;
        os_error = reader.os_error;
    }
    if (!error && reader.buffer.failed)
        error = "输出缓冲分配失败";

    mk_process_buffer_move(&reader.buffer, &out->output);
    mk_process_buffer_clear(&reader.buffer);
    out->capture_failed = reader.capture_failed;
    out->error = error;
    out->os_error = os_error;
    mk_process_set_error(process, error, os_error);

    CloseHandle((HANDLE)process->read_handle);
    CloseHandle((HANDLE)process->process_handle);
    if (process->job_handle)
        CloseHandle((HANDLE)process->job_handle);
    process->read_handle = NULL;
    process->process_handle = NULL;
    process->job_handle = NULL;
    process->waited = CCTRUE;
    return (error == NULL) ? CCTRUE : CCFALSE;
}

void mk_process_terminate(MKProcess *process)
{
    if (!process || !process->started || process->waited)
        return;
    if (process->job_handle)
        TerminateJobObject((HANDLE)process->job_handle, 1);
    else
        TerminateProcess((HANDLE)process->process_handle, 1);
}

void mk_process_destroy(MKProcess *process)
{
    if (!process)
        return;
    if (!process->waited && process->started)
    {
        if (process->job_handle)
            TerminateJobObject((HANDLE)process->job_handle, 1);
        else
            TerminateProcess((HANDLE)process->process_handle, 1);
        WaitForSingleObject(
            (HANDLE)process->process_handle, 1000
        );
        CloseHandle((HANDLE)process->process_handle);
        if (process->job_handle)
            CloseHandle((HANDLE)process->job_handle);
        CloseHandle((HANDLE)process->read_handle);
    }
    ccalloc(process, 0, NULL);
}

#else

#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <signal.h>
#include <stdlib.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <unistd.h>

#ifdef CC_LINUX
/* glibc 需要 _GNU_SOURCE，这里直接声明以免改动本文件的特性宏。
 * 新版 glibc 的 environ 同样仅在 _GNU_SOURCE 下由 <unistd.h> 暴露。 */
extern char **environ;
extern int execvpe(
    const char *file, char *const argv[], char *const envp[]
);
#endif

typedef enum mk_process_child_stage {
    MK_PROCESS_CHILD_REDIRECT = 1,
    MK_PROCESS_CHILD_CHDIR,
    MK_PROCESS_CHILD_EXEC
} MKProcessChildStage;

typedef struct mk_process_child_error {
    CCINT32 stage;
    CCINT32 os_error;
} MKProcessChildError;

static CCBOOL mk_process_cloexec(int fd, CCUINT32 *os_error)
{
    int flags = fcntl(fd, F_GETFD);
    if (flags < 0 || fcntl(fd, F_SETFD, flags | FD_CLOEXEC) < 0)
    {
        *os_error = (CCUINT32)errno;
        return CCFALSE;
    }
    return CCTRUE;
}

static CCBOOL mk_process_nonblock(int fd, CCUINT32 *os_error)
{
    int flags = fcntl(fd, F_GETFL);
    if (flags < 0 || fcntl(fd, F_SETFL, flags | O_NONBLOCK) < 0)
    {
        *os_error = (CCUINT32)errno;
        return CCFALSE;
    }
    return CCTRUE;
}

static void mk_process_child_fail(
    int error_fd, CCINT32 stage, CCINT32 os_error
)
{
    MKProcessChildError failure;
    failure.stage = stage;
    failure.os_error = os_error;
    ssize_t written = 0;
    do
    {
        written = write(
            error_fd, &failure, sizeof(failure)
        );
    }
    while (written < 0 && errno == EINTR);
    close(error_fd);
    _exit(127);
}

static void mk_process_record_status(
    MKProcessResult *out, int status
)
{
    if (WIFEXITED(status))
        out->exit_code = WEXITSTATUS(status);
    else if (WIFSIGNALED(status))
        out->signal = WTERMSIG(status);
}

/* 合并继承的环境与 spec 中的覆盖项；返回 NULL 表示分配失败。
 * 环境数组必须在 fork 前构建：子进程只允许调用异步信号安全函数。 */
static char **mk_process_build_env(const MKProcessSpec *spec)
{
    CCUINT32 base = 0;
    while (environ && environ[base])
        base++;
    CCUINT32 extra = 0;
    while (spec->envp && spec->envp[extra])
        extra++;

    char **envp = ccalloc(
        NULL, ((CCUINT64)base + extra + 1) * sizeof(char *),
        MK_PROCESS_COMMENT
    );
    if (!envp)
        return NULL;

    CCUINT32 count = 0;
    for (CCUINT32 i = 0; i < base; i++)
    {
        const char *item = environ[i];
        const char *eq = strchr(item, '=');
        CCBOOL overridden = CCFALSE;
        if (eq)
        {
            CCUINT32 key_len = (CCUINT32)(eq - item);
            for (CCUINT32 j = 0; j < extra; j++)
            {
                const char *cover = spec->envp[j];
                if (cover && strchr(cover, '=') &&
                    strncmp(cover, item, key_len) == 0 &&
                    cover[key_len] == '=')
                {
                    overridden = CCTRUE;
                    break;
                }
            }
        }
        if (!overridden)
            envp[count++] = (char *)item;
    }
    for (CCUINT32 j = 0; j < extra; j++)
    {
        const char *item = spec->envp[j];
        const char *eq = item ? strchr(item, '=') : NULL;
        if (!eq)
            continue;
        CCUINT32 key_len = (CCUINT32)(eq - item);
        CCBOOL shadowed = CCFALSE;
        for (CCUINT32 k = j + 1; k < extra; k++)
        {
            const char *later = spec->envp[k];
            if (later && strchr(later, '=') &&
                strncmp(later, item, key_len) == 0 &&
                later[key_len] == '=')
            {
                shadowed = CCTRUE;
                break;
            }
        }
        if (!shadowed)
            envp[count++] = (char *)item;
    }
    envp[count] = NULL;
    return envp;
}

CCBOOL mk_process_start(MKProcess *process)
{
    if (!process || process->started)
        return CCFALSE;
    mk_process_set_error(process, NULL, 0);

    CCUINT32 argc = 0;
    while (process->spec.argv && process->spec.argv[argc])
        argc++;
    char **argv = ccalloc(
        NULL, (CCUINT64)(argc + 2) * sizeof(char *),
        MK_PROCESS_COMMENT
    );
    if (!argv)
    {
        mk_process_set_error(process, "参数内存分配失败", 0);
        goto FailedtoBuildArgv;
    }
    argv[0] = (char *)process->spec.program;
    for (CCUINT32 i = 0; i < argc; i++)
        argv[i + 1] = (char *)process->spec.argv[i];
    argv[argc + 1] = NULL;

    char **envp = NULL;
    if (process->spec.envp)
    {
        envp = mk_process_build_env(&process->spec);
        if (!envp)
        {
            mk_process_set_error(
                process, "环境变量内存分配失败", 0
            );
            goto FailedtoBuildEnv;
        }
    }

    CCUINT32 os_error = 0;
    int fds[2];
    if (pipe(fds) != 0)
    {
        os_error = (CCUINT32)errno;
        mk_process_set_error(process, "创建管道失败", os_error);
        goto FailedtoCreatePipe;
    }
    if (!mk_process_cloexec(fds[0], &os_error) ||
        !mk_process_nonblock(fds[0], &os_error))
    {
        mk_process_set_error(
            process, "配置管道描述符失败", os_error
        );
        goto FailedtoPrepareReadFd;
    }

    int error_fds[2];
    if (pipe(error_fds) != 0)
    {
        os_error = (CCUINT32)errno;
        mk_process_set_error(
            process, "创建执行错误管道失败", os_error
        );
        goto FailedtoPrepareReadFd;
    }
    if (!mk_process_cloexec(error_fds[0], &os_error) ||
        !mk_process_cloexec(error_fds[1], &os_error))
    {
        mk_process_set_error(
            process, "配置执行错误管道失败", os_error
        );
        goto FailedtoConfigureErrorFd;
    }

    pid_t pid = fork();
    if (pid < 0)
    {
        os_error = (CCUINT32)errno;
        mk_process_set_error(process, "创建子进程失败", os_error);
        goto FailedtoFork;
    }
    if (pid == 0)
    {
        setpgid(0, 0);
        close(fds[0]);
        close(error_fds[0]);
        if (dup2(fds[1], STDOUT_FILENO) < 0 ||
            dup2(fds[1], STDERR_FILENO) < 0)
        {
            CCINT32 error = (CCINT32)errno;
            close(fds[1]);
            mk_process_child_fail(
                error_fds[1], MK_PROCESS_CHILD_REDIRECT, error
            );
        }
        close(fds[1]);
        if (process->spec.working_dir &&
            chdir(process->spec.working_dir) != 0)
        {
            mk_process_child_fail(
                error_fds[1], MK_PROCESS_CHILD_CHDIR,
                (CCINT32)errno
            );
        }
        if (envp)
            execvpe(process->spec.program, argv, envp);
        else
            execvp(process->spec.program, argv);
        mk_process_child_fail(
            error_fds[1], MK_PROCESS_CHILD_EXEC,
            (CCINT32)errno
        );
    }

    close(fds[1]);
    close(error_fds[1]);
    setpgid(pid, pid);
    if (envp)
        ccalloc(envp, 0, NULL);
    ccalloc(argv, 0, NULL);
    process->pid = (int)pid;
    process->read_fd = fds[0];
    process->error_fd = error_fds[0];
    process->started = CCTRUE;
    return CCTRUE;

FailedtoFork:
FailedtoConfigureErrorFd:
    close(error_fds[0]);
    close(error_fds[1]);
FailedtoPrepareReadFd:
    close(fds[0]);
    close(fds[1]);
FailedtoCreatePipe:
    if (envp)
        ccalloc(envp, 0, NULL);
FailedtoBuildEnv:
    ccalloc(argv, 0, NULL);
FailedtoBuildArgv:
    return CCFALSE;
}

CCBOOL mk_process_wait(MKProcess *process, MKProcessResult *out)
{
    if (!process || !process->started || !out || process->waited)
        return CCFALSE;
    memset(out, 0, sizeof(*out));
    mk_string_init(&out->output);
    out->started = CCTRUE;
    mk_process_set_error(process, NULL, 0);

    MKProcessBuffer buffer;
    memset(&buffer, 0, sizeof(buffer));
    CCBOOL capture_failed = CCFALSE;
    CCBOOL eof = CCFALSE;
    CCBOOL reaped = CCFALSE;
    int status = 0;
    const char *error = NULL;
    CCUINT32 os_error = 0;

    while (!(reaped && eof))
    {
        if (!reaped)
        {
            pid_t waited = 0;
            do
            {
                waited = waitpid(
                    (pid_t)process->pid, &status, WNOHANG
                );
            }
            while (waited < 0 && errno == EINTR);
            if (waited == (pid_t)process->pid)
            {
                reaped = CCTRUE;
                out->exited = CCTRUE;
                mk_process_record_status(out, status);
                kill(-(pid_t)process->pid, SIGKILL);
            }
            else if (waited < 0)
            {
                error = "等待子进程失败";
                os_error = (CCUINT32)errno;
                break;
            }
        }

        if (eof)
        {
            int polled = 0;
            do
            {
                polled = poll(NULL, 0, 20);
            }
            while (polled < 0 && errno == EINTR);
            if (polled < 0)
            {
                error = "等待输出事件失败";
                os_error = (CCUINT32)errno;
                break;
            }
            continue;
        }

        struct pollfd descriptor;
        descriptor.fd = process->read_fd;
        descriptor.events = POLLIN;
        descriptor.revents = 0;
        int polled = 0;
        do
        {
            polled = poll(&descriptor, 1, reaped ? 100 : 20);
        }
        while (polled < 0 && errno == EINTR);
        if (polled < 0)
        {
            error = "等待输出事件失败";
            os_error = (CCUINT32)errno;
            break;
        }
        if (polled == 0)
            continue;
        if (descriptor.revents & POLLNVAL)
        {
            error = "输出管道描述符无效";
            os_error = (CCUINT32)EBADF;
            break;
        }
        if (!(descriptor.revents & (POLLIN | POLLHUP | POLLERR)))
            continue;

        char chunk[4096];
        ssize_t got = 0;
        do
        {
            got = read(
                process->read_fd, chunk, sizeof(chunk)
            );
        }
        while (got < 0 && errno == EINTR);
        if (got > 0)
        {
            mk_process_buffer_append(
                &buffer, chunk, (CCUINT32)got,
                process->spec.capture_limit,
                &capture_failed
            );
        }
        else if (got == 0)
        {
            eof = CCTRUE;
        }
        else if (errno != EAGAIN && errno != EWOULDBLOCK)
        {
            error = "读取输出失败";
            os_error = (CCUINT32)errno;
            break;
        }
    }

    if (!reaped)
    {
        kill(-(pid_t)process->pid, SIGKILL);
        kill((pid_t)process->pid, SIGKILL);
        pid_t waited = 0;
        do
        {
            waited = waitpid(
                (pid_t)process->pid, &status, 0
            );
        }
        while (waited < 0 && errno == EINTR);
        if (waited == (pid_t)process->pid)
        {
            reaped = CCTRUE;
            out->exited = CCTRUE;
            mk_process_record_status(out, status);
        }
    }

    if (reaped && process->error_fd >= 0)
    {
        MKProcessChildError child_error;
        size_t got = 0;
        while (got < sizeof(child_error))
        {
            ssize_t count = read(
                process->error_fd,
                (char *)&child_error + got,
                sizeof(child_error) - got
            );
            if (count < 0 && errno == EINTR)
                continue;
            if (count <= 0)
                break;
            got += (size_t)count;
        }
        if (got == sizeof(child_error) && !error)
        {
            if (child_error.stage == MK_PROCESS_CHILD_CHDIR)
                error = "工作目录切换失败";
            else if (child_error.stage == MK_PROCESS_CHILD_EXEC)
                error = "程序执行失败";
            else
                error = "输出重定向失败";
            os_error = (CCUINT32)child_error.os_error;
        }
    }

    if (process->read_fd >= 0)
        close(process->read_fd);
    if (process->error_fd >= 0)
        close(process->error_fd);
    process->read_fd = -1;
    process->error_fd = -1;
    process->waited = CCTRUE;

    if (!error && buffer.failed)
        error = "输出缓冲分配失败";
    mk_process_buffer_move(&buffer, &out->output);
    mk_process_buffer_clear(&buffer);
    out->capture_failed = capture_failed;
    out->error = error;
    out->os_error = os_error;
    mk_process_set_error(process, error, os_error);
    return (error == NULL) ? CCTRUE : CCFALSE;
}

void mk_process_terminate(MKProcess *process)
{
    if (!process || !process->started || process->waited)
        return;
    kill(-(pid_t)process->pid, SIGTERM);
    kill((pid_t)process->pid, SIGTERM);
}

void mk_process_destroy(MKProcess *process)
{
    if (!process)
        return;
    if (!process->waited && process->started)
    {
        kill(-(pid_t)process->pid, SIGKILL);
        kill((pid_t)process->pid, SIGKILL);
        pid_t waited = 0;
        do
        {
            waited = waitpid(
                (pid_t)process->pid, NULL, 0
            );
        }
        while (waited < 0 && errno == EINTR);
        if (process->read_fd >= 0)
            close(process->read_fd);
        if (process->error_fd >= 0)
            close(process->error_fd);
    }
    ccalloc(process, 0, NULL);
}

#endif

void mk_process_result_clear(MKProcessResult *result)
{
    if (!result)
        return;
    mk_string_clear(&result->output);
    memset(result, 0, sizeof(*result));
}
