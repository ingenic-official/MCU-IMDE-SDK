#!/bin/sh
set -eu

SCRIPT_DIR=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
PROJ_ROOT=$(CDPATH= cd -- "$SCRIPT_DIR/../../../../../.." && pwd)
IMDE_BIN=${IMDE_BIN:-"$PROJ_ROOT/tools/imde/bin/imde"}
CONFIG_FILE="$SCRIPT_DIR/defconfigs/kws_realtime_g32s107_defconfig"
BUILD_DIR=${KWS_BUILD_DIR:-build_kws_realtime}
SDCARD_DIR=${KWS_SDCARD_DIR:-"$SCRIPT_DIR/artifacts/kws"}
TOOLCHAIN_ROOT=${RISCV32_UNKNOWN_ELF_TOOLCHAIN_ROOT:-"$PROJ_ROOT/tools/toolchains/riscv32-ingenic-g32s10-elf-tools-r1.0.5"}

case "$BUILD_DIR" in
    /*) BUILD_PATH="$BUILD_DIR" ;;
    *)  BUILD_PATH="$PROJ_ROOT/$BUILD_DIR" ;;
esac

if [ ! -x "$IMDE_BIN" ]; then
    printf 'imde not found: %s\n' "$IMDE_BIN" >&2
    exit 1
fi

export RISCV32_UNKNOWN_ELF_TOOLCHAIN_ROOT="$TOOLCHAIN_ROOT"

cd "$PROJ_ROOT"
"$IMDE_BIN" use-defconfig "$CONFIG_FILE"
"$IMDE_BIN" -B "$BUILD_DIR" --no-preset \
    -D "SDK_APP_DIR=$SCRIPT_DIR" \
    -D "CMAKE_EXE_LINKER_FLAGS=-Wl,--defsym=sys_cache_data_clean_invalidate_by_addr=im_cache_data_clean_invalidate_by_addr -Wl,--defsym=sys_cache_inst_invalidate_by_range=im_cache_inst_invalidate_by_range -Wl,--defsym=sys_cache_aligned_malloc=im_cache_aligned_malloc -Wl,--defsym=sys_cache_free=im_cache_free -Wl,--defsym=sys_time_get_us=im_time_get_us" \
    configure
"$IMDE_BIN" -B "$BUILD_DIR" --no-preset build

mkdir -p "$SCRIPT_DIR/artifacts" "$SDCARD_DIR"
cp "$BUILD_PATH/artifacts/spl_with_zero.bin" \
    "$SCRIPT_DIR/artifacts/kws_realtime_s107.bin"
cp "$BUILD_PATH/artifacts/g32s10_v1.bin" \
    "$SCRIPT_DIR/artifacts/kws_realtime_s107_payload.bin"
cp "$SCRIPT_DIR/../model/Ingenic_voice_8bit.mgk" \
   "$SCRIPT_DIR/../model/tokens.txt" \
   "$SDCARD_DIR/"
