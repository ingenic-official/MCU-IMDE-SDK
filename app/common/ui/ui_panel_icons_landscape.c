#include "ui_panel_icons_landscape.h"

typedef struct {
    uint32_t tone, edge, bg;
} panel_badge_colors_t;

/* Shortcut icon, border and badge background, as defined in the prototype. */
static const panel_badge_colors_t colors[UI_PANEL_THEME_COUNT][UI_PANEL_ICON_GRID] = {
    [UI_PANEL_NEON] = {
        {0x79ead7, 0x316359, 0x142e32},
        {0x7feadf, 0x32675f, 0x193639}, {0xbaabff, 0x564a81, 0x2d284f},
        {0x81c9ff, 0x3b6080, 0x1e3650}, {0xabddb0, 0x3e644e, 0x243d36},
        {0xe8b9f4, 0x6b4e7c, 0x432f50}, {0xaff5e6, 0x3d716a, 0x1d4243},
    },
    [UI_PANEL_DARK] = {
        {0x8ae1c9, 0x2b4f57, 0x1b3540},
        {0x92c0ff, 0x2d4a6f, 0x213a58}, {0xffcc73, 0x655134, 0x43392e},
        {0x88e4c9, 0x295050, 0x1a3a3b}, {0xc2b6ff, 0x4a3e67, 0x322c4e},
        {0xf0afd7, 0x694363, 0x4b314c}, {0x8bcfe6, 0x345972, 0x233c51},
    },
    [UI_PANEL_WARM] = {
        {0x236658, 0xbdcec5, 0xdcebe4},
        {0x3265a0, 0xb9cbe0, 0xe1ecfa}, {0x8f5b1c, 0xe8d3aa, 0xf9ecd1},
        {0x236859, 0xb5d5c6, 0xdceee4}, {0x624f9b, 0xd5c8e8, 0xeee5f8},
        {0x904d77, 0xe4c1d7, 0xf6e6ef}, {0x306d87, 0xbdd7e4, 0xe0eff5},
    },
    [UI_PANEL_MIST] = {
        {0x674588, 0xd8c2e7, 0xede0f5},
        {0x6945a0, 0xd9c8ee, 0xeddefb}, {0x9a4c6a, 0xebcad6, 0xfae4ed},
        {0x36695e, 0xcce2dc, 0xe5f2ed}, {0x665395, 0xd9d1ef, 0xede7fa},
        {0x93476e, 0xeac5d9, 0xfae6f0}, {0x41628c, 0xcedcf1, 0xe8effc},
    },
};

lv_obj_t *ui_panel_icon(lv_obj_t *parent, ui_panel_icon_t icon, uint32_t color, unsigned int size)
{
    lv_obj_t *img = lv_img_create(parent);
    lv_img_set_src(img, ui_panel_icon_asset(icon, size));
    lv_obj_set_style_img_recolor(img, lv_color_hex(color), 0);
    lv_obj_set_style_img_recolor_opa(img, LV_OPA_COVER, 0);
    return img;
}

static const panel_badge_colors_t *panel_badge_colors(ui_panel_icon_t icon)
{
    return &colors[ui_panel_theme_get()][icon > UI_PANEL_ICON_NONE && icon < UI_PANEL_ICON_GRID ?
                                        icon : UI_PANEL_ICON_NONE];
}

static void panel_badge_refresh(lv_event_t *event)
{
    lv_obj_t *badge = lv_event_get_target(event);
    const ui_panel_icon_t icon = (ui_panel_icon_t)(uintptr_t)lv_event_get_user_data(event);
    const panel_badge_colors_t *c = panel_badge_colors(icon);
    const ui_panel_theme_id_t id = ui_panel_theme_get();
    const lv_coord_t size = lv_obj_get_width(badge);
    ui_panel_surface(badge, c->bg, c->edge);
    lv_obj_set_style_radius(badge, id == UI_PANEL_MIST ? LV_RADIUS_CIRCLE :
                           size >= 60 ? 17 : size <= 34 || id == UI_PANEL_NEON ? 9 : 13, 0);
    lv_obj_set_style_img_recolor(lv_obj_get_child(badge, 0), lv_color_hex(c->tone), 0);
}

lv_obj_t *ui_panel_badge(lv_obj_t *parent, ui_panel_icon_t icon, lv_coord_t size, lv_coord_t art_size)
{
    const ui_panel_theme_id_t theme = ui_panel_theme_get();
    const panel_badge_colors_t *c = panel_badge_colors(icon);
    lv_obj_t *badge = ui_panel_box(parent);
    ui_panel_surface(badge, c->bg, c->edge);
    lv_obj_set_size(badge, size, size);
    lv_obj_set_style_radius(badge, theme == UI_PANEL_MIST ? LV_RADIUS_CIRCLE :
                           size >= 60 ? 17 : size <= 34 || theme == UI_PANEL_NEON ? 9 : 13, 0);
    lv_obj_center(ui_panel_icon(badge, icon, c->tone, art_size));
    lv_obj_add_event_cb(badge, panel_badge_refresh, LV_EVENT_REFRESH, (void *)(uintptr_t)icon);
    return badge;
}

uint32_t ui_panel_eyebrow(void)
{
    static const uint32_t value[] = {0x83d0c7, 0x9db7d7, 0x526f8c, 0x795e90};
    return value[ui_panel_theme_get()];
}

uint32_t ui_panel_arrow_color(void)
{
    static const uint32_t value[] = {0x9bd6d5, 0xa3b9d8, 0x467198, 0x7d5b9c};
    return value[ui_panel_theme_get()];
}
