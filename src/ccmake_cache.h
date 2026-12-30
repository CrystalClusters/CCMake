#ifndef _INCLUDE_CCMAKE_CACHE_H_
#define _INCLUDE_CCMAKE_CACHE_H_

#include <crystal_cluster.h>

CCBOOL ccmake_cache_init(const char *work_dir);
void ccmake_cache_shutdown(void);
CCBOOL ccmake_cache_available(void);
CCBOOL ccmake_cache_check(
    const char *path, CCUINT64 mtime_ns, CCUINT64 size,
    CCBOOL *changed
);
CCBOOL ccmake_cache_command_changed(
    const char *key, const char *program,
    const char *const *argv, CCUINT32 argc,
    CCBOOL *changed
);
CCBOOL ccmake_cache_command_save(
    const char *key, const char *program,
    const char *const *argv, CCUINT32 argc
);
CCBOOL ccmake_cache_file_changed(
    const char *path, CCBOOL *changed
);
CCBOOL ccmake_cache_file_save(const char *path);
CCBOOL ccmake_cache_commit(void);
CCBOOL ccmake_cache_commit_explicit(void);

#endif
