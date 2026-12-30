/*
 * @Description: 解析 .d 依赖文件并比较目标时间
 * Copyright (c) 2026 by lizaterop@gmail.com, All Rights Reserved.
 */

#ifndef _INCLUDE_MK_DEPFILE_H_
#define _INCLUDE_MK_DEPFILE_H_

#include <crystal_cluster.h>

/**
 * 目标缺失、依赖文件缺失或不可解析、任一依赖缺失或晚于目标时，
 * *newer 置为 CCTRUE；仅全部依赖存在且不晚于目标时置为 CCFALSE。
 * 参数非法或内部资源分配失败返回 CCFALSE，其余情形返回 CCTRUE。
 */
CCBOOL mk_depfile_newer(
    const char *target, const char *depfile,
    const char *work_dir, CCBOOL *newer
);

#endif
