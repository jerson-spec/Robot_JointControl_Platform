#!/usr/bin/env bash
set -euo pipefail
cd -- "$(dirname -- "${BASH_SOURCE[0]}")/.."
source scripts/arm_artifacts.sh

usage() {
    echo 'Usage: bash scripts/build.sh [host|arm|all]'
}

build_host() {
    cmake -S . -B build-host -DCMAKE_BUILD_TYPE=Debug
    cmake --build build-host --parallel
    (
        cd build-host
        # CTest 在未发现测试时也可能返回成功，先核对必需测试。
        local listing test_name
        listing=$(ctest -N)
        for test_name in position_parse speed_parse query_results query_regression feedback_regression late_reply control_regression; do
            if ! grep -Eq "Test +#[0-9]+: $test_name$" <<< "$listing"; then
                echo "Missing CTest case: $test_name" >&2
                exit 1
            fi
        done
        ctest --output-on-failure
    )
}

build_arm() {
    local toolchain="$PWD/cmake/rk3588-toolchain.cmake"
    local options=("-DCMAKE_TOOLCHAIN_FILE=$toolchain")
    if [[ -n ${TOOLCHAIN_DIR:-} ]]; then
        options+=("-DTOOLCHAIN_DIR=$TOOLCHAIN_DIR")
    fi

    # 本次构建失败时不能沿用上次的校验清单。
    mkdir -p "$arm_dir"
    : > "$manifest"
    cmake -S . -B "$arm_dir" -DCMAKE_BUILD_TYPE=RelWithDebInfo "${options[@]}"
    cmake --build "$arm_dir" --parallel
    if ! grep -Fq 'src/can.c' "$arm_dir/compile_commands.json" ||
        grep -Eq 'tests/(offline|scripts)/' "$arm_dir/compile_commands.json"; then
        echo "Expected a real SocketCAN build in $arm_dir" >&2
        exit 1
    fi
    arm_snapshot > "$manifest.tmp"
    mv -f "$manifest.tmp" "$manifest"
    echo "Verified ${#arm_bins[@]} AArch64 programs in $arm_dir/"
}

if (( $# > 1 )); then usage >&2; exit 2; fi
case "${1:-host}" in
    host) build_host ;;
    arm)  build_arm ;;
    all)  build_host; build_arm ;;
    -h|--help) usage ;;
    *) usage >&2; exit 2 ;;
esac
