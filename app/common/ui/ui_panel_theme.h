#ifndef UI_PANEL_THEME_H
#define UI_PANEL_THEME_H

#include <stdint.h>
#include "lvgl.h"

typedef enum {
    UI_PANEL_NEON,
    UI_PANEL_DARK,
    UI_PANEL_WARM,
    UI_PANEL_MIST,
    UI_PANEL_THEME_COUNT,
} ui_panel_theme_id_t;

typedef struct {
    uint32_t bg, surface, card, raised, highlight, action, pressed, line;
    uint32_t ink, muted, accent, on_accent, error, danger;
    uint32_t weather, weather_line, weather_accent;
    lv_coord_t radius;
} ui_panel_palette_t;

LV_FONT_DECLARE(ui_panel_font_82)

/* Theme state belongs to the GUI task. Returning to a page never resets it. */
ui_panel_theme_id_t ui_panel_theme_get(void);
void ui_panel_theme_set(ui_panel_theme_id_t id);
const ui_panel_palette_t *ui_panel_palette(void);
const ui_panel_palette_t *ui_panel_palette_for(ui_panel_theme_id_t id);
const char *ui_panel_theme_name(ui_panel_theme_id_t id);

lv_obj_t *ui_panel_box(lv_obj_t *parent);
lv_obj_t *ui_panel_label(lv_obj_t *parent, const char *text, const lv_font_t *font,
                         uint32_t color);
void ui_panel_surface(lv_obj_t *obj, uint32_t fill, uint32_t edge);
void ui_panel_switch_style(lv_obj_t *obj);

#endif
