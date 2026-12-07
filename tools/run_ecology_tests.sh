#!/usr/bin/env bash
# SPDX-License-Identifier: MIT
set -euo pipefail
cd -- "$(dirname -- "${BASH_SOURCE[0]}")/.."
out=build/host_tests
mkdir -p "$out"
flags=(-std=c11 -Wall -Wextra -Werror -pedantic -O2)
if [[ ${LW_SANITIZE:-0} == 1 ]]; then
    flags+=(-g -O1 -fsanitize=address,undefined -fno-sanitize-recover=all -fno-omit-frame-pointer -fno-pie -no-pie)
fi
"${CC:-cc}" "${flags[@]}" -Ifirmware/components/lw_ecology/include \
    firmware/components/lw_ecology/src/lw_ecology.c tests/host/test_lw_ecology.c \
    -o "$out/lw_ecology_tests"
"$out/lw_ecology_tests"
