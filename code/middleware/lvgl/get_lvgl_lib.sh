#!/usr/bin/env bash
#
# Fetch and extract the LVGL sources into code/third_party/.
#
# The sources are local-only (not committed to git): run this once before a
# build. Sources are fetched from the matching public GitHub tag.
#
# Versions: lvgl8 = 8.3.9, lvgl9 = 9.5.0 (matching the Kconfig version choice).
#
# Usage:
#   bash code/middleware/lvgl/get_lvgl_lib.sh          # both versions
#   bash code/middleware/lvgl/get_lvgl_lib.sh lvgl8    # 8.x only
#   bash code/middleware/lvgl/get_lvgl_lib.sh lvgl9    # 9.x only
#
set -euo pipefail

GH_BASE="https://github.com/lvgl/lvgl.git"

HERE="$(cd "$(dirname "$0")" && pwd)"
DST="$HERE/../../third_party"

# Temp dir removed on exit, so a curl/tar/git failure leaves nothing behind.
TMPD=""
cleanup() { [ -n "$TMPD" ] && rm -rf "$TMPD"; return 0; }
trap cleanup EXIT

# fetch <name> <out-dir> <tag>
fetch() {
    local name="$1" out="$2" tag="$3"
    local dir="$DST/$out"

    if [ -d "$dir/src" ]; then
        echo "[$name] already present, skip: $dir"
        return 0
    fi

    TMPD="$(mktemp -d)"
    local tmpd="$TMPD"

    mkdir -p "$dir"
    echo "[$name] fetching from GitHub ($tag) ..."
    git clone --depth 1 --branch "$tag" "$GH_BASE" "$tmpd/src"
    cp -a "$tmpd/src/." "$dir/"
    rm -rf "$TMPD"
    TMPD=""
    echo "[$name] done: $dir ($tag)"
}

# No args: fetch both versions.  With args: fetch only the requested ones
# (CMake calls this with the version selected in Kconfig).
want8=1
want9=1
if [ "$#" -gt 0 ]; then
    want8=0
    want9=0
    for arg in "$@"; do
        case "$arg" in
            lvgl8|8|v8) want8=1 ;;
            lvgl9|9|v9) want9=1 ;;
            *) echo "unknown version argument: $arg (expected lvgl8 / lvgl9)" >&2; exit 2 ;;
        esac
    done
fi

[ "$want8" = 1 ] && fetch LVGL8 lvgl8 v8.3.9
[ "$want9" = 1 ] && fetch LVGL9 lvgl9 v9.5.0

echo "LVGL sources ready: $DST"
