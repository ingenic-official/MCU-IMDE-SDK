#!/usr/bin/env bash
set -euo pipefail

script_dir=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)
sdk_root=$(cd -- "$script_dir/../../.." && pwd)

# Prefer the CMake already installed by IMDE.
for cmake in "$sdk_root/tools/cmake/linux/"{bin,*/bin}/cmake; do
    if [[ -x "$cmake" ]]; then
        exec "$cmake" -P "$script_dir/get_cpp17_lib.cmake"
    fi
done

if command -v cmake >/dev/null 2>&1; then
    exec cmake -P "$script_dir/get_cpp17_lib.cmake"
fi

printf '%s\n' 'CMake 3.20 or newer is required. Install it or run imde doctor to set up SDK tools.' >&2
exit 1
