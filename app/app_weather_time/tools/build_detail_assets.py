#!/usr/bin/env python3
"""Convert the S105 HTML artwork and Noto Sans CJK into embedded LVGL 8 assets."""

import argparse
import ctypes as C
import ctypes.util
from pathlib import Path
import re
import subprocess
import xml.etree.ElementTree as ET


ROOT = Path(__file__).resolve().parents[1]
NS = "http://www.w3.org/2000/svg"
ET.register_namespace("", NS)

# Characters absent from HarmonyOS 20 in the home, alarm and settings
# fixed labels (including the tiles, Settings subpages and Chinese punctuation).
PANEL_CJK_20 = (
    "·–、。与亚仅仪伦俄保储克兰删务华协即右号否启周器址坦型基备复夏失夷委"
    "威媒存孟容密尔尚屏岛巴希幕待德态执扫拜持按掩摩播支敦斯显智朗期末板构架"
    "查校格桑检止正汤泰消添源澳版牙状率瑞电盛码示称稍管约纽络编网罗能腊芯萨"
    "蓝西角计试详请调贝败踪软辑输辨达返迪速配醒钟铃键间闹阿附限除陵页顿预频，："
)


def bind(lib, name, result, *args):
    fn = getattr(lib, name)
    fn.restype, fn.argtypes = result, args
    return fn


class Viewport(C.Structure):
    _fields_ = [(field, C.c_double) for field in ("x", "y", "width", "height")]


def rasterizer():
    cairo = C.CDLL(ctypes.util.find_library("cairo"))
    rsvg = C.CDLL(ctypes.util.find_library("rsvg-2"))
    gobject = C.CDLL(ctypes.util.find_library("gobject-2.0"))
    ptr, num, string = C.c_void_p, C.c_int, C.c_char_p
    writer = C.CFUNCTYPE(num, ptr, ptr, C.c_uint)
    make = bind(cairo, "cairo_image_surface_create", ptr, num, num, num)
    context = bind(cairo, "cairo_create", ptr, ptr)
    flush = bind(cairo, "cairo_surface_flush", None, ptr)
    png_stream = bind(cairo, "cairo_surface_write_to_png_stream", num, ptr, writer, ptr)
    data = bind(cairo, "cairo_image_surface_get_data", ptr, ptr)
    stride = bind(cairo, "cairo_image_surface_get_stride", num, ptr)
    destroy = bind(cairo, "cairo_destroy", None, ptr)
    free = bind(cairo, "cairo_surface_destroy", None, ptr)
    handle_new = bind(rsvg, "rsvg_handle_new_from_data", ptr, string, C.c_size_t, ptr)
    render = bind(rsvg, "rsvg_handle_render_document", num, ptr, ptr, C.POINTER(Viewport), ptr)
    unref = bind(gobject, "g_object_unref", None, ptr)

    def raster(svg, width, height, alpha_only):
        handle = handle_new(svg, len(svg), None)
        if not handle:
            raise ValueError("invalid prototype SVG")
        surface = make(2 if alpha_only else 0, width, height)  # A8 / ARGB32
        cr = context(surface)
        try:
            if not render(handle, cr, Viewport(0, 0, width, height), None):
                raise ValueError("cannot rasterize prototype SVG")
            flush(surface)
            if alpha_only:
                row_bytes = stride(surface)
                raw = C.string_at(data(surface), row_bytes * height)
                return b"".join(raw[y * row_bytes:y * row_bytes + width] for y in range(height))
            png = bytearray()

            @writer
            def write(_closure, chunk, count):
                png.extend(C.string_at(chunk, count))
                return 0

            if png_stream(surface, write, None) != 0:
                raise ValueError("cannot encode artwork")
            return bytes(png)
        finally:
            destroy(cr)
            free(surface)
            unref(handle)

    return raster


