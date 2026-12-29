# 版本发行说明

每次发版在本文件顶部追加一节。

## v1.1.2（2026-12-29）

- 模块：ccfiles。
- 变更：`ccfiles_create_file` 补齐既有虚拟文件节点缺失的物理实体；底层 `fopen` 错误映射为 `CC_FS_ERR_NOENT`、`CC_FS_ERR_PERM` 或 `CC_FS_ERR_NOSPACE`；新增同名文件反复删除重建回归测试 `FS-API-008`。

## v1.1.1（2026-12-13）

- 模块：crystal_cluster、color_print、ccalloc。
- 变更：建立 Android NDK（`CC_ANDROID_NDK`）与 Termux 终端（`CC_TERMUX`）双目标区分；NDK 目标下 `color_print` 按行直通 Android Logcat（`__android_log_write`，映射前景色至日志优先级，宿主链接 `-llog`），Termux 目标维持 `stdout` ANSI 输出；`ccalloc` 内部结构补齐 32 位平台对齐填充，兼容 `android_arm32` 等 32 位目标并统一启用 64 位文件偏移（`_FILE_OFFSET_BITS=64`）。
- 构建：新增 Linux 一站式全平台交叉编译与发行脚本 `release.sh`（支持 `linux_amd64`、`windows_amd64`、`android_arm64`、`android_arm32`、`android_x86_64`、`android_arm64_termux` 及 `--verify-link` 全平台链接校验）；Termux 本机 `build.sh` 自动识别为 `android_arm64_termux`。

## v1.1.0（2026-11-28）

- 模块：ccpath、cc_encoding、cchost、cc_hash、ccfiles。
- 变更：新增宿主路径工具、UTF-8/本地编码转换、宿主文件系统 Shell 能力、MD5 摘要接口；ccfiles 增加带深度与相对路径的检索接口、节点真实路径反查接口和 `CC_FS_ERR_NOPHYS` 错误码。
- 文档：新增《代码风格指南》，补充新模块、测试用例与快速入门文档。
- 构建：Debug / Release 编译选项加入 `-fPIC`。

## v1.0.2（2026-11-26）

- 模块：crystal_std。
- 变更：调整条件编译选项。

## v1.0.1（2026-11-17）

- 模块：cc_dyn_core。
- 变更：修复内部可能32位溢出导致绕回的缺陷。

## v1.0.0（2026-11-16）

- 模块：color_print、ccnet。
- 变更：增强color_print功能，添加ccnet网络模块，添加网络demo，文档新增快速入门模块。

## v0.9.0-beta（2026-11-14）

- 版本：v0.9.0-beta，公开测试版。
- 平台：Windows / Linux / Android，amd64 / arm64。
- 模块：atoi、crc、wildcard、color_print、ccalloc、cctime、cc_dyn_core、cc_rbt_core、ccthread、ccfiles。
- 变更：无变更。
