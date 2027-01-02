#!/usr/bin/env bash
# build.sh 和 deploy.sh 均先切换到项目根目录。
arm_bins=(test_can_send test_can_recv test_motor_status test_motor_position test_motor_speed test_motor_feedback)
arm_dir=build-arm
manifest="$arm_dir/deploy.sha256"

# 在两个阶段使用相同的文件清单，避免部署后才发现源码或产物已经改变。
arm_snapshot() {
    local bin info
    for bin in "${arm_bins[@]}"; do
        info=$(LC_ALL=C file -b "$arm_dir/$bin") || return 1
        # 部分 file 版本把动态 PIE 标为 shared object。仅兼容带解释器的形式。
        case "$info" in
            "ELF 64-bit LSB "*"executable, ARM aarch64,"*) ;;
            "ELF 64-bit LSB shared object, ARM aarch64,"*", interpreter /"*) ;;
            *)
                echo "Unrecognized AArch64 program: $arm_dir/$bin ($info)" >&2
                return 1
                ;;
        esac
    done
    (cd "$arm_dir" && sha256sum "${arm_bins[@]}") || return 1
    sha256sum CMakeLists.txt cmake/rk3588-toolchain.cmake include/*.h src/*.c \
        tests/board/motor_query_cli.{c,h} tests/board/test_can_{recv,send}.c \
        tests/board/test_motor_{position,status,speed,feedback}.c
}