def artwork(html):
    svg = ET.fromstring(re.search(r'<svg class="defs".*?</svg>', html, re.S)[0])
    defs = svg.find(f"{{{NS}}}defs")
    symbols = {part.get("id"): part for part in svg.findall(f"{{{NS}}}symbol")}
    raster = rasterizer()
    items = []

    def add(name, source, width, height, *, alpha=False, extra="", transform=None):
        symbol = symbols[source]
        attrs = {"viewBox": symbol.attrib["viewBox"], "width": str(width), "height": str(height)}
        if alpha:
            attrs.update(fill="none", stroke="#fff", color="#fff")
            attrs.update({"stroke-width": "1.65", "stroke-linecap": "round", "stroke-linejoin": "round"})
        out = ET.Element(f"{{{NS}}}svg", attrs)
        out.append(defs)
        group = ET.SubElement(out, f"{{{NS}}}g", {"transform": transform} if transform else {})
        group.extend(symbol)
        if extra:
            group.extend(ET.fromstring(f'<g xmlns="{NS}">{extra}</g>'))
        fmt = "LV_IMG_CF_ALPHA_8BIT" if alpha else "LV_IMG_CF_RAW_ALPHA"
        items.append((name, fmt, width, height, raster(ET.tostring(out), width, height, alpha)))

    # Exact prototype symbols at its CSS size, including the two themed variants.
    for name, source in (("partly", "weather"), ("neon", "neon-weather"),
                         ("mist", "mist-weather"), ("clear", "sun"), ("rain", "rain")):
        add(name, f"art-{source}", 245, 147)

    # Real observations include conditions outside the prototype's three states.
    # Reuse its cloud/oval, with a distinct symbol for each extra condition.
    cloud_art = symbols["art-cloud"] = ET.Element(f"{{{NS}}}symbol", {"viewBox": "0 0 240 150"})
    cloud_art.extend(list(symbols["art-rain"])[:2])
    add("cloud", "art-cloud", 245, 147)
    add("snow", "art-cloud", 245, 147, extra=(
        '<path d="M90 113v12m-5-3 10-6m-10 0 10 6m25-9v12m-5-3 10-6m-10 0 10 6'
        'm25-9v12m-5-3 10-6m-10 0 10 6" fill="none" stroke="#ccecff" stroke-width="2"/>'))
    add("fog", "art-cloud", 245, 147, extra=(
        '<path d="M70 113h98m-88 11h80" stroke="#b2cddd" stroke-width="3" stroke-linecap="round"/>'))
    add("storm", "art-cloud", 245, 147, extra=(
        '<path d="m125 90-20 23h13l-5 16 23-26h-14l7-13Z" fill="#ffd179"/>'))

    for name, source, size in (("sun", "sun", 23), ("partly", "weather", 23), ("rain", "rain", 23),
                               ("pin", "pin", 17), ("back", "home", 17), ("down", "chev", 16)):
        add(f"icon_{name}", f"i-{source}", size, size, alpha=True,
            transform="rotate(90 12 12)" if name == "down" else None)
    cloud_icon = symbols["i-cloud"] = ET.Element(f"{{{NS}}}symbol", {"viewBox": "0 0 24 24"})
    ET.SubElement(cloud_icon, f"{{{NS}}}path", {
        "d": list(symbols["i-rain"])[0].get("d").split("Zm")[0] + "Z",
    })
    for name, extra in (
        ("cloud", ""), ("snow", '<path d="M8 19v2m4-2v2m4-2v2"/>'),
        ("fog", '<path d="M5 19h14M8 22h8"/>'),
        ("storm", '<path d="m12 16-2 3h4l-2 3"/>'),
    ):
        add("icon_" + name, "i-cloud", 23, 23, alpha=True, extra=extra)
    symbols["i-unknown"] = ET.fromstring(f'<symbol xmlns="{NS}" viewBox="0 0 24 24"><path d="M9 12h6"/></symbol>')
    add("icon_unknown", "i-unknown", 23, 23, alpha=True)

    chunks = ['/* Generated by tools/build_detail_assets.py from 105-evb-ui-final.html. */',
              '#include "weather_detail_images_landscape.h"', ""]
    for name, fmt, width, height, data in items:
        chunks.append(f"static const LV_ATTRIBUTE_MEM_ALIGN uint8_t pixels_{name}[] = {{")
        for i in range(0, len(data), 16):
            chunks.append("    " + ", ".join(f"0x{b:02x}" for b in data[i:i + 16]) + ",")
        chunks.extend(("};", f"const lv_img_dsc_t wt_{name} = {{",
                       f"    .header = {{.cf = {fmt}, .w = {width}, .h = {height}}},",
                       f"    .data_size = sizeof(pixels_{name}), .data = pixels_{name},", "};", ""))
    (ROOT / "ui/landscape/weather_detail_images_landscape.c").write_text("\n".join(chunks), encoding="utf-8")


