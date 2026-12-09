#!/usr/bin/env bash
# SPDX-License-Identifier: MIT
set -euo pipefail

usage() { printf 'Usage: %s [new-build-directory]\n' "$0"; }
if [[ ${1:-} == --help ]]; then
    usage
    printf 'Build the pinned ESP32-P4 rev3.x Wi-Fi/SDIO profile using ESP-IDF v5.5.5.\n'
    exit 0
fi
if (( $# > 1 )); then usage >&2; exit 2; fi
if ! command -v idf.py >/dev/null || [[ $(idf.py --version) != 'ESP-IDF v5.5.5' ]]; then
    printf 'Activate ESP-IDF v5.5.5. See docs/p4/CLOUD_BUILD.md.\n' >&2
    exit 1
fi

root=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/.." && pwd -P)
firmware=$root/firmware
build_dir=$(realpath -m -- "${1:-$root/build/p4-v51-wifi}")
case "$build_dir" in "$root"|"$firmware"|"$firmware"/*)
    printf 'Choose a separate build directory outside the firmware source.\n' >&2
    exit 2;;
esac
# Start from a fresh snapshot to avoid stale source files, sdkconfig or already
# patched managed components. Never clean a pre-existing directory.
mkdir -p -- "$(dirname -- "$build_dir")"
mkdir -- "$build_dir" || { printf 'Choose a new Wi-Fi build directory.\n' >&2; exit 2; }
snapshot=$build_dir/source
staged=$snapshot/firmware
asset_rel=assets/visual-v4-2/runtime
mkdir -p -- "$staged" "$snapshot/$asset_rel"
cp -a -- "$firmware/components" "$firmware/main" "$staged/"
cp -a -- "$root/rpg" "$snapshot/"
cp -- "$root/$asset_rel/daily-room-day.lwr" "$snapshot/$asset_rel/"
for f in CMakeLists.txt partitions.csv sdkconfig.defaults sdkconfig.defaults.rev3_x \
    sdkconfig.os sdkconfig.anniversary sdkconfig.v51.wifi; do
    cp -- "$firmware/$f" "$staged/$f"
done
if grep -Eq '^[[:space:]]*espressif/esp_wifi_remote:' "$firmware/main/idf_component.yml"; then
    printf 'Refusing to append the Wi-Fi overlay to an already modified offline manifest.\n' >&2
    exit 1
fi
{ cat "$firmware/main/idf_component.yml"; printf '\n'; cat "$firmware/idf_component_wifi.yml"; } \
    > "$staged/main/idf_component.yml"

pinned=$firmware/dependencies.wifi.lock
lock=$build_dir/dependencies.wifi.lock
cp -- "$pinned" "$lock"
idf_args=(-C "$staged" -B "$build_dir" -D "SDKCONFIG=$build_dir/sdkconfig"
    -D 'SDKCONFIG_DEFAULTS=sdkconfig.defaults;sdkconfig.defaults.rev3_x;sdkconfig.os;sdkconfig.anniversary;sdkconfig.v51.wifi'
    -D "LW_DEPENDENCIES_LOCK=$lock" -D LW_LEGACY_FIRMWARE=OFF)
idf.py "${idf_args[@]}" reconfigure
if ! cmp -s -- "$pinned" "$lock"; then
    printf 'The resolved dependencies differ from %s.\n' "$pinned" >&2
    diff -u -- "$pinned" "$lock" >&2 || true
    exit 1
fi
for setting in \
    'CONFIG_IDF_TARGET="esp32p4"' 'CONFIG_ESP32P4_REV_MIN_300=y' \
    'CONFIG_ESPTOOLPY_FLASHSIZE_32MB=y' 'CONFIG_LW_BOOT_MODE_V5=y' \
    'CONFIG_LV_USE_FS_MEMFS=y' 'CONFIG_LW_NET_WIFI_ENABLE=y' 'CONFIG_LW_NET_SNTP_ENABLE=y' \
    'CONFIG_ESP_WIFI_REMOTE_LIBRARY_HOSTED=y' 'CONFIG_SLAVE_IDF_TARGET_ESP32C6=y' \
    'CONFIG_ESP_HOSTED_SDIO_HOST_INTERFACE=y' 'CONFIG_ESP_HOSTED_USE_MEMPOOL=y' \
    'CONFIG_ESP_HOSTED_SDIO_RX_Q_SIZE=20' 'CONFIG_ESP_HOSTED_SDIO_TX_Q_SIZE=20' \
    'CONFIG_ESP_HOSTED_SDIO_OPTIMIZATION_RX_NONE=y' 'CONFIG_SPIRAM=y' \
    'CONFIG_ESP_SYSTEM_EVENT_TASK_STACK_SIZE=6144' 'CONFIG_ESP_MAIN_TASK_STACK_SIZE=10240' \
    'CONFIG_MBEDTLS_CERTIFICATE_BUNDLE=y'; do
    if ! grep -Fqx -- "$setting" "$build_dir/sdkconfig"; then
        printf 'Expected %s in generated Wi-Fi sdkconfig.\n' "$setting" >&2
        exit 1
    fi
done
python "$root/tools/patch_hosted_allocator.py" \
    "$staged/managed_components/espressif__esp_hosted/host/port/include/os_wrapper.h"
cmake --build "$build_dir" --parallel "${IDF_PY_BUILD_JOBS:-2}"
cmp -- "$pinned" "$lock"
wc -c "$build_dir/little_world.bin"
sha256sum "$build_dir/little_world.bin"
