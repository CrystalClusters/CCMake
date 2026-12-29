# MK Value 测试

## VAL-007 标量类型判定

- 状态：自动
- 前置：无
- 步骤：构造 `int`、`float`、`bool`、`string`、`void` 标量类型及 `list<string>` 类型，分别调用 `mk_type_is_scalar`
- 预期：`int`、`float`、`bool`、`string` 返回真，`void` 与 `list<string>` 返回假
- 真值来源：`mk_type_is_scalar` 的公开类型契约
- 平台：Windows、Linux、Android
- 级别：quick
- 代码：[test_mk_value.c](../../tests/mk/test_mk_value.c)
