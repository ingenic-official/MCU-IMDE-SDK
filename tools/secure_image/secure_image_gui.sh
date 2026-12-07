#!/bin/sh
# Secure image GUI launcher; configure and build the GUI when needed.
#
# Usage:
#   ./tools/secure_image/secure_image_gui.sh [--sdk-root <path>]
#
# The default SDK root is derived from this script's location.

set -eu

SCRIPT_DIR=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
SDK_ROOT=$(CDPATH= cd -- "$SCRIPT_DIR/../.." && pwd)
GUI_SRC="$SDK_ROOT/tools/secure_image/gui"
BUILD_DIR="$SDK_ROOT/build/secure_image_gui"
GUI_BIN="$BUILD_DIR/secure_image_gui"

# Configure the GUI when the build directory has no CMake cache.
if [ ! -f "$BUILD_DIR/CMakeCache.txt" ]; then
    printf 'secure_image: 首次运行，正在配置 GUI ...\n' >&2
    if ! cmake -S "$GUI_SRC" -B "$BUILD_DIR"; then
        printf 'secure_image: 配置失败；若上面提示找不到 Qt5，请先执行：sudo apt install qtbase5-dev\n' >&2
        exit 1
    fi
fi

# STAMP records the last successful build time.
STAMP="$BUILD_DIR/secure_image_gui.stamp"

# Rebuild when the binary or stamp is missing, or when GUI sources are newer.
need_build=0
if [ ! -x "$GUI_BIN" ] || [ ! -f "$STAMP" ]; then
    need_build=1
elif [ -n "$(find "$GUI_SRC" \( -name '*.cpp' -o -name '*.h' -o -name 'CMakeLists.txt' \) \
    -newer "$STAMP" -print -quit)" ]; then
    need_build=1
fi

if [ "$need_build" -eq 1 ]; then
    printf 'secure_image: 正在编译 GUI ...\n' >&2
    # Update the stamp only after a successful build.
    cmake --build "$BUILD_DIR" --target secure_image_gui && touch "$STAMP"
fi

# WSLg's Wayland compositor places every new toplevel itself and ignores the position Qt
# asks for, so message boxes open at the top-left of the screen instead of over the main
# window. With the X11 plugin the client positions its own windows and Qt centres each
# dialog on its parent. Use X11 under WSLg unless the caller already picked a platform.
if [ -z "${QT_QPA_PLATFORM:-}" ] && [ -d /mnt/wslg ] && [ -n "${DISPLAY:-}" ]; then
    QT_QPA_PLATFORM=xcb
    export QT_QPA_PLATFORM
fi

have_sdk_root=0
for arg in "$@"; do
    case "$arg" in
        --sdk-root | --sdk-root=* | -s) have_sdk_root=1 ;;
    esac
done

if [ "$have_sdk_root" -eq 1 ]; then
    exec "$GUI_BIN" "$@"
fi
exec "$GUI_BIN" --sdk-root "$SDK_ROOT" "$@"
