#ifndef UI_WEATHER_TIME_STYLE_H
#define UI_WEATHER_TIME_STYLE_H

#include "ui_theme_style.h"

#if UI_LANDSCAPE_PANEL_UI

#define WT_BG       UI_THEME_BG
#define WT_INK      UI_THEME_INK
#define WT_MUTED    UI_THEME_MUTED
#define WT_TINT     UI_THEME_RAISED
#define WT_ACCENT   UI_THEME_ACCENT
#define WT_PANEL    UI_THEME_CARD
#define WT_PRIMARY  UI_THEME_ACCENT
#define WT_ON_PRIMARY UI_THEME_ON_ACCENT
#define WT_ERROR    UI_THEME_ERROR

static inline void wt_style_modal(lv_obj_t *panel)
{
    ui_theme_outline(panel);
}

static inline void wt_style_overlay(lv_obj_t *overlay)
{
    lv_obj_set_style_bg_color(overlay, lv_color_black(), 0);
    lv_obj_set_style_bg_opa(overlay, LV_OPA_50, 0);
}

#else

#define WT_BG       0xf0f2eb
#define WT_INK      0x20372f
#define WT_MUTED    0x4c6358
#define WT_TIME_BG  0xe1ebe2
#define WT_TINT     0xdcebe2
#define WT_ACCENT   0x24513e
#define WT_LINE     0xcddbd1
#define WT_SURFACE  0xffffff
#define WT_PANEL    0xffffff
#define WT_PRIMARY  WT_ACCENT
#define WT_ON_PRIMARY 0xffffff
#define WT_ERROR    0x9b332c

static inline void wt_style_modal(lv_obj_t *panel)
{
    (void)panel;
}

static inline void wt_style_overlay(lv_obj_t *overlay)
{
    lv_obj_set_style_bg_color(overlay, lv_color_hex(WT_INK), 0);
    lv_obj_set_style_bg_opa(overlay, LV_OPA_40, 0);
}

#endif /* UI_LANDSCAPE_PANEL_UI */

#endif
