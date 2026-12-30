# MK 函数级线程池测试

## MKPOOL-RUN-001 空任务队列

- 状态：自动
- 前置：脚本中不调用 `pool_add`
- 步骤：在 `main` 中调用 `pool_run` 并检查返回列表
- 预期：`pool_run` 返回空 `list<bool>`，列表长度为 `0`
- 真值来源：`pool_run` 空队列返回契约
- 平台：Windows、Linux、Android
- 级别：quick
- 代码：[test_mk_pool.c](../../tests/mk/test_mk_pool.c)

## MKPOOL-RESULT-001 布尔任务结果保持提交顺序

- 状态：自动
- 前置：脚本定义返回 `bool` 的任务函数
- 步骤：按混合返回 `true`、`false`、`true` 的顺序调用 `pool_add`，再调用 `pool_run`
- 预期：返回列表长度为 `3`，元素依次为 `true`、`false`、`true`
- 真值来源：`pool_run` 布尔返回值判定契约
- 平台：Windows、Linux、Android
- 级别：quick
- 代码：[test_mk_pool.c](../../tests/mk/test_mk_pool.c)

## MKPOOL-RESULT-002 非布尔任务返回值的失败判定

- 状态：自动
- 前置：脚本定义返回 `void`、`int`、`float`、`string`、`list<int>` 的任务函数，以及调用 `error` 的任务函数
- 步骤：按序提交正常返回任务与触发 `error` 的返回 `void` 任务，再调用 `pool_run`
- 预期：正常返回的非布尔任务均记为 `true`，触发 `error` 的任务记为 `false`
- 真值来源：`pool_run` 任意返回类型任务的成功判定契约
- 平台：Windows、Linux、Android
- 级别：quick
- 代码：[test_mk_pool.c](../../tests/mk/test_mk_pool.c)

## MKPOOL-PARALLEL-001 并发命令管道排空

- 状态：自动
- 前置：`ccmake_test` 可自调用
- 步骤：提交多个任务，任务调用 `ccmake_test --test-subprocess stderr 131072 0` 输出 `131072` 字节
- 预期：全部任务返回 `true`，无管道死锁，返回顺序与提交顺序一致
- 真值来源：线程池并发执行与进程输出排空契约
- 平台：Windows、Linux、Android
- 级别：quick
- 代码：[test_mk_pool.c](../../tests/mk/test_mk_pool.c)

## MKPOOL-CACHE-001 并发任务缓存保存持久化

- 状态：自动
- 前置：输出目录中包含可保存的普通文件
- 步骤：多个任务并发调用命令缓存与文件缓存的查询、保存接口，其中一个兄弟任务失败，随后由 `build_project` 结束
- 预期：成功任务的显式保存记录在 `build_project` 退出后仍可从重新初始化的缓存中查询，缓存读写无数据竞争
- 真值来源：缓存线程安全与失败路径显式提交契约
- 平台：Windows、Linux、Android
- 级别：quick
- 代码：[test_mk_pool.c](../../tests/mk/test_mk_pool.c)

## MKPOOL-ISOLATION-001 并发任务拒绝修改模块全局变量

- 状态：自动
- 前置：模块存在可写全局变量，线程池中混合提交正常任务与尝试赋值全局变量的任务
- 步骤：调用 `pool_run`
- 预期：修改全局变量的任务失败并输出清晰诊断，其他任务仍成功，主线程全局变量值保持不变
- 真值来源：worker 模块根环境只读隔离契约
- 平台：Windows、Linux、Android
- 级别：quick
- 代码：[test_mk_pool.c](../../tests/mk/test_mk_pool.c)

## MKPOOL-ISOLATION-002 并发任务拒绝嵌套线程池调用

- 状态：自动
- 前置：脚本定义任务函数，任务函数分别尝试调用 `pool_add`、`pool_run`、`pool_clear`
- 步骤：将三个任务提交到外层线程池并调用 `pool_run`
- 预期：三个任务均失败，输出均包含“并发任务内不允许嵌套调用线程池”
- 真值来源：worker 嵌套并行禁止契约
- 平台：Windows、Linux、Android
- 级别：quick
- 代码：[test_mk_pool.c](../../tests/mk/test_mk_pool.c)

## MKPOOL-QUEUE-001 任务队列清空行为

- 状态：自动
- 前置：提交任务后分别执行显式清空与一次完整运行
- 步骤：调用 `pool_clear` 后再次调用 `pool_run`，随后重新提交任务并调用 `pool_run`
- 预期：显式清空后的首次 `pool_run` 返回空列表，已复制参数被释放；完整运行后的再次 `pool_run` 同样返回空列表
- 真值来源：`pool_clear` 队列释放与 `pool_run` 自动清空契约
- 平台：Windows、Linux、Android
- 级别：quick
- 代码：[test_mk_pool.c](../../tests/mk/test_mk_pool.c)

## MKPOOL-IMPORT-001 导入函数并发执行

- 状态：自动
- 前置：当前模块通过 `@import` 导入另一个模块的函数
- 步骤：将导入函数作为 `pool_add` 第一个参数提交多个任务并调用 `pool_run`
- 预期：导入函数在各 worker 的独立模块运行时中执行，结果与提交顺序一致
- 真值来源：导入函数线程池调用契约
- 平台：Windows、Linux、Android
- 级别：quick
- 代码：[test_mk_pool.c](../../tests/mk/test_mk_pool.c)

## MKPOOL-SEMANTIC-001 线程池调用的语义校验

- 状态：自动
- 前置：准备包含合法与非法 `pool_add` 调用的脚本源码
- 步骤：分别解析并分析无参数、首参为字面量、首参为表达式、首参为变量、首参为内建函数、首参为未定义符号、实参数量不匹配、实参类型不匹配的调用
- 预期：各类非法调用均被 Semantic 阶段拒绝并产生清晰诊断
- 真值来源：`pool_add` 首参与目标函数签名语义校验契约
- 平台：Windows、Linux、Android
- 级别：quick
- 代码：[test_mk_pool.c](../../tests/mk/test_mk_pool.c)

## MKPOOL-OUTPUT-001 提交顺序决定整块日志输出

- 状态：自动
- 前置：多个任务分别输出带编号的日志片段
- 步骤：并发执行任务并捕获标准输出
- 预期：每个任务的日志完整连续，块顺序与 `pool_add` 提交顺序一致
- 真值来源：任务独立输出缓冲与主线程顺序回放契约
- 平台：Windows、Linux、Android
- 级别：quick
- 代码：[test_mk_pool.c](../../tests/mk/test_mk_pool.c)
