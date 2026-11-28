#!/usr/bin/env bash
# SPDX-License-Identifier: MIT
set -euo pipefail

if [[ ${1:-} == --help ]]; then
    printf 'Usage: %s [build-directory]\n' "$0"
    printf 'Build the offline Little World Anniversary Edition for ESP32-P4 rev3.x using ESP-IDF v5.5.5.\n'
    exit 0
fi
if (( $# > 1 )); then
    printf 'Usage: %s [build-directory]\n' "$0" >&2
    exit 2
fi
if ! command -v idf.py >/dev/null || [[ $(idf.py --version) != 'ESP-IDF v5.5.5' ]]; then
    printf 'Activate ESP-IDF v5.5.5 before building. See docs/p4/CLOUD_BUILD.md.\n' >&2
    exit 1
fi

repo_root=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/.." && pwd -P)
firmware=$repo_root/firmware
build_dir=${1:-$repo_root/build/p4-anniversary}
mkdir -p -- "$build_dir"
build_dir=$(cd -- "$build_dir" && pwd -P)
if [[ $build_dir == "$firmware" ]]; then
    printf 'Choose a separate build directory.\n' >&2
    exit 2
fi

check_board_profile() {
    local setting
    for setting in \
        'CONFIG_IDF_TARGET="esp32p4"' \
        'CONFIG_ESP32P4_REV_MIN_300=y' \
        'CONFIG_ESPTOOLPY_FLASHSIZE_32MB=y' \
        'CONFIG_LW_BOOT_MODE_V5=y'; do
        if ! grep -Fqx -- "$setting" "$build_dir/sdkconfig"; then
            printf 'Expected %s. Choose a new build directory.\n' "$setting" >&2
            exit 1
        fi
    done
    if grep -Fqx 'CONFIG_LW_NET_WIFI_ENABLE=y' "$build_dir/sdkconfig"; then
        printf 'This build directory uses the optional Wi-Fi profile. Choose a new directory.\n' >&2
        exit 1
    fi
}

if [[ -f $build_dir/sdkconfig ]]; then
    check_board_profile
fi

# The component manager can rewrite the lock while resolving dependencies.
# Keep its working copy in this build directory.
pinned_lock=$firmware/dependencies.os.lock
build_lock=$build_dir/dependencies.os.lock
if ! cmp -s "$pinned_lock" "$build_lock"; then
    cp -- "$pinned_lock" "$build_lock"
fi
idf.py -C "$firmware" -B "$build_dir" \
    -D "SDKCONFIG=$build_dir/sdkconfig" \
    -D 'SDKCONFIG_DEFAULTS=sdkconfig.defaults;sdkconfig.defaults.rev3_x;sdkconfig.os;sdkconfig.anniversary' \
    -D "LW_DEPENDENCIES_LOCK=$build_lock" \
    -D LW_LEGACY_FIRMWARE=OFF \
    build
if ! cmp -s "$pinned_lock" "$build_lock"; then
    printf 'The resolved dependencies differ from %s.\n' "$pinned_lock" >&2
    diff -u "$pinned_lock" "$build_lock" >&2 || true
    exit 1
fi
check_board_profile
printf '\nLittle World firmware image\n'
wc -c "$build_dir/little_world.bin"
sha256sum "$build_dir/little_world.bin"
