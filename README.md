# CCMake
Crystal Cluster Make，水晶簇的内部项目管理器

## 目录结构

```
depends/     外部依赖
include/     公开头文件
scripts/     各平台细分构建脚本
src/         源码
tests/       测试脚本
out/         构建产物
```

## 构建

|平台|脚本|
|---|---|
|Linux 及其他 Unix Like|`build.sh`|
|Windows|`build.bat`|

默认执行 DEBUG 构建；只有显式传入 `release` 时才启用 RELEASE 构建：

```bash
./build.sh          # DEBUG
./build.sh release  # RELEASE
```

```bat
build.bat
build.bat release
```

DEBUG 使用 `-O0 -g3 -Wall -Wextra`，RELEASE 使用 `-O2 -DNDEBUG -DCC_RELEASE -Wall -Wextra -Werror`；Windows 两种模式均额外追加 `-fexec-charset=GBK`。编译选项由顶层脚本统一传给 `scripts/build_*.sh` / `.bat` 子脚本。

**产物：**

```
out/
├── obj/                  中间目标文件（.o）
└── <平台>_bin/           按平台架构命名的产物目录
    ├── ccmake(.exe)     可执行文件
    └── ccmake_test(.exe) 测试程序（build.bat / build.sh 生成）
```

### Linux 一站式全平台交叉编译与发行构建

> **可选依赖提示**：本机日常原生开发与测试（`bash build.sh`、`.\build.bat`）**不强制依赖** `toolchain/`，仅需本机已配置常规 `gcc` 即可完成构建。只有在 Linux `x86_64` 宿主机上需要执行多平台交叉编译与发行打包（`release.sh`）时，才需要配置便携 `toolchain/`。

**交叉编译工具链（可选）下载地址：**

[百度网盘](https://pan.baidu.com/s/5WPi94jXf8ajy7JjkgtJmQQ)

**使用说明：**

从网盘中下载对应宿主机平台（Linux `x86_64`）的压缩包（`.zip`），放到项目根目录并就地解压即可（确保生成 `toolchain/` 目录，内含 `x86-64-glibc-stable`、`mingw-gcc-cross`、`android-ndk-llvm`；若同级其他仓库已有 `toolchain/`，亦可直接软链接复用，无需配置系统环境变量）。

在配齐便携 `toolchain/` 的 Linux `x86_64` 宿主机上，可一键交叉编译所有受支持宿主平台（Linux、Windows 与 Android Termux）的 `ccmake` 并生成纯净发行包：

```bash
# 一键生成多平台发行包
bash release.sh

# 发行前额外执行各平台测试程序交叉链接校验
bash release.sh --verify-link
```

**发行产物结构（位于 `release/CCMake-v<版本>/`）：**

```text
release/CCMake-v0.0.1/
├── linux_amd64_bin/
│   └── ccmake
├── windows_amd64_bin/
│   └── ccmake.exe
├── android_arm64_termux_bin/
│   └── ccmake
├── docs/
│   ├── MC语法参考.md
│   ├── MK语法参考.md
│   ├── 应用场景教学.md
│   └── 用户手册.md
└── LICENSE
```

## 测试

测试是一个独立的 C 程序（参考 CrystalStd 测试结构）：直接链接 `src/` 下除 `main.c` 外的源码，覆盖命令行、MC、VARS、MK 词法/语法/表达式/语句/Value/Builtin/Semantic/Runtime/Program、Process 与 Executor。`build.bat` / `build.sh` 会同时生成 `ccmake` 与 `ccmake_test`。

```bat
build.bat
test.bat
test.bat CMD
```

```bash
bash build.sh
bash test.sh
bash test.sh CMD
```

用例与目录说明见 [tests/README.md](tests/README.md)。

## 依赖

`CrystalStd`基础库（水晶簇体系内标准基础库）。

链接静态库时填加 `-Wl,--whole-archive ... -Wl,--no-whole-archive`：CrystalStd 的自动初始化/逆初始化不产生外部引用，不全量归档会被归档抽取规则丢弃（见`CrystalStd`文档）。

## 详细资料

- [用户手册](docs/用户手册.md)
- [.mc 语法参考](docs/MC语法参考.md)
- [.mk 语法参考](docs/MK语法参考.md)
- [应用场景教学](docs/应用场景教学.md)
- [开发手册](docs/dev/开发手册.md)