# MK Executor 测试

## EXEC-004 缺失可执行文件诊断上下文

- 状态：自动
- 前置：目标路径不存在
- 步骤：执行包含程序路径、参数和工作目录的 `MK_ACTION_EXEC`，收集结果
- 预期：执行失败，消息包含可执行文件路径、关键参数、工作目录、失败原因与系统错误码
- 真值来源：`mk_executor_exec` 的失败诊断上下文契约
- 平台：Windows、Linux、Android
- 级别：quick
- 代码：[test_mk_executor.c](../../tests/mk/test_mk_executor.c)

## EXEC-005 非零退出诊断上下文

- 状态：自动
- 前置：`ccmake_test` 可执行文件可自调用
- 步骤：通过 `MK_ACTION_EXEC` 启动测试程序自身，向 `stderr` 输出 `131072` 字节并以 `7` 退出
- 预期：执行失败，退出码为 `7`，完整输出保留，消息包含程序路径、关键参数、退出码和失败原因
- 真值来源：`mk_executor_exec` 的进程失败上下文契约
- 平台：Windows、Linux、Android
- 级别：quick
- 代码：[test_mk_executor.c](../../tests/mk/test_mk_executor.c)

## EXEC-006 捕获超限诊断上下文

- 状态：自动
- 前置：`ccmake_test` 可执行文件可自调用
- 步骤：设置 `max_output_capture = 64`，通过 `MK_ACTION_EXEC` 启动测试程序自身，向 `stderr` 输出 `131072` 字节并以 `0` 退出
- 预期：执行失败，退出码为 `0`，输出长度等于 `64` 且为确定字节流前缀，消息包含程序路径、关键参数、退出码和捕获超限原因
- 真值来源：`mk_executor_exec` 的捕获超限诊断上下文契约
- 平台：Windows、Linux、Android
- 级别：quick
- 代码：[test_mk_executor.c](../../tests/mk/test_mk_executor.c)
