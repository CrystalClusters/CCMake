#!/usr/bin/env bash
set -e

# 检测是否为 Android（优先）
OS=""
IS_TERMUX=0
if [ -n "${TERMUX_VERSION:-}" ] || [ -d "/data/data/com.termux/files/usr" ]; then
    OS="android"
    IS_TERMUX=1
elif command -v getprop >/dev/null 2>&1; then
    android_ver="$(getprop ro.build.version.release 2>/dev/null || true)"
    if [ -n "${android_ver}" ]; then
        OS="android"
    fi
fi

# 非 Android 则使用 uname
if [ -z "${OS}" ]; then
    OS="$(uname -s | tr '[:upper:]' '[:lower:]')"
fi

# 检测 CPU 架构
ARCH="$(uname -m)"
case "${ARCH}" in
    x86_64|amd64)           ARCH="amd64" ;;
    aarch64|arm64)          ARCH="arm64" ;;
    armv7*|armv8l|arm)      ARCH="arm32" ;;
    i386|i486|i586|i686)    ARCH="x86" ;;
    *) ARCH="unknown" ;;
esac

if [ "${OS}" = "android" ] && [ "${IS_TERMUX}" -eq 1 ]; then
    echo "${OS}_${ARCH}_termux"
else
    echo "${OS}_${ARCH}"
fi
