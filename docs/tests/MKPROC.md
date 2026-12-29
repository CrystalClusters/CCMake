# MK Process 测试

## PROC-003 大量 stderr 输出正常退出

- 状态：自动
- 前置：`ccmake_test` 可执行文件可自调用
- 步骤：以测试程序自身启动子进程，向 `stderr` 输出 `131072` 字节，退出码为 `0`；等待进程回收并检查捕获结果
- 预期：等待成功，退出码为 `0`，输出长度为 `131072`，首尾标记与完整确定字节流一致
- 真值来源：匿名管道持续排空以完成输出捕获
- 平台：Windows、Linux、Android
- 级别：quick
- 代码：[test_mk_process.c](../../tests/mk/test_mk_process.c)

## PROC-004 大量 stderr 输出非零退出

- 状态：自动
- 前置：`ccmake_test` 可执行文件可自调用
- 步骤：以测试程序自身启动子进程，向 `stderr` 输出 `131072` 字节，退出码为 `7`；等待进程回收并检查捕获结果
- 预期：等待成功，输出完整，退出码为 `7`
- 真值来源：匿名管道持续排空与精确退出码返回契约
- 平台：Windows、Linux、Android
- 级别：quick
- 代码：[test_mk_process.c](../../tests/mk/test_mk_process.c)

## PROC-005 双流合并输出完整排空

- 状态：自动
- 前置：`ccmake_test` 可执行文件可自调用
- 步骤：以测试程序自身启动子进程，按固定分块交替向 `stdout` 和 `stderr` 写入总计 `131072` 字节，退出码为 `9`
- 预期：等待成功，双流按写入次序合并且总长度正确，完整字节流一致，退出码为 `9`
- 真值来源：单管道合并 `stdout` 和 `stderr` 的捕获契约
- 平台：Windows、Linux、Android
- 级别：quick
- 代码：[test_mk_process.c](../../tests/mk/test_mk_process.c)

## PROC-006 输出捕获上限持续排空

- 状态：自动
- 前置：`ccmake_test` 可执行文件可自调用
- 步骤：设置 `capture_limit = 64`，以测试程序自身启动子进程，向 `stderr` 输出 `131072` 字节，退出码为 `11`
- 预期：等待成功，`capture_failed` 为真，保留输出长度等于 `64` 且为确定字节流前缀，退出码为 `11`
- 真值来源：捕获上限截断后继续丢弃式读取至 EOF 的契约
- 平台：Windows、Linux、Android
- 级别：quick
- 代码：[test_mk_process.c](../../tests/mk/test_mk_process.c)

## PROC-007 Windows 环境变量合并覆盖

- 状态：自动
- 前置：`ccmake_test` 可执行文件可自调用
- 步骤：以测试程序自身启动子进程，传入覆盖 `PATH` 和新增 `CCMAKE_TEST_ENV` 的 `envp`，子进程读取 `PATH`、`SystemRoot`、`CCMAKE_TEST_ENV`
- 预期：`PATH` 等于覆盖值，`CCMAKE_TEST_ENV` 等于新增值，父进程的 `SystemRoot` 保持继承
- 真值来源：Windows 子进程环境以父环境为基准合并覆盖项
- 平台：Windows
- 级别：quick
- 代码：[test_mk_process.c](../../tests/mk/test_mk_process.c)
