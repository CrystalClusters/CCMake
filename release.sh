#!/usr/bin/env bash
set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
cd "${SCRIPT_DIR}"

VERIFY_LINK=0
CUSTOM_VERSION=""

usage() {
    cat <<'EOF'
用法: bash release.sh [选项] [版本号]

Linux 专用全平台一键交叉编译与发行归档脚本（纯 Bash + 便携 toolchain/）。
仅向 release/CCMake-<版本>/ 归档下游开发所需产物（各宿主平台 ccmake 可执行文件、用户文档与许可证），不含测试程序。

支持宿主平台:
  - linux_amd64          Linux x86_64 (glibc) -> linux_amd64_bin/ccmake
  - windows_amd64        Windows x86_64 (MinGW64 UCRT, GBK) -> windows_amd64_bin/ccmake.exe
  - android_arm64_termux Android Termux arm64 (-DCC_TERMUX) -> android_arm64_termux_bin/ccmake

选项:
  --verify-link   发行前额外对各平台交叉编译并链接 ccmake_test 测试程序以校验全量符号闭合
  -h, --help      显示帮助信息

示例:
  bash release.sh
  bash release.sh --verify-link
  bash release.sh v2.0.1
EOF
}

while [ $# -gt 0 ]; do
    case "$1" in
        --verify-link)
            VERIFY_LINK=1
            shift
            ;;
        -h|--help)
            usage
            exit 0
            ;;
        -*)
            echo "[错误] 未知选项: $1" >&2
            usage >&2
            exit 1
            ;;
        *)
            CUSTOM_VERSION="$1"
            shift
            ;;
    esac
done

detect_version() {
    local header="src/ccmake_header.h"
    local major minor build
    major="$(awk '/^#define[[:space:]]+CCMAKE_VER_MAJOR[[:space:]]+/ {v=$3; gsub(/\([^)]*\)/, "", v); print v}' "${header}")"
    minor="$(awk '/^#define[[:space:]]+CCMAKE_VER_MINOR[[:space:]]+/ {v=$3; gsub(/\([^)]*\)/, "", v); print v}' "${header}")"
    build="$(awk '/^#define[[:space:]]+CCMAKE_VER_BUILD[[:space:]]+/ {v=$3; gsub(/\([^)]*\)/, "", v); print v}' "${header}")"
    if [ -z "${major}" ] || [ -z "${minor}" ] || [ -z "${build}" ]; then
        echo "[错误] 无法从 ${header} 解析版本号" >&2
        exit 1
    fi
    printf 'v%s.%s.%s' "${major}" "${minor}" "${build}"
}

resolve_toolchain() {
    local cand
    for cand in "${TOOLCHAIN_DIR:-}" "${SCRIPT_DIR}/toolchain" "${SCRIPT_DIR}/../toolchain" "${SCRIPT_DIR}/../CrystalPlugins/toolchain" "${SCRIPT_DIR}/../CrystalStd/toolchain"; do
        [ -n "${cand}" ] || continue
        if [ -d "${cand}/x86-64-glibc-stable" ] && [ -d "${cand}/mingw-gcc-cross" ] && [ -d "${cand}/android-ndk-llvm" ]; then
            (cd "${cand}" && pwd)
            return 0
        fi
    done
    return 1
}

TOOLCHAIN_ROOT="$(resolve_toolchain || true)"
if [ -z "${TOOLCHAIN_ROOT}" ]; then
    echo "[错误] 未找到完整的便携工具链目录 toolchain/（需包含 x86-64-glibc-stable、mingw-gcc-cross、android-ndk-llvm）。" >&2
    echo "       可将 toolchain 解压或软链接至项目根目录，或通过 TOOLCHAIN_DIR 指定路径。" >&2
    exit 1
fi

# 若便携目录发生过迁移，自动修正 Buildroot Linux 工具链内部 sysroot 路径
if [ -x "${TOOLCHAIN_ROOT}/x86-64-glibc-stable/relocate-sdk.sh" ]; then
    "${TOOLCHAIN_ROOT}/x86-64-glibc-stable/relocate-sdk.sh" >/dev/null 2>&1 || true
fi

