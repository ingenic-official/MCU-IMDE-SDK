#!/usr/bin/env bash
# Reuse the firmware's existing cross-toolchain cache; never configure host cc.
set -euo pipefail

SCRIPT_DIR="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd -P)"
BUILD_DIR=""
SDK_ROOT=""
while [[ $# -gt 0 ]]; do
    case "$1" in
        --build-dir) BUILD_DIR="${2:?missing configured build directory}"; shift 2 ;;
        --sdk-root) SDK_ROOT="${2:?missing SDK root}"; shift 2 ;;
        --library)
            echo '--library is no longer supported. Keep the matching library and headers in an independent SDK and use --sdk-root.' >&2
            exit 2 ;;
        -h|--help)
            echo 'Usage: bash build.sh --build-dir <existing-target-cmake-build> [--sdk-root <independent-sdk>]'
            echo 'Reuses a standalone demo or firmware project target cache, selects the SDK, then builds btstack_skw_app.'
            echo 'SDK selection: --sdk-root, then the existing cache, then ../swtbt_sdk. The old BTSTACK_DEMO_LIBRARY cache entry is removed during migration.'
            exit 0 ;;
        *) echo "Unknown option: $1" >&2; exit 2 ;;
    esac
done
if [[ -z "$BUILD_DIR" || ! -f "$BUILD_DIR/CMakeCache.txt" ]]; then
    echo 'Provide --build-dir containing the firmware target toolchain CMakeCache.txt.' >&2
    exit 2
fi
BUILD_DIR="$(cd -- "$BUILD_DIR" && pwd -P)"
CACHE_HOME=""
CACHE_COMPILER=""
CACHE_OLD_LIBRARY=""
CACHE_SDK_ROOT=""
CACHE_VENDOR_BT_SOURCE=""
while IFS= read -r cache_line || [[ -n "$cache_line" ]]; do
    cache_line="${cache_line%$'\r'}"
    case "$cache_line" in
        CMAKE_HOME_DIRECTORY:INTERNAL=*) CACHE_HOME="${cache_line#*=}" ;;
        CMAKE_C_COMPILER:FILEPATH=*|CMAKE_C_COMPILER:STRING=*) CACHE_COMPILER="${cache_line#*=}" ;;
        BTSTACK_DEMO_LIBRARY:*) CACHE_OLD_LIBRARY="${cache_line#*=}" ;;
        BTSTACK_SDK_ROOT:PATH=*|BTSTACK_SDK_ROOT:STRING=*) CACHE_SDK_ROOT="${cache_line#*=}" ;;
        vendor_bt_SOURCE_DIR:*) CACHE_VENDOR_BT_SOURCE="${cache_line#*=}" ;;
    esac
done < "$BUILD_DIR/CMakeCache.txt"
if [[ -z "$CACHE_HOME" || ! -f "$CACHE_HOME/CMakeLists.txt" ]]; then
    echo 'The cache must refer to an existing CMake source project (standalone demo or firmware wrapper).' >&2
    echo 'After moving a standalone demo source directory, configure bt_demo into a new build directory.' >&2
    exit 2
fi
CACHE_HOME="$(cd -- "$CACHE_HOME" && pwd -P)"
if [[ -z "$CACHE_COMPILER" ]]; then
    echo 'The existing cache has no configured C compiler; configure the target firmware first.' >&2
    exit 2
fi
CROSS_CONFIGURED=false
# Some firmware hooks set a cross compiler directly without a CMake toolchain
# file, so their CMAKE_CROSSCOMPILING flag remains FALSE.
case "$CACHE_COMPILER" in
    *riscv*|*mips*|*xburst*|*arm-*|*aarch64*) CROSS_CONFIGURED=true ;;
esac
for system_file in "$BUILD_DIR"/CMakeFiles/*/CMakeSystem.cmake; do
    [[ -f "$system_file" ]] || continue
    if grep -Eq 'set\(CMAKE_CROSSCOMPILING[[:space:]]+"?TRUE"?\)' "$system_file"; then
        CROSS_CONFIGURED=true
        break
    fi
done
if [[ "$CROSS_CONFIGURED" != true ]]; then
    echo 'The cache is not a configured cross build. Use the existing target firmware cache; host builds are not selected by this script.' >&2
    exit 2
fi
SDK_ROOT="${SDK_ROOT:-${CACHE_SDK_ROOT:-$SCRIPT_DIR/../swtbt_sdk}}"
if [[ ! -f "$SDK_ROOT/cmake/BTstackSdkConfig.cmake" ]]; then
    echo "BTstack SDK package configuration is missing: $SDK_ROOT/cmake/BTstackSdkConfig.cmake" >&2
    echo 'Provide the independent SDK directory with --sdk-root.' >&2
    exit 2
fi
SDK_ROOT="$(cd -- "$SDK_ROOT" && pwd -P)"
if [[ -n "$CACHE_OLD_LIBRARY" ]]; then
    echo "Migrating old BTSTACK_DEMO_LIBRARY cache entry to independent SDK: $SDK_ROOT"
fi
CONFIGURE_ARGS=(-U BTSTACK_DEMO_LIBRARY -S "$CACHE_HOME" -B "$BUILD_DIR"
    "-DBTSTACK_SDK_ROOT=$SDK_ROOT")
# The original vendor/bt entry point needs its switch. A standalone delivery
# has its own CMake project and must not depend on a parent repository file.
if grep -Eq 'option\([[:space:]]*BTSTACK_USE_LIB_DEMO[[:space:]]' "$CACHE_HOME/CMakeLists.txt" || {
        [[ -f "$CACHE_VENDOR_BT_SOURCE/CMakeLists.txt" ]] &&
        grep -Eq 'option\([[:space:]]*BTSTACK_USE_LIB_DEMO[[:space:]]' "$CACHE_VENDOR_BT_SOURCE/CMakeLists.txt";
    }; then
    CONFIGURE_ARGS+=(-DBTSTACK_USE_LIB_DEMO=ON "-DBTSTACK_DEMO_ROOT=$SCRIPT_DIR")
fi
cmake "${CONFIGURE_ARGS[@]}"
cmake --build "$BUILD_DIR" --target btstack_skw_app
echo "Built demo application archive with existing compiler: $CACHE_COMPILER"
