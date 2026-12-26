#!/usr/bin/env bash
#
# Fetch and extract the LVGL sources into code/third_party/.
#
# The sources are local-only (not committed to git): run this once before a
# build.  Packages come from the intranet FTP, falling back to GitHub if the
# FTP is unreachable.
#
# Versions: lvgl8 = 8.3.9, lvgl9 = 9.5.0 (matching the Kconfig version choice).
#
# Usage:
#   bash code/middleware/lvgl/get_lvgl_lib.sh          # both versions
#   bash code/middleware/lvgl/get_lvgl_lib.sh lvgl8    # 8.x only
#   bash code/middleware/lvgl/get_lvgl_lib.sh lvgl9    # 9.x only
#
set -euo pipefail

# Try the intranet hostname first, then the same server by IP: some CI agents
# have broken DNS, so the hostname resolves to nothing while the IP still works.
FTP_BASES=(
    "ftp://ingenic_mcu:Mcu123%40ingenic@ftp.ingenic.com.cn/Ingenic-MCU/LVGL"
    "ftp://ingenic_mcu:Mcu123%40ingenic@60.173.195.78/Ingenic-MCU/LVGL"
)
GH_BASE="https://github.com/lvgl/lvgl.git"

HERE="$(cd "$(dirname "$0")" && pwd)"
DST="$HERE/../../third_party"

# Temp dir removed on exit, so a curl/tar/git failure leaves nothing behind.
TMPD=""
cleanup() { [ -n "$TMPD" ] && rm -rf "$TMPD"; return 0; }
trap cleanup EXIT

# fetch <name> <out-dir> <tag> <ftp-package>
fetch() {
    local name="$1" out="$2" tag="$3" pkg="$4"
    local dir="$DST/$out"

    if [ -d "$dir/src" ]; then
        echo "[$name] already present, skip: $dir"
        return 0
    fi

    TMPD="$(mktemp -d)"
    local tmpd="$TMPD"

    mkdir -p "$dir"
    local downloaded=0
    local base
    for base in "${FTP_BASES[@]}"; do
        if curl -fsSL -m 300 -o "$tmpd/$pkg" "$base/$pkg"; then
            downloaded=1
            break
        fi
    done
    if [ "$downloaded" = 1 ]; then
        echo "[$name] extracting $pkg to $dir ..."
        tar -xf "$tmpd/$pkg" -C "$dir" --strip-components=1
    else
        echo "[$name] FTP unavailable, falling back to GitHub ($tag) ..."
        git clone --depth 1 --branch "$tag" "$GH_BASE" "$tmpd/src"
        cp -a "$tmpd/src/." "$dir/"
    fi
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

[ "$want8" = 1 ] && fetch LVGL8 lvgl8 v8.3.9 lvgl.8.39.tar.bz2
[ "$want9" = 1 ] && fetch LVGL9 lvgl9 v9.5.0 lvgl-9.5.0.tar.gz

echo "LVGL sources ready: $DST"
