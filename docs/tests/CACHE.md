# 构建缓存测试

## CACHE-FORMAT-001 非法缓存头忽略

- 状态：自动
- 前置：工作目录中的 `.ccmake_cache/state` 首行不是 `CCMC1`，包含一条格式无效的文件记录
- 步骤：初始化缓存，对记录对应的文件调用 `ccmake_cache_file_changed`
- 预期：初始化正常返回，查询返回真且 `changed` 为真
- 真值来源：缓存状态文件格式校验契约
- 平台：Windows、Linux、Android
- 级别：quick
- 代码：[test_cache.c](../../tests/mk/test_cache.c)

## CACHE-CMD-001 命令记录首次查询

- 状态：自动
- 前置：工作目录没有缓存状态文件
- 步骤：初始化缓存，以相同键、程序、参数依次调用 `ccmake_cache_command_changed`、`ccmake_cache_command_save`、`ccmake_cache_command_changed`
- 预期：首次查询返回真且 `changed` 为真，保存返回真，再次查询返回真且 `changed` 为假
- 真值来源：命令缓存查询契约
- 平台：Windows、Linux、Android
- 级别：quick
- 代码：[test_cache.c](../../tests/mk/test_cache.c)

## CACHE-CMD-002 命令参数保持相同

- 状态：自动
- 前置：命令记录已通过 `ccmake_cache_command_save` 写入内存缓存
- 步骤：以相同键、程序、参数再次调用 `ccmake_cache_command_changed`
- 预期：查询返回真，`changed` 为假
- 真值来源：命令缓存摘要比较契约
- 平台：Windows、Linux、Android
- 级别：quick
- 代码：[test_cache.c](../../tests/mk/test_cache.c)

## CACHE-CMD-003 命令参数发生变化

- 状态：自动
- 前置：命令记录已通过 `ccmake_cache_command_save` 写入内存缓存
- 步骤：改变一个参数后调用 `ccmake_cache_command_changed`
- 预期：查询返回真，`changed` 为真
- 真值来源：命令缓存摘要比较契约
- 平台：Windows、Linux、Android
- 级别：quick
- 代码：[test_cache.c](../../tests/mk/test_cache.c)

## CACHE-CMD-004 长度前缀阻止参数碰撞

- 状态：自动
- 前置：缓存已初始化
- 步骤：保存参数列表 `{"a b", "c"}`，再以 `{"a", "b c"}` 查询相同键
- 预期：保存返回真，查询返回真且 `changed` 为真
- 真值来源：命令序列化长度前缀契约
- 平台：Windows、Linux、Android
- 级别：quick
- 代码：[test_cache.c](../../tests/mk/test_cache.c)

## CACHE-CMD-005 重新初始化后命令记录持久化

- 状态：自动
- 前置：工作目录可用于创建 `.ccmake_cache`
- 步骤：保存命令记录并调用 `ccmake_cache_commit`，关闭缓存后重新初始化，再查询相同命令
- 预期：提交返回真，状态文件首行为 `CCMC1`，重新初始化后的查询返回真且 `changed` 为假
- 真值来源：`CCMC1` 命令记录持久化契约
- 平台：Windows、Linux、Android
- 级别：quick
- 代码：[test_cache.c](../../tests/mk/test_cache.c)

## CACHE-FILE-001 文件首次查询保持只读

- 状态：自动
- 前置：工作目录中有一个普通文件，且尚未生成缓存状态文件
- 步骤：初始化缓存，调用 `ccmake_cache_file_changed`
- 预期：查询返回真且 `changed` 为真，`.ccmake_cache/state` 仍不存在
- 真值来源：文件缓存只读查询契约
- 平台：Windows、Linux、Android
- 级别：quick
- 代码：[test_cache.c](../../tests/mk/test_cache.c)

## CACHE-FILE-002 文件保存后内容一致

- 状态：自动
- 前置：工作目录中有一个普通文件
- 步骤：调用 `ccmake_cache_file_save`，再对未修改文件调用 `ccmake_cache_file_changed`
- 预期：保存返回真，查询返回真且 `changed` 为假
- 真值来源：文件缓存摘要比较契约
- 平台：Windows、Linux、Android
- 级别：quick
- 代码：[test_cache.c](../../tests/mk/test_cache.c)

## CACHE-FILE-003 等长文件内容变化触发变更

