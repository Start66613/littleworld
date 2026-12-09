#!/usr/bin/env bash
# SPDX-License-Identifier: MIT
set -euo pipefail

cd -- "$(dirname -- "${BASH_SOURCE[0]}")/.."
compiler=${CC:-cc}
build=build/host_tests
mkdir -p -- "$build"
flags=(-std=c11 -O2 -g -Wall -Wextra -Werror -pthread)
if [[ ${LW_SANITIZE:-0} == 1 ]]; then
    flags+=(-O1 -fsanitize=address,undefined -fno-sanitize-recover=all -fno-omit-frame-pointer)
    # -fno-pie/-no-pie only exist for the Linux/ELF toolchain. Apple clang
    # rejects them as unused arguments and -Werror turns that into a failure,
    # so the sanitized run never started on macOS.
    if [[ "$(uname -s)" == Linux ]]; then
        flags+=(-fno-pie -no-pie)
    fi
fi

components=firmware/components
for component in lw_core lw_backend lw_content lw_storage lw_system lw_net lw_engine lw_duo lw_weather lw_environment; do
    flags+=("-I$components/$component/include")
done
flags+=(-Irpg/include -Irpg/data "-I$components/lw_ui/src")

run_suite() {
    local suite=$1 test_file=$2
    shift 2
    "$compiler" "${flags[@]}" "tests/host/$test_file" "$@" -lm -o "$build/lw_${suite}_tests"
    "$build/lw_${suite}_tests"
}

state=("$components"/lw_core/src/{lw_time,lw_pet,lw_state,lw_platform}.c)
run_suite core test_lw_core.c "${state[@]}" "$components/lw_core/src/lw_memories.c"
run_suite almanac test_lw_almanac.c "${state[@]}" "$components/lw_core/src/lw_almanac.c"
run_suite app_state test_lw_app_state.c "${state[@]}" "$components/lw_ui/src/lw_app_state.c"
run_suite engine test_lw_engine.c "$components"/lw_engine/src/{lw_day,lw_stage,lw_ui9,lw_ui_asset}.c "$components/lw_core/src/lw_time.c"
run_suite lwfa test_lw_lwfa.c
run_suite audio_delivery test_lw_audio_delivery.c "-I$components/lw_backend/src"
run_suite duo test_lw_duo.c "$components/lw_duo/src/lw_duo.c"
run_suite rpg test_rpg.c rpg/src/{lw_rpg,lw_rpg_save}.c rpg/data/lw_rpg_home.c

# Keep the backend source set aligned with run_backend_tests.ps1. Pin the
# sources explicitly so these tests never pick up an ESP-IDF adapter.
backend=(
    "${state[@]}"
    "$components"/lw_core/src/{lw_path,lw_fault}.c
    "$components"/lw_backend/src/{lw_store,lw_diag_report,lw_recovery}.c
    "$components/lw_content/src/lw_content.c"
    "$components"/lw_storage/src/{lw_storage,lw_resource,lw_resource_mount}.c
    "$components"/lw_system/src/{lw_system,lw_system_wifi_bridge}.c
    "$components"/lw_net/src/{lw_wifi_model,lw_time_service,lw_audio,lw_services,lw_wifi_store,lw_device_persist}.c
    tests/host/lw_net_esp_stub.c
)
# The backend uses S_IFDIR and has legacy static helpers unused in host builds.
flags+=(-DLW_FAULT_HOST -D_DEFAULT_SOURCE -Wno-unused-function -Wno-unused-variable)
for suite in store system net stress diag recovery faults content; do
    LW_RESOURCE_ROOT= run_suite "$suite" "test_lw_$suite.c" "${backend[@]}"
done
run_suite bridge test_wifi_bridge.c "${backend[@]}"
run_suite reminders test_lw_v5_reminders.c "${backend[@]}" "$components/lw_ui/src/lw_v5_reminders.c"

run_suite weather test_lw_weather.c "$components/lw_weather/lw_weather_model.c"
run_suite environment test_lw_environment.c "$components/lw_environment/src/lw_environment.c"
