#ifndef UI_CLOCK_LAYOUT_H
#define UI_CLOCK_LAYOUT_H

#include "lvgl.h"

typedef struct {
    lv_obj_t *list_parent;
    lv_obj_t *summary;
    lv_obj_t *summary_time;
    lv_obj_t *alarm_count;
    lv_obj_t *add;
} clock_layout_t;

lv_obj_t *clock_box(lv_obj_t *parent);
lv_obj_t *clock_label(lv_obj_t *parent, const char *text, const lv_font_t *font);
lv_obj_t *clock_action(lv_obj_t *parent, const char *text, lv_event_cb_t cb,
                       lv_coord_t width, uint32_t bg, uint32_t fg);
void clock_layout_create(lv_obj_t *page, clock_layout_t *layout,
                         lv_event_cb_t back_clicked, lv_event_cb_t add_clicked);
void clock_layout_update_add(lv_obj_t *add, bool full);
void clock_layout_add_edit_chevron(lv_obj_t *edit);

#endif