- 状态：自动
- 前置：文件记录已通过 `ccmake_cache_file_save` 保存
- 步骤：以相同字节数改写文件内容后调用 `ccmake_cache_file_changed`
- 预期：查询返回真且 `changed` 为真
- 真值来源：文件内容 MD5 比较契约
- 平台：Windows、Linux、Android
- 级别：quick
- 代码：[test_cache.c](../../tests/mk/test_cache.c)

## CACHE-FILE-004 不同文件尺寸触发变更

- 状态：自动
- 前置：文件记录已通过 `ccmake_cache_file_save` 保存
- 步骤：改变文件长度后调用 `ccmake_cache_file_changed`
- 预期：查询返回真且 `changed` 为真
- 真值来源：文件记录尺寸比较契约
- 平台：Windows、Linux、Android
- 级别：quick
- 代码：[test_cache.c](../../tests/mk/test_cache.c)

## CACHE-FILE-005 缺失文件保存失败

- 状态：自动
- 前置：缓存已初始化，目标路径不存在
- 步骤：依次调用 `ccmake_cache_file_changed` 与 `ccmake_cache_file_save`
- 预期：变更查询返回真且 `changed` 为真，保存返回假
- 真值来源：文件缓存缺失文件契约
- 平台：Windows、Linux、Android
- 级别：quick
- 代码：[test_cache.c](../../tests/mk/test_cache.c)

## CACHE-COMMIT-001 显式提交保留原有记录

- 状态：自动
- 前置：磁盘状态包含一条已提交命令记录，工作目录包含显式保存文件与隐式检查文件
- 步骤：初始化缓存，保存新命令并显式保存文件，对另一文件调用 `ccmake_cache_check`，调用 `ccmake_cache_commit_explicit` 后重新初始化
- 预期：原磁盘命令保持不变，显式保存的新命令与文件保持不变，仅经隐式检查的文件判定为变更
- 真值来源：`ccmake_cache_commit_explicit` 的选择性持久化契约
- 平台：Windows、Linux、Android
- 级别：quick
- 代码：[test_cache.c](../../tests/mk/test_cache.c)

## CACHE-COMMIT-002 失败脚本保留显式保存记录

- 状态：自动
- 前置：输出目录中生成先调用 `cache_command_save` 再调用缺失源文件 `copy` 的 `.mk` 脚本
- 步骤：通过 `build_project` 执行脚本，确认失败后重新初始化缓存并查询已保存命令
- 预期：`build_project` 返回假，重新初始化后的查询返回真且 `changed` 为假
- 真值来源：`build_project` 失败路径的显式提交契约
- 平台：Windows、Linux、Android
- 级别：quick
- 代码：[test_cache.c](../../tests/mk/test_cache.c)

## CACHE-DEP-001 单目标依赖未更新

- 状态：自动
- 前置：目标文件比依赖文件新，依赖文件包含一条单目标规则
- 步骤：调用 `mk_depfile_newer`
- 预期：调用返回真，`newer` 为假
- 真值来源：`mk_depfile_newer` 的依赖时间比较契约
- 平台：Windows、Linux、Android
- 级别：quick
- 代码：[test_cache.c](../../tests/mk/test_cache.c)

## CACHE-DEP-002 LF 续行折叠

- 状态：自动
- 前置：规则依赖列表通过反斜杠 LF 续行，续行后的依赖比目标新
- 步骤：调用 `mk_depfile_newer`
- 预期：调用返回真，`newer` 为真
- 真值来源：依赖文件 LF 续行解析契约
- 平台：Windows、Linux、Android
- 级别：quick
- 代码：[test_cache.c](../../tests/mk/test_cache.c)

## CACHE-DEP-003 CRLF 续行折叠

- 状态：自动
- 前置：规则依赖列表通过反斜杠 CRLF 续行，续行后的依赖比目标新
- 步骤：调用 `mk_depfile_newer`
- 预期：调用返回真，`newer` 为真
- 真值来源：依赖文件 CRLF 续行解析契约
- 平台：Windows、Linux、Android
- 级别：quick
- 代码：[test_cache.c](../../tests/mk/test_cache.c)

## CACHE-DEP-004 转义空格路径解析

- 状态：自动
- 前置：含空格文件名的依赖文件比目标旧，依赖文件使用 `\ ` 表示空格
- 步骤：调用 `mk_depfile_newer`
- 预期：调用返回真，`newer` 为假
- 真值来源：依赖转义空格解析契约
- 平台：Windows、Linux、Android
- 级别：quick
- 代码：[test_cache.c](../../tests/mk/test_cache.c)

## CACHE-DEP-005 -MP 空依赖规则解析

