# MK 标准内建测试

## MKB-CACHE-001 未启用缓存的内建行为

- 状态：自动
- 前置：构建缓存未初始化
- 步骤：从真实 `MKBuiltinRegistry` 查找并调用 `cache_command_changed`、`cache_file_changed`、`cache_command_save`、`cache_file_save`
- 预期：两个查询内建返回真且布尔结果为真；两个保存内建返回假，诊断包含 `构建缓存未启用`
- 真值来源：缓存内建函数的未启用契约
- 平台：Windows、Linux、Android
- 级别：quick
- 代码：[test_mk_builtin.c](../../tests/mk/test_mk_builtin.c)

## MKB-CACHE-002 命令缓存内建闭环

- 状态：自动
- 前置：缓存已在输出目录初始化
- 步骤：通过注册表调用 `cache_command_changed`、`cache_command_save`、`cache_command_changed`
- 预期：首次查询为真，保存成功且返回 `void`，再次查询为假
- 真值来源：命令缓存标准内建契约
- 平台：Windows、Linux、Android
- 级别：quick
- 代码：[test_mk_builtin.c](../../tests/mk/test_mk_builtin.c)

## MKB-CACHE-003 文件缓存内建闭环

- 状态：自动
- 前置：缓存已在输出目录初始化，输出目录中存在普通文件
- 步骤：通过注册表依次调用 `cache_file_changed`、`cache_file_save`、`cache_file_changed`，随后等长改写文件并再次查询
- 预期：首次查询为真，保存成功且返回 `void`，再次查询为假，改写后的查询为真
- 真值来源：文件缓存标准内建契约
- 平台：Windows、Linux、Android
- 级别：quick
- 代码：[test_mk_builtin.c](../../tests/mk/test_mk_builtin.c)

## MKB-CACHE-004 保存参数拒绝

- 状态：自动
- 前置：缓存已在输出目录初始化
- 步骤：通过注册表以空键调用 `cache_command_save`，再以缺失文件路径调用 `cache_file_save`
- 预期：两次调用均返回假，诊断非空
- 真值来源：缓存保存内建参数校验契约
- 平台：Windows、Linux、Android
- 级别：quick
- 代码：[test_mk_builtin.c](../../tests/mk/test_mk_builtin.c)

## MKB-DEP-001 依赖判定内建闭环

- 状态：自动
- 前置：输出目录中的目标文件比依赖文件新
- 步骤：从真实 `MKBuiltinRegistry` 调用 `depfile_newer`
- 预期：调用返回真，布尔结果为假
- 真值来源：`depfile_newer` 标准内建契约
- 平台：Windows、Linux、Android
- 级别：quick
- 代码：[test_mk_builtin.c](../../tests/mk/test_mk_builtin.c)
