#ifndef UI_PANEL_PAINT_LANDSCAPE_H
#define UI_PANEL_PAINT_LANDSCAPE_H

#include "ui_panel_theme.h"

typedef enum {
    UI_PANEL_PAINT_PAGE,
    UI_PANEL_PAINT_CLOCK,
    UI_PANEL_PAINT_WEATHER,
    UI_PANEL_PAINT_CARD,
    UI_PANEL_PAINT_ALARM,
} ui_panel_paint_t;

/* Apply after setting the object's background and border. */
void ui_panel_paint(lv_obj_t *obj, ui_panel_paint_t paint);

#endif
