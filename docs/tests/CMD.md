# 命令行解析测试

## CMD-MSG-001 仅指定 -f 时通过

- 状态：自动
- 前置：无
- 步骤：调用 `parse_cmd` 解析 `ccmake -f b.mk`
- 预期：返回真，`stat` 为 `CC_CMD_FLAG_NEED_BUILD`，`mk_path` 为 `b.mk`，`mc_path` 为空
- 真值来源：`check_parse` 的必填项契约
- 平台：Windows、Linux、Android
- 级别：quick
- 代码：[test_cmd.c](../../tests/cmd/test_cmd.c)

## CMD-ACTION-003 --dump-config 缺少 -c 的执行错误

- 状态：自动
- 前置：测试程序同目录存在 `ccmake` 可执行文件
- 步骤：解析 `ccmake --dump-config -f unused.mk`，再以相同参数启动可执行文件并收集输出
- 预期：解析阶段返回真且记录 `CC_CMD_ACTION_DUMP_CONFIG`；进程以 `1` 退出，输出包含 `缺少参数：--dump-config 需要 -c/--config`
- 真值来源：`main` 的动作前置校验契约
- 平台：Windows、Linux、Android
- 级别：quick
- 代码：[test_cmd.c](../../tests/cmd/test_cmd.c)

## CMD-DEFINE-005 无 -c 时向空变量树应用 -D

- 状态：自动
- 前置：无
- 步骤：解析 `ccmake -f b.mk -D mode=release`，创建空 `CCVarTree` 并调用 `mc_apply_defines`
- 预期：解析返回真且 `mc_path` 为空；调用返回真，变量 `mode` 的字符串值为 `release`
- 真值来源：`mc_apply_defines` 的覆盖契约
- 平台：Windows、Linux、Android
- 级别：quick
- 代码：[test_cmd.c](../../tests/cmd/test_cmd.c)
