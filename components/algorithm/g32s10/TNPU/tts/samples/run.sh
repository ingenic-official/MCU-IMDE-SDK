#!/bin/sh
set -eu

SCRIPT_DIR=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
PROJ_ROOT=$(CDPATH= cd -- "$SCRIPT_DIR/../../../../../.." && pwd)
IMDE_BIN=${IMDE_BIN:-"$PROJ_ROOT/tools/imde/bin/imde"}
CONFIG_FILE="$SCRIPT_DIR/defconfigs/tts_offline_g32s107_defconfig"
BUILD_DIR=${TTS_OFFLINE_BUILD_DIR:-build_tts_tnpu_offline}
MODEL_VARIANT=${TTS_MODEL_VARIANT:-multi}
SDCARD_DIR=${TTS_SDCARD_DIR:-"$SCRIPT_DIR/artifacts/$MODEL_VARIANT"}
TOOLCHAIN_ROOT=${RISCV32_UNKNOWN_ELF_TOOLCHAIN_ROOT:-"$PROJ_ROOT/tools/toolchains/riscv32-ingenic-g32s10-elf-tools-r1.0.5"}

if [ ! -x "$IMDE_BIN" ]; then
    printf 'imde not found: %s\n' "$IMDE_BIN" >&2
    exit 1
fi

export RISCV32_UNKNOWN_ELF_TOOLCHAIN_ROOT="$TOOLCHAIN_ROOT"

cd "$PROJ_ROOT"
"$IMDE_BIN" use-defconfig "$CONFIG_FILE"
"$IMDE_BIN" -B "$BUILD_DIR" --no-preset \
    -D "SDK_APP_DIR=$SCRIPT_DIR" \
    -D CONFIG_TTS_BUILD_OFFLINE_SAMPLE=ON \
    -D "CMAKE_C_FLAGS=-Dsys_time_get_us=im_time_get_us -fno-tree-vectorize" \
    -D "CMAKE_EXE_LINKER_FLAGS=-Wl,--defsym=sys_cache_data_clean_invalidate_by_addr=im_cache_data_clean_invalidate_by_addr -Wl,--defsym=sys_cache_inst_invalidate_by_range=im_cache_inst_invalidate_by_range -Wl,--defsym=sys_cache_aligned_malloc=im_cache_aligned_malloc -Wl,--defsym=sys_cache_free=im_cache_free -Wl,--defsym=sys_time_get_us=im_time_get_us" \
    configure
"$IMDE_BIN" -B "$BUILD_DIR" --no-preset build

mkdir -p "$SDCARD_DIR"
cp "$PROJ_ROOT/$BUILD_DIR/artifacts/spl_with_zero.bin" \
    "$SCRIPT_DIR/artifacts/tts_offline_s107.bin"
cp "$PROJ_ROOT/$BUILD_DIR/artifacts/g32s10_v1.bin" \
    "$SCRIPT_DIR/artifacts/tts_offline_s107_payload.bin"
cp "$SCRIPT_DIR/../model_zoo/${MODEL_VARIANT}_voice/tts_model.bin" \
   "$SCRIPT_DIR/../model_zoo/${MODEL_VARIANT}_voice/tts_resource.bin" \
   "$SCRIPT_DIR/resource/tts_input.txt" \
   "$SDCARD_DIR/"
