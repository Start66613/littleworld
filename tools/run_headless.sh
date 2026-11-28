#!/usr/bin/env bash
# Build and exercise the native LVGL simulator on Linux.
# SPDX-License-Identifier: MIT
set -euo pipefail

root="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
build_dir="${LW_HOST_BUILD_DIR:-"$root/build/host-linux"}"
lvgl_commit=85aa60d18b3d5e5588d7b247abf90198f07c8a63 # Official LVGL v9.5.0
lvgl_dir="${LW_LVGL_DIR:-"$root/firmware/managed_components/lvgl__lvgl"}"

if [[ "$(uname -s)" != Linux ]]; then
    echo "Use the existing Windows launcher or tools/build_demo.ps1 on Windows." >&2
    exit 2
fi

if [[ ! -f "$lvgl_dir/lvgl.h" && -z "${LW_LVGL_DIR:-}" ]]; then
    lvgl_dir="$root/build/deps/lvgl-9.5.0"
    if [[ ! -f "$lvgl_dir/lvgl.h" ]]; then
        mkdir -p "$(dirname "$lvgl_dir")"
        git clone --depth 1 --branch v9.5.0 https://github.com/lvgl/lvgl.git "$lvgl_dir"
    fi
    if [[ "$(git -C "$lvgl_dir" rev-parse HEAD)" != "$lvgl_commit" ]]; then
        echo "The LVGL v9.5.0 checkout differs from the pinned commit." >&2
        exit 1
    fi
fi

cmake -S "$root/host" -B "$build_dir" -DLVGL_DIR="$lvgl_dir" -DCMAKE_BUILD_TYPE=Release -DBUILD_TESTING=ON -DLW_BUILD_LEGACY_HOST=ON
cmake --build "$build_dir" --parallel "${LW_HOST_JOBS:-4}"
ctest --test-dir "$build_dir" --output-on-failure
