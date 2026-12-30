# 版本发行说明

每次发版在本文件顶部追加一节。

## v2.1.0（2026-12-30）

- 依赖：升级 `CrystalStd` 至 `v1.1.2`。
- 子进程与执行器：修复 Windows 与 POSIX 下 `mk_process_wait` 先等待后读取导致的匿名管道死锁；Windows 采用后台读取线程并行排空并在主进程退出后清理作业对象，POSIX 配置 `FD_CLOEXEC` 与非阻塞 `poll` 循环并处理 `EINTR`；`capture_limit` 截断后继续丢弃式排空至 EOF；输出缓冲改用倍增扩容；统一 Windows 环境变量合并覆盖语义；补充命令失败时的程序路径、参数、工作目录、退出码/信号与系统错误码诊断上下文。
- 命令行与配置：`-c / --config` 改为可选参数（`--dump-config` 仍要求传入 `-c`）；提取 `mc_apply_defines`，无 `-c` 时仍将 `-D` 覆盖应用到全局 `CCVarTree`。
- 缓存与依赖：保持单一 `CCMC1` 缓存格式（非法头自动失效重建），新增 `cache_command_changed`、`cache_command_save`、`cache_file_changed`、`cache_file_save`（命令参数采用长度前缀 MD5 序列化，显式 `save` 在后续步骤失败时仍落盘，`g_cache` 使用 `CCLock` 保证线程安全）；新增 `.d` 头文件依赖解析模块与 `depfile_newer` 内建函数（支持 LF/CRLF 续行、注释、转义空格/井号/反斜杠/美元符、`-MP` 空规则与 Windows 盘符冒号）。
- 函数级线程池：新增 `pool_add(fn, args...)`、`pool_run() -> list<bool>`、`pool_clear()` 内建接口，无语法扩展、无 `-j` 参数；自动按逻辑核数创建线程池并发执行用户自定义函数（支持任意返回类型），worker 持有独立 `MKRuntime`、只读模块全局变量快照与任务专属输出缓冲，禁止嵌套调用线程池，主线程按提交顺序整块回放输出。
- 缺陷修复：修复 `mk_type_is_scalar` 对 `int`、`float`、`bool`、`string` 漏返 `CCTRUE` 的缺陷。
- 版本与测试：统一 `src/ccmake_header.h`、`README.md`、`docs/用户手册.md` 与 `release.sh` 版本信息至 `v2.1.0`；新增 `docs/tests/` 用例规格与 `CACHE`、`MKPOOL`、`MKPROC`、`MKEXEC`、`CMD`、`MKVALUE`、`MKBUILTIN` 回归测试。

## v2.0.1（2026-12-13）

- 构建与依赖：升级 `CrystalStd` 至 `v1.1.1`，补齐 Linux 一站式交叉编译与发行脚本 `release.sh` 及交叉编译工具链说明。
- 内建与兼容性：新增 `patsubst` 内建函数并修复内存溢出；修复已弃用接口与 Linux 编译问题。

## v2.0.0（2026-11-26）

- 语法与模型：移除 `target` 概念与 `run` 关键字；文件后缀从 `ccm`/`cmk` 调整为 `mc`/`mk`；提升文件时间戳精度。
- 依赖与测试：升级 `CrystalStd` 至 `v1.0.2`；补全测试用例并完善项目文档；修复函数执行相关缺陷。

## v1.0.0（2026-11-24）

- 初始正式版本：完成 `.mc` 配置解析、`.mk` 脚本语言与构建执行能力，补全 Linux 平台头文件与定义。
