#ifndef UI_CLOCK_STYLE_H
#define UI_CLOCK_STYLE_H

#include "ui_theme_style.h"

#if UI_LANDSCAPE_PANEL_UI

#include "jz_lvgl_widget.h"

#define CLOCK_BG       UI_THEME_BG
#define CLOCK_INK      UI_THEME_INK
#define CLOCK_MUTED    UI_THEME_MUTED
#define CLOCK_ACCENT   UI_THEME_ACCENT
#define CLOCK_TINT     UI_THEME_RAISED
#define CLOCK_TRACK    UI_THEME_LINE
#define CLOCK_ERROR    UI_THEME_ERROR
#define CLOCK_SURFACE  UI_THEME_SURFACE
#define CLOCK_PANEL    UI_THEME_CARD
#define CLOCK_PRIMARY  UI_THEME_ACCENT
#define CLOCK_ON_PRIMARY UI_THEME_ON_ACCENT
#define CLOCK_DANGER   UI_THEME_DANGER

static inline void clock_style_label(lv_obj_t *label)
{
    lv_obj_set_style_text_color(label, lv_color_hex(CLOCK_INK), 0);
}

static inline void clock_style_panel(lv_obj_t *obj)
{
    ui_theme_outline(obj);
}

static inline void clock_style_action(lv_obj_t *button)
{
    lv_obj_set_style_bg_opa(button, LV_OPA_70, LV_STATE_PRESSED);
    lv_obj_set_style_bg_opa(button, LV_OPA_70, LV_STATE_DISABLED);
}

static inline void clock_style_row(lv_obj_t *row)
{
    lv_obj_set_style_bg_opa(row, LV_OPA_TRANSP, 0);
    lv_obj_set_style_radius(row, 0, 0);
    lv_obj_set_style_border_post(row, true, 0);
    lv_obj_set_style_border_side(row, LV_BORDER_SIDE_TOP, 0);
    ui_theme_outline(row);
}

static inline void clock_style_switch(lv_obj_t *toggle)
{
    ui_panel_switch_style(toggle);
}

static inline void clock_style_keyboard(lv_obj_t *keyboard)
{
    jz_lv_keyboard_use_panel_theme(keyboard);
}

static inline void clock_style_keypad(lv_obj_t *keypad)
{
    ui_theme_keys(keypad);
}

static inline void clock_style_repeat(lv_obj_t *dropdown, lv_obj_t *repeat_list)
{
    ui_theme_field(dropdown);
    lv_obj_set_style_text_color(dropdown, lv_color_hex(CLOCK_ACCENT), LV_PART_INDICATOR);
    ui_theme_field(repeat_list);
    lv_obj_set_style_bg_color(repeat_list, lv_color_hex(UI_THEME_ACTION), LV_PART_SELECTED | LV_STATE_CHECKED);
    lv_obj_set_style_bg_color(repeat_list, lv_color_hex(UI_THEME_PRESSED), LV_PART_SELECTED | LV_STATE_PRESSED);
    lv_obj_set_style_text_color(repeat_list, lv_color_hex(CLOCK_INK), LV_PART_SELECTED);
}

static inline void clock_style_name(lv_obj_t *input)
{
    ui_theme_textarea(input);
}

#else

#define CLOCK_BG       0xf0f3fa
#define CLOCK_INK      0x171d2d
#define CLOCK_MUTED    0x566177
#define CLOCK_ACCENT   0x254fc7
#define CLOCK_TINT     0xe3ebff
#define CLOCK_TRACK    0xaab4c6
#define CLOCK_ERROR    0xaa2637
#define CLOCK_SURFACE  0xffffff
#define CLOCK_PANEL    0xffffff
#define CLOCK_PRIMARY  CLOCK_ACCENT
#define CLOCK_ON_PRIMARY 0xffffff
#define CLOCK_DANGER   0xfcecef

static inline void clock_style_label(lv_obj_t *label)
{
    (void)label;
}

static inline void clock_style_panel(lv_obj_t *obj)
{
    (void)obj;
}

static inline void clock_style_action(lv_obj_t *button)
{
    (void)button;
}

static inline void clock_style_row(lv_obj_t *row)
{
    (void)row;
}

static inline void clock_style_switch(lv_obj_t *toggle)
{
    (void)toggle;
}

static inline void clock_style_keyboard(lv_obj_t *keyboard)
{
    (void)keyboard;
}

static inline void clock_style_keypad(lv_obj_t *keypad)
{
    (void)keypad;
}

static inline void clock_style_repeat(lv_obj_t *dropdown, lv_obj_t *repeat_list)
{
    (void)dropdown;
    (void)repeat_list;
}

static inline void clock_style_name(lv_obj_t *input)
{
    (void)input;
}

#endif /* UI_LANDSCAPE_PANEL_UI */

#endif
