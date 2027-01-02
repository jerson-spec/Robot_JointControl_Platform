#!/usr/bin/env bash
# 回放不同版本 file 的输出，无需工具链、开发板或真实 ARM 文件。
set -euo pipefail
cd -- "$(dirname -- "${BASH_SOURCE[0]}")/../.."
source scripts/arm_artifacts.sh

# 用一个已有文件走完整清单流程，只替换 file 的识别结果。
arm_dir=tests/board
arm_bins=(test_can_send.c)
file() { printf '%s\n' "$description"; }

check() {
    local expected=$1 description=$2 actual=reject
    if arm_snapshot >/dev/null 2>&1; then
        actual=accept
    fi
    if [[ $actual != "$expected" ]]; then
        printf 'Expected %s, got %s: %s\n' "$expected" "$actual" "$description" >&2
        exit 1
    fi
}

check accept 'ELF 64-bit LSB shared object, ARM aarch64, version 1 (SYSV), dynamically linked, interpreter /lib/ld-linux-aarch64.so.1, for GNU/Linux 3.7.0, with debug_info, not stripped'
check accept 'ELF 64-bit LSB pie executable, ARM aarch64, version 1 (SYSV), dynamically linked, interpreter /lib/ld-linux-aarch64.so.1, not stripped'
check accept 'ELF 64-bit LSB executable, ARM aarch64, version 1 (SYSV), statically linked, not stripped'
check reject 'ELF 64-bit LSB shared object, ARM aarch64, version 1 (SYSV), dynamically linked, not stripped'
check reject 'ELF 64-bit LSB shared object, x86-64, version 1 (SYSV), dynamically linked, interpreter /lib64/ld-linux-x86-64.so.2, stripped'
check reject 'ELF 64-bit LSB pie executable, x86-64, version 1 (SYSV), dynamically linked'
check reject 'ELF 32-bit LSB executable, ARM, EABI5 version 1 (SYSV)'
check reject 'ELF 64-bit LSB relocatable, ARM aarch64, version 1 (SYSV)'
check reject 'ASCII text'
echo 'ARM artifact checks passed.'