def panel_icons(html):
    svg = ET.fromstring(re.search(r'<svg class="defs".*?</svg>', html, re.S)[0])
    symbols = {part.get("id"): part for part in svg.findall(f"{{{NS}}}symbol")}
    raster = rasterizer()
    icons = dict(alarm=(18, 20, 27, 34), weather=(20, 27), gauge=(20, 27), settings=(20, 27),
                 calendar=(20, 27), timer=(20, 27), grid=(17, 18, 21), home=(17,),
                 wifi=(17,), chev=(17, 18), pin=(17,), add=(18,))
    chunks = ['/* Generated by app_weather_time/tools/build_detail_assets.py from 105-evb-ui-final.html. */',
              '#include "ui_panel_icons_landscape.h"', ""]
    items = []
    for name, sizes in icons.items():
        symbol = symbols[f"i-{name}"]
        for size in sizes:
            out = ET.Element(f"{{{NS}}}svg", {"viewBox": symbol.attrib["viewBox"],
                             "width": str(size), "height": str(size), "fill": "none", "stroke": "#fff",
                             "color": "#fff", "stroke-width": "1.65", "stroke-linecap": "round",
                             "stroke-linejoin": "round"})
            out.extend(symbol)
            data = raster(ET.tostring(out), size, size, True)
            pixels = f"pixels_{name}_{size}"
            items.append((name, size, pixels))
            chunks.append(f"static const LV_ATTRIBUTE_MEM_ALIGN uint8_t {pixels}[] = {{")
            for i in range(0, len(data), 16):
                chunks.append("    " + ", ".join(f"0x{b:02x}" for b in data[i:i + 16]) + ",")
            chunks.extend(("};", ""))
    chunks.extend(("static const struct { ui_panel_icon_t icon; lv_img_dsc_t img; } assets[] = {",))
    for name, size, pixels in items:
        chunks.append(f"    {{UI_PANEL_ICON_{name.upper()}, "
                      f"{{.header = {{.cf = LV_IMG_CF_ALPHA_8BIT, .w = {size}, .h = {size}}}, "
                      f".data_size = sizeof({pixels}), .data = {pixels}}}}},")
    chunks.extend(("};", "", "const lv_img_dsc_t *ui_panel_icon_asset(ui_panel_icon_t icon, unsigned int size)",
                   "{", "    for (unsigned int i = 0; i < sizeof(assets) / sizeof(assets[0]); ++i) {",
                   "        if (assets[i].icon == icon && assets[i].img.header.w == size) {",
                   "            return &assets[i].img;", "        }", "    }", "    return NULL;", "}", ""))
    (ROOT.parent / "common/ui/ui_panel_icon_art_landscape.c").write_text("\n".join(chunks), encoding="utf-8")


def panel_fonts(conv, font):
    output = ROOT.parent / "common/ui/ui_panel_font_82_landscape.c"
    subprocess.run([conv, "--font", str(font), "--size", "82", "--bpp", "4",
                    "--format", "lvgl", "--no-compress", "--no-kerning", "--lv-include", "lvgl.h",
                    "--lv-font-name", "ui_panel_font_82", "--range",
                    "0x20,0x2b,0x2d-0x2e,0x30-0x3a", "-o", str(output)], check=True)
    text = re.sub(r" \* Opts:.*", " * Generated by tools/build_detail_assets.py (Noto Sans CJK SC).",
                  output.read_text(encoding="utf-8"))
    output.write_text(text, encoding="utf-8")

    output = ROOT.parent / "common/ui/ui_panel_font_cjk_20_landscape.c"
    subprocess.run([conv, "--font", str(font), "--size", "20", "--bpp", "4",
                    "--format", "lvgl", "--no-compress", "--no-kerning", "--lv-include", "lvgl.h",
                    "--lv-font-name", "ui_panel_font_cjk_20", "--symbols", "".join(dict.fromkeys(PANEL_CJK_20)),
                    "-o", str(output)], check=True)
    text = re.sub(r" \* Opts:.*",
                  " * Generated by app_weather_time/tools/build_detail_assets.py (Noto Sans CJK SC).\n"
                  " * License: app_weather_time/res/NotoSansCJK-OFL.txt.",
                  output.read_text(encoding="utf-8"))
    output.write_text(text.rstrip() + "\n", encoding="utf-8")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("prototype", type=Path)
    parser.add_argument("noto", type=Path, nargs="?", help="NotoSansCJKsc-Regular.otf")
    parser.add_argument("--converter", default="lv_font_conv")
    parser.add_argument("--panel-icons-only", action="store_true")
    parser.add_argument("--panel-fonts-only", action="store_true")
    args = parser.parse_args()
    html = args.prototype.read_text(encoding="utf-8")
    if args.panel_icons_only:
        panel_icons(html)
        return
    if args.noto is None:
        parser.error("noto is required when generating fonts")
    if args.panel_fonts_only:
        panel_fonts(args.converter, args.noto)
        return
    panel_icons(html)
    panel_fonts(args.converter, args.noto)
    artwork(html)


if __name__ == "__main__":
    main()
