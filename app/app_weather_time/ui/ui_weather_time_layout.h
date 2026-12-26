#ifndef UI_WEATHER_TIME_LAYOUT_H
#define UI_WEATHER_TIME_LAYOUT_H

#include "lvgl.h"
#include "../src/weather_time_service.h"
#include "../src/weather_time_settings_internal.h"

#define WT_BUTTON_HEIGHT 46

/* Each visible surface owns its labels and timers on the LVGL task. */
typedef struct {
    lv_timer_t *clock_timer;
    lv_timer_t *refresh_notice_timer;
    lv_obj_t *time;
    lv_obj_t *date;
    lv_obj_t *city;
    lv_obj_t *temperature;
    lv_obj_t *weather;
    lv_obj_t *hint;
    lv_obj_t *refresh_button;
    lv_obj_t *refresh_status;
    lv_obj_t *city_button_text;
    const char *refresh_notice;
    bool active;
    bool separate_unit;
    struct wt_panel_display *panel;
    lv_font_t region_font;
    lv_font_t *region_glyphs;
    weather_time_settings_t saved;
} wt_display_t;

typedef struct {
    lv_obj_t *panel;
    lv_obj_t *area;
    lv_obj_t *error;
} wt_city_settings_t;

lv_obj_t *wt_box(lv_obj_t *parent);
void wt_fill(lv_obj_t *obj, uint32_t color, lv_coord_t radius);
lv_obj_t *wt_label(lv_obj_t *parent, const char *text, const lv_font_t *font, uint32_t color);
void wt_update_label(lv_obj_t *label, const char *text);
lv_obj_t *wt_button(lv_obj_t *parent, const char *text, const lv_font_t *font,
                    uint32_t bg, uint32_t fg, lv_event_cb_t callback, void *data);
lv_obj_t *wt_action_row(lv_obj_t *parent);
lv_obj_t *wt_home_label(lv_obj_t *parent, const char *text, const lv_font_t *font, uint32_t color);

wt_display_t *wt_bind_home_card(lv_obj_t *card, lv_event_code_t click_event);
wt_display_t *wt_prepare_page(lv_obj_t *page);
void wt_display_load_font(wt_display_t *display);
void wt_display_start(wt_display_t *display);
void wt_back(lv_event_t *event);
void wt_manual_refresh(lv_event_t *event);
void wt_layout_update_refresh_text(wt_display_t *display, bool busy);
void wt_layout_update_details(wt_display_t *display, const weather_time_snapshot_t *snapshot);
void wt_layout_release_details(wt_display_t *display);

void wt_open_city(lv_event_t *event);
wt_city_settings_t *wt_begin_city_settings(void);
void wt_save_settings(lv_event_t *event);
void wt_show_draft_area(void);
void wt_clear_area(lv_event_t *event);
void wt_open_regions(lv_event_t *event);
void wt_close_settings(lv_event_t *event);

#endif
