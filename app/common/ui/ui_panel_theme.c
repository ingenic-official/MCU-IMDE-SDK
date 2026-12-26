#include "ui_config.h"
#include "ui_panel_theme.h"

static const ui_panel_palette_t s_palettes[UI_PANEL_THEME_COUNT] = {
    [UI_PANEL_NEON] = {
        .bg = 0x081117, .surface = 0x10232d, .card = 0x142d35, .raised = 0x193639,
        .highlight = 0x1f4245, .action = 0x11252e, .pressed = 0x1c3943, .line = 0x34535f,
        .ink = 0xe7faf9, .muted = 0xb1cbd6, .accent = 0x92f5df, .on_accent = 0x102729,
        .error = 0xffb0b9, .danger = 0x49303b,
        .weather = 0x241f43, .weather_line = 0x4a4778, .weather_accent = 0xac97f1,
        .radius = 13,
    },
    [UI_PANEL_DARK] = {
        .bg = 0x0c1421, .surface = 0x172337, .card = 0x1b283c, .raised = 0x253b59,
        .highlight = 0x264463, .action = 0x20334c, .pressed = 0x31547b, .line = 0x354961,
        .ink = 0xf3f7ff, .muted = 0xa5b7d0, .accent = 0x92bfff, .on_accent = 0x14243a,
        .error = 0xffacb4, .danger = 0x4b2b43,
        .weather = 0x1e3b5a, .weather_line = 0x39607f, .weather_accent = 0xffcd77,
        .radius = 20,
    },
    [UI_PANEL_WARM] = {
        .bg = 0xf2eee5, .surface = 0xfaf7ef, .card = 0xfffdf8, .raised = 0xe3eee8,
        .highlight = 0xe0ebf4, .action = 0xf6f0e6, .pressed = 0xe1eaf0, .line = 0xd3ccbf,
        .ink = 0x25364b, .muted = 0x475d73, .accent = 0x315e88, .on_accent = 0xffffff,
        .error = 0x9b4047, .danger = 0xf3dfe0,
        .weather = 0xdbeaf6, .weather_line = 0xacc9db, .weather_accent = 0xa96a21,
        .radius = 20,
    },
    [UI_PANEL_MIST] = {
        .bg = 0xf2e9f6, .surface = 0xf9f2fb, .card = 0xfffaff, .raised = 0xf1e0f5,
        .highlight = 0xe7ddf4, .action = 0xf2e8f8, .pressed = 0xe9d9f2, .line = 0xddcee8,
        .ink = 0x3d2b4e, .muted = 0x5d4a6a, .accent = 0x6d4d9b, .on_accent = 0xffffff,
        .error = 0x9b4061, .danger = 0xf5dce9,
        .weather = 0xeedff6, .weather_line = 0xd4b8de, .weather_accent = 0xdc9dbd,
        .radius = 25,
    },
};

static ui_panel_theme_id_t s_theme;

ui_panel_theme_id_t ui_panel_theme_get(void)
{
    return s_theme;
}

void ui_panel_theme_set(ui_panel_theme_id_t id)
{
    if ((unsigned int)id < UI_PANEL_THEME_COUNT) {
        s_theme = id;
    }
}

const ui_panel_palette_t *ui_panel_palette(void)
{
    return &s_palettes[s_theme];
}

const ui_panel_palette_t *ui_panel_palette_for(ui_panel_theme_id_t id)
{
    return &s_palettes[(unsigned int)id < UI_PANEL_THEME_COUNT ? id : UI_PANEL_NEON];
}

const char *ui_panel_theme_name(ui_panel_theme_id_t id)
{
    static const char *const names[] = {
#ifdef CONFIG_APPLICATION_LANGUAGE_EN
        "Neon", "Deep blue", "Warm white", "Mist",
#else
        "霓光青", "深蓝", "暖白", "雾紫",
#endif
    };
    return (unsigned int)id < UI_PANEL_THEME_COUNT ? names[id] : "";
}

lv_obj_t *ui_panel_box(lv_obj_t *parent)
{
    lv_obj_t *obj = lv_obj_create(parent);
    lv_obj_remove_style_all(obj);
    lv_obj_clear_flag(obj, LV_OBJ_FLAG_SCROLLABLE | LV_OBJ_FLAG_CLICKABLE);
    return obj;
}

lv_obj_t *ui_panel_label(lv_obj_t *parent, const char *text, const lv_font_t *font,
                         uint32_t color)
{
    lv_obj_t *label = lv_label_create(parent);
    lv_obj_set_style_text_font(label, font, 0);
    lv_obj_set_style_text_color(label, lv_color_hex(color), 0);
    lv_label_set_text(label, text);
    return label;
}

void ui_panel_surface(lv_obj_t *obj, uint32_t fill, uint32_t edge)
{
    lv_obj_set_style_bg_color(obj, lv_color_hex(fill), 0);
    lv_obj_set_style_bg_opa(obj, LV_OPA_COVER, 0);
    lv_obj_set_style_border_color(obj, lv_color_hex(edge), 0);
    lv_obj_set_style_border_width(obj, 1, 0);
    lv_obj_set_style_radius(obj, ui_panel_palette()->radius, 0);
}

void ui_panel_switch_style(lv_obj_t *obj)
{
    static const uint32_t tones[UI_PANEL_THEME_COUNT][5] = {
        {0x33445b, 0x5a6d86, 0xcbd5e3, 0x77dbca, 0x102729},
        {0x33445b, 0x5a6d86, 0xcbd5e3, 0x73b4f0, 0x102338},
        {0xe6ded1, 0xb7ac9c, 0x65788c, 0x3d709d, 0xfff9ef},
        {0xe9dfed, 0xc3afd0, 0x82738f, 0x805aaf, 0xfff9ff},
    };
    const uint32_t *c = tones[ui_panel_theme_get()];
    lv_obj_set_style_bg_color(obj, lv_color_hex(c[0]), LV_PART_MAIN);
    lv_obj_set_style_border_color(obj, lv_color_hex(c[1]), LV_PART_MAIN);
    lv_obj_set_style_border_width(obj, 1, LV_PART_MAIN);
    lv_obj_set_style_bg_color(obj, lv_color_hex(c[2]), LV_PART_KNOB);
    lv_obj_set_style_bg_color(obj, lv_color_hex(c[3]), LV_PART_INDICATOR | LV_STATE_CHECKED);
    lv_obj_set_style_bg_color(obj, lv_color_hex(c[4]), LV_PART_KNOB | LV_STATE_CHECKED);
}
