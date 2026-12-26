#ifndef UI_PANEL_ICONS_LANDSCAPE_H
#define UI_PANEL_ICONS_LANDSCAPE_H

#include "ui_panel_theme.h"

typedef enum {
    UI_PANEL_ICON_NONE,
    UI_PANEL_ICON_ALARM, UI_PANEL_ICON_WEATHER, UI_PANEL_ICON_GAUGE,
    UI_PANEL_ICON_SETTINGS, UI_PANEL_ICON_CALENDAR, UI_PANEL_ICON_TIMER,
    UI_PANEL_ICON_GRID, UI_PANEL_ICON_HOME, UI_PANEL_ICON_WIFI,
    UI_PANEL_ICON_CHEV, UI_PANEL_ICON_PIN, UI_PANEL_ICON_ADD,
    UI_PANEL_ICON_COUNT,
} ui_panel_icon_t;

const lv_img_dsc_t *ui_panel_icon_asset(ui_panel_icon_t icon, unsigned int size);
lv_obj_t *ui_panel_icon(lv_obj_t *parent, ui_panel_icon_t icon, uint32_t color, unsigned int size);
lv_obj_t *ui_panel_badge(lv_obj_t *parent, ui_panel_icon_t icon, lv_coord_t size, lv_coord_t art_size);
uint32_t ui_panel_eyebrow(void);
uint32_t ui_panel_arrow_color(void);

#endif
