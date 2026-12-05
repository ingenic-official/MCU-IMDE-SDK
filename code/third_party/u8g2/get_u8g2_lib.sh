#!/usr/bin/env bash
#
# Fetch the pinned u8g2 sources used by the SDK adapter.
#
# Only the core files required by the SSD1306 I2C port are downloaded. In
# particular, the upstream 39 MiB csrc/u8g2_fonts.c is intentionally excluded;
# The SDK ships a generated public-domain 5x7 ASCII font instead.
#
set -euo pipefail

U8G2_VERSION="2.37.1"
HERE="$(cd "$(dirname "$0")" && pwd)"
DEST="${HERE}"
CSRC="${DEST}/csrc"

mkdir -p "${CSRC}"

SOURCE_FILES=(
    u8g2.h
    u8x8.h
    u8g2_arc.c
    u8g2_bitmap.c
    u8g2_box.c
    u8g2_buffer.c
    u8g2_circle.c
    u8g2_cleardisplay.c
    u8g2_d_memory.c
    u8g2_d_setup.c
    u8g2_font.c
    u8g2_hvline.c
    u8g2_intersection.c
    u8g2_kerning.c
    u8g2_line.c
    u8g2_ll_hvline.c
    u8g2_polygon.c
    u8g2_setup.c
    u8x8_8x8.c
    u8x8_byte.c
    u8x8_cad.c
    u8x8_display.c
    u8x8_gpio.c
    u8x8_setup.c
    u8x8_d_ssd1306_128x64_noname.c
)

BASES=(
    "https://fastly.jsdelivr.net/gh/olikraus/u8g2@${U8G2_VERSION}"
    "https://cdn.jsdelivr.net/gh/olikraus/u8g2@${U8G2_VERSION}"
    "https://raw.githubusercontent.com/olikraus/u8g2/${U8G2_VERSION}"
)

fetch_file() {
    local rel="$1"
    local out="$2"
    local base
    local tmp="${out}.tmp.$$"

    if [ -s "${out}" ]; then
        return 0
    fi

    rm -f "${tmp}"
    for base in "${BASES[@]}"; do
        if curl -fsSL --retry 1 --connect-timeout 10 --max-time 90 \
            --speed-limit 1024 --speed-time 20 -o "${tmp}" "${base}/${rel}"; then
            mv "${tmp}" "${out}"
            echo "u8g2: fetched ${rel}"
            return 0
        fi
    done

    rm -f "${tmp}"
    echo "u8g2: failed to fetch ${rel}" >&2
    return 1
}

for file in "${SOURCE_FILES[@]}"; do
    fetch_file "csrc/${file}" "${CSRC}/${file}"
done

fetch_file "LICENSE" "${DEST}/LICENSE"
printf '%s\n' "${U8G2_VERSION}" >"${DEST}/VERSION"

echo "u8g2 ${U8G2_VERSION} sources ready: ${DEST}"
