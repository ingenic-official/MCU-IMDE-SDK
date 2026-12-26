#!/bin/sh
set -eu

SCRIPT_DIR=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)

if [ -n "${PROJ_ROOT:-}" ]; then
    :
elif [ -x "$SCRIPT_DIR/../../../../../../tools/imde/bin/imde" ]; then
    PROJ_ROOT=$(CDPATH= cd -- "$SCRIPT_DIR/../../../../../.." && pwd)
elif [ -x "$SCRIPT_DIR/../../../../../tools/imde/bin/imde" ]; then
    # Package layout: <package>/samples is copied into the target project.
    PROJ_ROOT=$(CDPATH= cd -- "$SCRIPT_DIR/../../../../.." && pwd)
else
    printf 'imde not found from sample directory: %s\n' "$SCRIPT_DIR" >&2
    exit 1
fi

if [ ! -x "$PROJ_ROOT/tools/imde/bin/imde" ]; then
    printf 'imde not found: %s\n' "$PROJ_ROOT/tools/imde/bin/imde" >&2
    exit 1
fi

cd "$PROJ_ROOT"

SAMPLE_REL=components/algorithm/g32s10/TNPU/multi_obj_det/samples
SAMPLE_DIR="$PROJ_ROOT/$SAMPLE_REL"
CFG="$SAMPLE_DIR/defconfigs/multi_obj_det_g32s107_sk_slt_nand_defconfig"
IMDE_BIN=${IMDE_BIN:-"$PROJ_ROOT/tools/imde/bin/imde"}

"$IMDE_BIN" use-defconfig "$CFG"
"$IMDE_BIN" -D "SDK_APP_DIR=$SAMPLE_REL" configure --fresh
"$IMDE_BIN" build

# Original run.sh, kept here in full for reference:
#
# #!/bin/sh
# set -eu
#
# SCRIPT_DIR=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
# cd "$SCRIPT_DIR"
#
# APP=app/multi_obj_det_demo/boards/g32s107_sk_slt ##
# CFG="$APP/g32s10_v1_multi_obj_det_g32s107_sk_slt_nand_defconfig"  ##
# IMDE_BIN=${IMDE_BIN:-./tools/imde/bin/imde} 
#
# "$IMDE_BIN" use-defconfig "$CFG"
# "$IMDE_BIN" -D "SDK_APP_DIR=$APP" configure --fresh  ##
# "$IMDE_BIN" build