VERSION="${CUSTOM_VERSION:-$(detect_version)}"
RELEASE_DIR="release/CCMake-${VERSION}"
BASE_CFLAGS="-O2 -DNDEBUG -DCC_RELEASE -Wall -Wextra -Werror"
DEPENDENCIES="CrystalStd"

TARGETS=(
    "linux_amd64"
    "windows_amd64"
    "android_arm64_termux"
)

echo "=========================================="
echo " CCMake 多平台一站式发行构建"
echo " 版本: ${VERSION}"
echo " 工具链: ${TOOLCHAIN_ROOT}"
echo " 输出: ${RELEASE_DIR}"
echo " 平台: ${TARGETS[*]}"
echo "=========================================="

# 确保每次发版均为干净的 release 全量编译结果
rm -rf out/cross "${RELEASE_DIR}"
mkdir -p "${RELEASE_DIR}/docs"

# 1. 归档面向使用者的文档与许可证（不含 docs/dev 内部开发草稿）
for doc in docs/*.md; do
    [ -f "${doc}" ] || continue
    cp -f "${doc}" "${RELEASE_DIR}/docs/"
done
[ -f LICENSE ] && cp -f LICENSE "${RELEASE_DIR}/LICENSE"
[ -f CHANGELOG.md ] && cp -f CHANGELOG.md "${RELEASE_DIR}/CHANGELOG.md"

# 2. 逐平台交叉编译 ccmake 可执行文件（可选测试程序链接校验）
for target in "${TARGETS[@]}"; do
    target_cc=""
    target_cflags="${BASE_CFLAGS}"
    bin_name="ccmake"

    case "${target}" in
        linux_amd64)
            target_cc="${TOOLCHAIN_ROOT}/x86-64-glibc-stable/bin/x86_64-linux-gcc"
            ;;
        windows_amd64)
            target_cc="${TOOLCHAIN_ROOT}/mingw-gcc-cross/bin/x86_64-w64-mingw32-ucrt-gcc"
            target_cflags="${BASE_CFLAGS} -fexec-charset=GBK"
            bin_name="ccmake.exe"
            ;;
        android_arm64_termux)
            target_cc="${TOOLCHAIN_ROOT}/android-ndk-llvm/bin/aarch64-linux-android24-clang"
            target_cflags="${BASE_CFLAGS} -DCC_TERMUX"
            ;;
        *)
            echo "[错误] 未配置的目标平台: ${target}" >&2
            exit 1
            ;;
    esac

    if [ ! -x "${target_cc}" ]; then
        echo "[错误] 未找到编译器: ${target_cc}" >&2
        exit 1
    fi

    cross_obj_dir="out/cross/obj/${target}"
    cross_bin_dir="out/cross/${target}_bin"
    rel_bin_dir="${RELEASE_DIR}/${target}_bin"

    echo ""
    echo ">>> [${target}] 交叉编译 ${bin_name}..."
    CC="${target_cc}" \
    CC_OBJ_DIR="${cross_obj_dir}" \
    CC_BIN_DIR="${cross_bin_dir}" \
    bash scripts/build_bin.sh "${target}" "${target_cflags}" "${DEPENDENCIES}"

    if [ "${VERIFY_LINK}" -eq 1 ]; then
        echo ">>> [${target}] 执行测试程序交叉链接校验..."
        CC="${target_cc}" \
        CC_BIN_DIR="${cross_bin_dir}" \
        bash scripts/build_test.sh "${target}" "${target_cflags}" "${DEPENDENCIES}"
    fi

    mkdir -p "${rel_bin_dir}"
    cp -f "${cross_bin_dir}/${bin_name}" "${rel_bin_dir}/${bin_name}"

    if [ ! -f "${rel_bin_dir}/${bin_name}" ]; then
        echo "[错误] [${target}] 发行产物生成失败（缺少 ${bin_name}）" >&2
        exit 1
    fi
done

echo ""
echo "=========================================="
echo " 发行包构建完成: ${RELEASE_DIR}"
echo "=========================================="
find "${RELEASE_DIR}" -type f | LC_ALL=C sort | while read -r f; do
    size="$(wc -c < "${f}" | tr -d ' ')"
    printf "  %-64s (%s bytes)\n" "${f}" "${size}"
done