- 状态：自动
- 前置：依赖文件只包含 `foo.h:` 形式的空依赖规则，目标存在
- 步骤：调用 `mk_depfile_newer`
- 预期：调用返回真，`newer` 为假
- 真值来源：`-MP` 空依赖规则解析契约
- 平台：Windows、Linux、Android
- 级别：quick
- 代码：[test_cache.c](../../tests/mk/test_cache.c)

## CACHE-DEP-006 盘符冒号跳过

- 状态：自动
- 前置：依赖使用盘符绝对路径且比目标旧；Windows 使用工作目录所在盘符，POSIX 使用 `C:/` 相对路径
- 步骤：调用 `mk_depfile_newer`
- 预期：调用返回真，`newer` 为假
- 真值来源：规则头 Windows 盘符冒号识别契约
- 平台：Windows、Linux、Android
- 级别：quick
- 代码：[test_cache.c](../../tests/mk/test_cache.c)

## CACHE-DEP-007 依赖时间更新触发变更

- 状态：自动
- 前置：依赖初始早于目标，随后改写依赖使其晚于目标
- 步骤：调用 `mk_depfile_newer`
- 预期：调用返回真，`newer` 为真
- 真值来源：依赖纳秒修改时间比较契约
- 平台：Windows、Linux、Android
- 级别：quick
- 代码：[test_cache.c](../../tests/mk/test_cache.c)

## CACHE-DEP-008 缺失依赖触发变更

- 状态：自动
- 前置：规则列出一个不存在的依赖，目标存在
- 步骤：调用 `mk_depfile_newer`
- 预期：调用返回真，`newer` 为真
- 真值来源：缺失依赖判定契约
- 平台：Windows、Linux、Android
- 级别：quick
- 代码：[test_cache.c](../../tests/mk/test_cache.c)

## CACHE-DEP-009 缺失目标触发变更

- 状态：自动
- 前置：目标文件不存在，依赖文件存在
- 步骤：调用 `mk_depfile_newer`
- 预期：调用返回真，`newer` 为真
- 真值来源：目标缺失判定契约
- 平台：Windows、Linux、Android
- 级别：quick
- 代码：[test_cache.c](../../tests/mk/test_cache.c)

## CACHE-DEP-010 缺失依赖文件触发变更

- 状态：自动
- 前置：目标文件存在，依赖文件路径不存在
- 步骤：调用 `mk_depfile_newer`
- 预期：调用返回真，`newer` 为真
- 真值来源：依赖文件缺失判定契约
- 平台：Windows、Linux、Android
- 级别：quick
- 代码：[test_cache.c](../../tests/mk/test_cache.c)

## CACHE-DEP-011 注释行忽略

- 状态：自动
- 前置：依赖文件首行是引用缺失依赖的 `#` 注释行，有效规则依赖比目标旧
- 步骤：调用 `mk_depfile_newer`
- 预期：调用返回真，`newer` 为假
- 真值来源：依赖文件注释忽略契约
- 平台：Windows、Linux、Android
- 级别：quick
- 代码：[test_cache.c](../../tests/mk/test_cache.c)

## CACHE-DEP-012 转义井号路径解析

- 状态：自动
- 前置：含 `#` 的依赖文件名比目标旧，依赖文件使用 `\#` 表示字面井号
- 步骤：调用 `mk_depfile_newer`
- 预期：调用返回真，`newer` 为假
- 真值来源：依赖井号转义契约
- 平台：Windows、Linux、Android
- 级别：quick
- 代码：[test_cache.c](../../tests/mk/test_cache.c)

## CACHE-DEP-013 美元符路径解析

- 状态：自动
- 前置：含 `$` 的依赖文件名比目标旧，依赖文件使用 `$$` 表示字面美元符
- 步骤：调用 `mk_depfile_newer`
- 预期：调用返回真，`newer` 为假
- 真值来源：依赖美元符转义契约
- 平台：Windows、Linux、Android
- 级别：quick
- 代码：[test_cache.c](../../tests/mk/test_cache.c)

## CACHE-DEP-014 无规则依赖文件触发变更

- 状态：自动
- 前置：目标文件存在，依赖文件可读取但不包含任何规则
- 步骤：调用 `mk_depfile_newer`
- 预期：调用返回真，`newer` 为真
- 真值来源：空规则解析失败契约
- 平台：Windows、Linux、Android
- 级别：quick
- 代码：[test_cache.c](../../tests/mk/test_cache.c)
