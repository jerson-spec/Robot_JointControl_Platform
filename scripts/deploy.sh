#!/usr/bin/env bash
set -euo pipefail
cd -- "$(dirname -- "${BASH_SOURCE[0]}")/.."
source scripts/arm_artifacts.sh

usage() {
    echo 'Usage: [ANDROID_SERIAL=serial] bash scripts/deploy.sh [--dry-run]'
}

if (( $# > 1 )); then usage >&2; exit 2; fi
case "${1:-}" in
    --dry-run|'') ;;
    -h|--help) usage; exit 0 ;;
    *) usage >&2; exit 2 ;;
esac

dest=/robot_platform/cmake
if [[ ! -s $manifest ]]; then
    echo 'Missing or empty build-arm/deploy.sha256. Run bash scripts/build.sh arm and check the artifact verification output.' >&2
    exit 1
fi
current=$(arm_snapshot)
if [[ $current != "$(< "$manifest")" ]]; then
    echo 'Build inputs or binaries changed. Run bash scripts/build.sh arm again.' >&2
    exit 1
fi
printf 'Verified: %s -> %s/\n' "${arm_bins[*]}" "$dest"
if [[ ${1:-} == --dry-run ]]; then
    echo 'Dry run: no ADB connection, no files transferred.'
    exit 0
fi

# 锁定一个设备，避免多条 adb 命令之间切换目标。
serial=${ANDROID_SERIAL:-$(adb get-serialno)}
if [[ -z $serial || $serial == unknown ]]; then
    echo 'Select a connected device with ANDROID_SERIAL.' >&2
    exit 1
fi
device=(adb -s "$serial")
if [[ $("${device[@]}" get-state) != device ]]; then
    echo "Device unavailable: $serial" >&2
    exit 1
fi

# 先上传到临时目录并逐一核对内容，所有文件验证通过后才替换现有版本。
stage=$("${device[@]}" shell "mkdir -p $dest && mktemp -d $dest/.upload.XXXXXX")
stage=${stage%$'\r'}
if [[ ! $stage =~ ^$dest/\.upload\.[a-zA-Z0-9]{6}$ ]]; then
    echo "Unexpected staging directory: $stage" >&2
    exit 1
fi
echo "Device $serial, staging in $stage"
for bin in "${arm_bins[@]}"; do
    "${device[@]}" push "$arm_dir/$bin" "$stage/$bin"
done
checksums=$(head -n "${#arm_bins[@]}" <<< "$current")
"${device[@]}" shell "cd $stage &&
    printf '%s\n' '$checksums' | sha256sum -c - &&
    chmod 755 ${arm_bins[*]} &&
    mv ${arm_bins[*]} $dest/ &&
    cd $dest && rmdir $stage"
echo "Deployed to $dest/ on $serial. No program was started."
