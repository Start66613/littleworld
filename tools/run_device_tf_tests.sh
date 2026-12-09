#!/usr/bin/env bash
# POSIX host regression for the board's TF settings.
set -euo pipefail
cd "$(dirname "$0")/.."
temp=$(mktemp -d)
trap 'rm -rf -- "$temp"' EXIT
net=firmware/components/lw_net
core=firmware/components/lw_core
engine=firmware/components/lw_engine
"${CC:-cc}" -std=c11 -Wall -Wextra -Werror -DESP_PLATFORM \
  -Itests/host/tf_idf_stubs -I"$net/include" -I"$core/include" -I"$engine/include" -Ifirmware/main \
  tests/host/test_lw_device_tf.c \
  "$net/src/lw_device_tf.c" "$net/src/lw_wifi_store.c" "$net/src/lw_time_service.c" \
  "$core/src/lw_state.c" "$core/src/lw_time.c" "$core/src/lw_pet.c" "$core/src/lw_platform.c" \
  "$engine/src/lw_day.c" firmware/main/lw_time_boot.c -o "$temp/test"
mkdir "$temp/card"
"$temp/test" "$temp/card"
