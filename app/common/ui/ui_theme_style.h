#ifndef UI_THEME_STYLE_H
#define UI_THEME_STYLE_H

#include "ui_config.h"
#include "ui_panel_theme.h"

/* Existing landscape widgets read the same palette as the panel. */
#define UI_THEME_BG          (ui_panel_palette()->bg)
#define UI_THEME_SURFACE     (ui_panel_palette()->surface)
#define UI_THEME_CARD        (ui_panel_palette()->card)
#define UI_THEME_RAISED      (ui_panel_palette()->raised)
#define UI_THEME_HIGHLIGHT   (ui_panel_palette()->highlight)
#define UI_THEME_ACTION      (ui_panel_palette()->action)
#define UI_THEME_PRESSED     (ui_panel_palette()->pressed)
#define UI_THEME_LINE        (ui_panel_palette()->line)
#define UI_THEME_INK         (ui_panel_palette()->ink)
#define UI_THEME_MUTED       (ui_panel_palette()->muted)
#define UI_THEME_ACCENT      (ui_panel_palette()->accent)
#define UI_THEME_ON_ACCENT   (ui_panel_palette()->on_accent)
#define UI_THEME_ERROR       (ui_panel_palette()->error)
#define UI_THEME_DANGER      (ui_panel_palette()->danger)

static inline void ui_theme_outline(lv_obj_t *obj)
{
    lv_obj_set_style_border_color(obj, lv_color_hex(UI_THEME_LINE), 0);
    lv_obj_set_style_border_width(obj, 1, 0);
}

static inline void ui_theme_field(lv_obj_t *obj)
{
    ui_theme_outline(obj);
    lv_obj_set_style_radius(obj, 12, 0);
    lv_obj_set_style_bg_color(obj, lv_color_hex(UI_THEME_BG), 0);
    lv_obj_set_style_text_color(obj, lv_color_hex(UI_THEME_INK), 0);
    lv_obj_set_style_border_color(obj, lv_color_hex(UI_THEME_ACCENT), LV_STATE_FOCUSED);
}

static inline void ui_theme_textarea(lv_obj_t *obj)
{
    ui_theme_field(obj);
    lv_obj_set_style_text_color(obj, lv_color_hex(UI_THEME_MUTED), LV_PART_TEXTAREA_PLACEHOLDER);
    lv_obj_set_style_border_color(obj, lv_color_hex(UI_THEME_ACCENT), LV_PART_CURSOR);
}

static inline void ui_theme_keys(lv_obj_t *obj)
{
    lv_obj_set_style_bg_color(obj, lv_color_hex(UI_THEME_RAISED), LV_PART_ITEMS);
    lv_obj_set_style_text_color(obj, lv_color_hex(UI_THEME_INK), LV_PART_ITEMS);
    lv_obj_set_style_bg_color(obj, lv_color_hex(UI_THEME_PRESSED), LV_PART_ITEMS | LV_STATE_PRESSED);
    lv_obj_set_style_text_color(obj, lv_color_hex(UI_THEME_INK), LV_PART_ITEMS | LV_STATE_PRESSED);
}

#endif /* UI_THEME_STYLE_H */
