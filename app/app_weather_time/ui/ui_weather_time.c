#include "im_config.h"
#include "ui_weather_time.h"

#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "im_log.h"
#include "im_time_service.h"
#include "jz_lvgl_widget.h"
#include "lv_port_lvgl_mutex.h"
#include "ui_common.h"
#include "ui_config.h"
#include "ui_language_weather_time.h"
#include "../src/weather_time_regions.h"
#include "ui_weather_time_layout.h"
#include "ui_weather_time_style.h"

#define WT_REFRESH_NOTICE_MS  3000U

#define WT_REGION_FONT_PATH "S:/weather_time/region_glyphs_16.bin"

static wt_display_t s_home_display;
static struct {
    wt_display_t display;
    lv_obj_t *page;
    lv_obj_t *overlay;
    wt_city_settings_t settings;
    lv_obj_t *region_panel;
    lv_obj_t *region_list;
    lv_obj_t *region_title;
    lv_obj_t *region_use_current;
    weather_time_regions_t regions;
    weather_time_region_t branch[2];
    unsigned int depth;
    weather_time_settings_t draft;
    bool choose_city_directly;
} s_view;

lv_obj_t *wt_box(lv_obj_t *parent)
{
    lv_obj_t *obj = lv_obj_create(parent);
    lv_obj_remove_style_all(obj);
    lv_obj_clear_flag(obj, LV_OBJ_FLAG_SCROLLABLE | LV_OBJ_FLAG_CLICKABLE);
    return obj;
}

void wt_fill(lv_obj_t *obj, uint32_t color, lv_coord_t radius)
{
    lv_obj_set_style_bg_color(obj, lv_color_hex(color), 0);
    lv_obj_set_style_bg_opa(obj, LV_OPA_COVER, 0);
    lv_obj_set_style_radius(obj, radius, 0);
}

lv_obj_t *wt_label(lv_obj_t *parent, const char *text, const lv_font_t *font, uint32_t color)
{
    lv_obj_t *label = lv_label_create(parent);
    lv_obj_set_style_text_font(label, font, 0);
    lv_obj_set_style_text_color(label, lv_color_hex(color), 0);
    lv_label_set_text(label, text);
    return label;
}

void wt_update_label(lv_obj_t *label, const char *text)
{
    if (label != NULL && strcmp(lv_label_get_text(label), text) != 0) {
        lv_label_set_text(label, text);
    }
}

lv_obj_t *wt_button(lv_obj_t *parent, const char *text, const lv_font_t *font,
                    uint32_t bg, uint32_t fg, lv_event_cb_t callback, void *data)
{
    lv_obj_t *button = lv_btn_create(parent);
    lv_obj_remove_style_all(button);
    wt_fill(button, bg, 12);
    lv_obj_set_style_bg_opa(button, LV_OPA_70, LV_STATE_PRESSED);
    lv_obj_set_size(button, 116, WT_BUTTON_HEIGHT);
    lv_obj_center(wt_label(button, text, font, fg));
    lv_obj_add_event_cb(button, callback, LV_EVENT_CLICKED, data);
    return button;
}

static void wt_refresh_time(wt_display_t *display)
{
    static const char *const days[] = {
        UI_WEATHER_DAY_SUN, UI_WEATHER_DAY_MON, UI_WEATHER_DAY_TUE, UI_WEATHER_DAY_WED,
        UI_WEATHER_DAY_THU, UI_WEATHER_DAY_FRI, UI_WEATHER_DAY_SAT,
    };
    struct tm now;
    char time[24];
    char date[80];

    if (display->time == NULL && display->date == NULL) {
        return;
    }
    if (im_time_get_local_tm(&now) != IM_OK ||
        (unsigned int)now.tm_wday >= 7U) {
        wt_update_label(display->time, "--:--");
        wt_update_label(display->date, UI_WEATHER_SET_SYSTEM_TIME);
        return;
    }

    snprintf(time, sizeof(time), "%02d:%02d", now.tm_hour, now.tm_min);
    snprintf(date, sizeof(date), UI_WEATHER_DATE_FMT,
             now.tm_mon + 1, now.tm_mday, days[now.tm_wday]);
    wt_update_label(display->time, time);
    wt_update_label(display->date, date);
}

static void wt_set_refresh_busy(lv_obj_t *button, bool busy)
{
    if (button == NULL) {
        return;
    }
    if (busy) {
        lv_obj_add_state(button, LV_STATE_DISABLED);
    } else {
        lv_obj_clear_state(button, LV_STATE_DISABLED);
    }
}

static const char *wt_manual_refresh_notice(weather_time_request_result_t result)
{
    switch (result) {
    case WEATHER_REQUEST_STARTED: return UI_WEATHER_REFRESH_STARTED;
    case WEATHER_REQUEST_NO_CITY: return UI_WEATHER_CHOOSE_CITY_HINT;
    case WEATHER_REQUEST_NO_NETWORK: return UI_WEATHER_REFRESH_NO_NETWORK;
    case WEATHER_REQUEST_WAITING_FOR_NETWORK: return UI_WEATHER_REFRESH_WAIT_NET;
    case WEATHER_REQUEST_START_FAILED: return UI_WEATHER_REFRESH_START_FAIL;
    default: return NULL;
    }
}

static void wt_clear_refresh_notice(wt_display_t *display)
{
    if (display->refresh_notice_timer != NULL) {
        lv_timer_del(display->refresh_notice_timer);
        display->refresh_notice_timer = NULL;
    }
    display->refresh_notice = NULL;
}

static void wt_refresh_feedback(wt_display_t *display, bool busy, const char *hint)
{
    if (display->refresh_button != NULL) {
        if (busy) {
            wt_clear_refresh_notice(display);
        }
        wt_set_refresh_busy(display->refresh_button, busy);
        wt_layout_update_refresh_text(display, busy);
    }
    wt_update_label(display->hint, display->refresh_notice != NULL ? display->refresh_notice : hint);
}

static void wt_render_weather(wt_display_t *display)
{
    const weather_time_settings_t *settings = &display->saved;
    weather_time_snapshot_t snapshot;
    char text[112];
    char hint[32] = "";

    if (settings->area_code == 0U || settings->area_name[0] == '\0') {
        if (display->temperature != NULL) {
            wt_update_label(display->temperature, "--");
            wt_update_label(display->weather, "");
        } else {
            wt_update_label(display->weather, "--");
        }
        wt_refresh_feedback(display, false, UI_WEATHER_CHOOSE_CITY_HINT);
        wt_layout_update_details(display, NULL);
        return;
    }

    weather_time_service_get_snapshot(&snapshot);
    if (snapshot.area_code != settings->area_code) {
        snapshot = (weather_time_snapshot_t){0};
    }
    if (snapshot.conditions.temperature[0] != '\0') {
        if (display->temperature != NULL) {
            (void)snprintf(text, sizeof(text), "%s%s", snapshot.conditions.temperature,
                           display->separate_unit ? "" : "°C");
            wt_update_label(display->temperature, text);
            wt_update_label(display->weather, snapshot.conditions.description);
        } else {
            (void)snprintf(text, sizeof(text), "%s°C  ·  %s",
                           snapshot.conditions.temperature, snapshot.conditions.description);
            wt_update_label(display->weather, text);
        }
        if (snapshot.conditions.humidity[0] != '\0') {
            (void)snprintf(hint, sizeof(hint), UI_WEATHER_HUMIDITY_FMT,
                           snapshot.conditions.humidity);
        } else {
            (void)snprintf(hint, sizeof(hint), "%s", UI_WEATHER_HUMIDITY_UNKNOWN);
        }
    } else {
        if (display->temperature != NULL) {
            wt_update_label(display->temperature, "--");
        }
        wt_update_label(display->weather, UI_WEATHER_NO_DATA);
    }
    wt_refresh_feedback(display, snapshot.weather_fetch_in_progress, hint);
    wt_layout_update_details(display, &snapshot);
}

static void wt_refresh_notice_expired(lv_timer_t *timer)
{
    wt_display_t *display = timer->user_data;
    display->refresh_notice_timer = NULL;
    display->refresh_notice = NULL;
    wt_render_weather(display);
}

void wt_manual_refresh(lv_event_t *event)
{
    wt_display_t *display = lv_event_get_user_data(event);
    const weather_time_request_result_t result = weather_time_service_refresh();

    wt_clear_refresh_notice(display);
    display->refresh_notice = wt_manual_refresh_notice(result);
    if (display->refresh_notice != NULL) {
        display->refresh_notice_timer = lv_timer_create(wt_refresh_notice_expired, WT_REFRESH_NOTICE_MS, display);
        if (display->refresh_notice_timer != NULL) {
            lv_timer_set_repeat_count(display->refresh_notice_timer, 1);
        }
    }
    wt_render_weather(display);
}

static void wt_refresh_weather_card(wt_display_t *display)
{
    const bool has_city = display->saved.area_code != 0U;
    wt_update_label(display->city, has_city ? display->saved.area_name : UI_WEATHER_NO_CITY);
    wt_update_label(display->city_button_text, has_city ? display->saved.area_name : UI_WEATHER_SET_CITY);
    wt_render_weather(display);
}

static void wt_clock_tick(lv_timer_t *timer)
{
    wt_refresh_time(timer->user_data);
}

static void wt_render_active_weather(void *arg)
{
    (void)arg;
    if (s_home_display.active) {
        wt_render_weather(&s_home_display);
    }
    if (s_view.display.active) {
        wt_render_weather(&s_view.display);
    }
}

static void wt_weather_changed(void)
{
    /* The worker posts an update; LVGL renders only views that still exist. */
    lv_port_lvgl_mutex_lock();
    if (lv_async_call(wt_render_active_weather, NULL) != LV_RES_OK) {
        IM_LOGW("weather/time: could not post a weather display update");
    }
    lv_port_lvgl_mutex_unlock();
}

void weather_time_background_start(void)
{
    weather_time_service_start(wt_weather_changed);
}

void wt_display_load_font(wt_display_t *display)
{
    display->region_font = jz_ui_font_16;
    display->region_glyphs = lv_font_load(WT_REGION_FONT_PATH);
    if (display->region_glyphs != NULL) {
        display->region_glyphs->fallback = display->region_font.fallback;
        display->region_font.fallback = display->region_glyphs;
    }
}

void wt_display_start(wt_display_t *display)
{
    (void)weather_time_get_settings(&display->saved);
    display->active = true;
    wt_refresh_weather_card(display);

    if (display->time != NULL || display->date != NULL) {
        wt_refresh_time(display);
        display->clock_timer = lv_timer_create(wt_clock_tick, 1000U, display);
        if (display->clock_timer == NULL) {
            IM_LOGE("weather/time: could not create the clock timer");
        }
    }
}

static void wt_display_cleanup(wt_display_t *display)
{
    display->active = false;
    wt_clear_refresh_notice(display);
    wt_layout_release_details(display);
    if (display->clock_timer != NULL) {
        lv_timer_del(display->clock_timer);
    }
    if (display->region_glyphs != NULL) {
        lv_font_free(display->region_glyphs);
    }
}

static void wt_open_details(lv_event_t *event)
{
    (void)event;
    ui_switch_page(PAGE_WEATHER_TIME);
}

static void wt_home_card_deleted(lv_event_t *event)
{
    (void)event;
    wt_display_cleanup(&s_home_display);
    memset(&s_home_display, 0, sizeof(s_home_display));
}

wt_display_t *wt_bind_home_card(lv_obj_t *card, lv_event_code_t click_event)
{
    lv_obj_add_event_cb(card, wt_open_details, click_event, NULL);
    lv_obj_add_event_cb(card, wt_home_card_deleted, LV_EVENT_DELETE, NULL);
    return &s_home_display;
}

lv_obj_t *wt_home_label(lv_obj_t *parent, const char *text, const lv_font_t *font, uint32_t color)
{
    lv_obj_t *label = wt_label(parent, text, font, color);
    lv_obj_set_width(label, LV_PCT(100));
    lv_label_set_long_mode(label, LV_LABEL_LONG_WRAP);
    return label;
}

void wt_close_settings(lv_event_t *event)
{
    (void)event;
    lv_obj_del(s_view.overlay);
    s_view.overlay = NULL;
    s_view.settings.panel = NULL;
    s_view.choose_city_directly = false;
}

static void wt_apply_saved_city(const weather_time_settings_t *city)
{
    weather_time_service_set_city(city);
    s_view.display.saved = *city;
    wt_clear_refresh_notice(&s_view.display);
    wt_refresh_weather_card(&s_view.display);
    if (s_home_display.active) {
        s_home_display.saved = *city;
        wt_refresh_weather_card(&s_home_display);
    }
}

void wt_save_settings(lv_event_t *event)
{
    wt_display_t *display = &s_view.display;
    if ((s_view.draft.area_code != display->saved.area_code ||
         strcmp(s_view.draft.area_name, display->saved.area_name) != 0) &&
        !weather_time_save_settings(&s_view.draft)) {
        wt_update_label(s_view.settings.error, UI_WEATHER_SAVE_FAILED);
        return;
    }
    wt_apply_saved_city(&s_view.draft);
    wt_close_settings(event);
}

void wt_show_draft_area(void)
{
    wt_update_label(s_view.settings.area, s_view.draft.area_code ? s_view.draft.area_name :
                    UI_WEATHER_NO_CITY);
}

void wt_clear_area(lv_event_t *event)
{
    (void)event;
    s_view.draft.area_code = 0;
    s_view.draft.area_name[0] = '\0';
    wt_show_draft_area();
    wt_update_label(s_view.settings.error, "");
}

static lv_obj_t *wt_modal_panel(void)
{
    lv_obj_t *panel = wt_box(s_view.overlay);
    wt_fill(panel, WT_PANEL, 22);
    wt_style_modal(panel);
    lv_obj_set_width(panel, LV_PCT(92));
    lv_obj_set_style_max_width(panel, 540, 0);
    lv_obj_set_height(panel, LV_SIZE_CONTENT);
    lv_obj_center(panel);
    lv_obj_set_style_pad_all(panel, 14, 0);
    lv_obj_set_style_pad_row(panel, 8, 0);
    lv_obj_set_flex_flow(panel, LV_FLEX_FLOW_COLUMN);
    return panel;
}

lv_obj_t *wt_action_row(lv_obj_t *parent)
{
    lv_obj_t *row = wt_box(parent);
    lv_obj_set_size(row, LV_PCT(100), WT_BUTTON_HEIGHT);
    lv_obj_set_flex_flow(row, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(row, LV_FLEX_ALIGN_END, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_column(row, 8, 0);
    return row;
}

static void wt_close_regions(void)
{
    lv_obj_del(s_view.region_panel);
    s_view.region_panel = NULL;
    weather_time_regions_close(&s_view.regions);
    memset(s_view.branch, 0, sizeof(s_view.branch));
    s_view.depth = 0;
    if (s_view.choose_city_directly) {
        wt_close_settings(NULL);
    } else {
        lv_obj_clear_flag(s_view.settings.panel, LV_OBJ_FLAG_HIDDEN);
    }
}

static void wt_select_region(const weather_time_region_t *region)
{
    s_view.draft.area_code = region->code;
    strcpy(s_view.draft.area_name, region->name);
    if (s_view.choose_city_directly) {
        if (!weather_time_save_settings(&s_view.draft)) {
            wt_update_label(s_view.settings.error, UI_WEATHER_SAVE_FAILED);
            return;
        }
        wt_apply_saved_city(&s_view.draft);
        wt_close_regions();
        return;
    }
    wt_close_regions();
    wt_show_draft_area();
}

static void wt_render_regions(void);

static void wt_region_clicked(lv_event_t *event)
{
    uint32_t index = (uint32_t)(uintptr_t)lv_event_get_user_data(event);
    weather_time_region_t region;
    if (!weather_time_regions_at(&s_view.regions, index, &region)) {
        return;
    }
    if (s_view.depth < sizeof(s_view.branch) / sizeof(s_view.branch[0]) &&
        weather_time_regions_has_children(&s_view.regions, region.code)) {
        s_view.branch[s_view.depth++] = region;
        wt_render_regions();
    } else {
        wt_select_region(&region);
    }
}

static void wt_region_back(lv_event_t *event)
{
    (void)event;
    if (s_view.depth == 0U) {
        wt_close_regions();
    } else {
        --s_view.depth;
        wt_render_regions();
    }
}

static void wt_use_current_region(lv_event_t *event)
{
    (void)event;
    if (s_view.depth > 0U) {
        wt_select_region(&s_view.branch[s_view.depth - 1U]);
    }
}

static void wt_render_regions(void)
{
    uint32_t parent = s_view.depth ? s_view.branch[s_view.depth - 1U].code : 0U;
    char title[2U * (WEATHER_TIME_AREA_NAME_MAX + 1U) + 4U];
    if (s_view.depth == 0U) {
        wt_update_label(s_view.region_title, UI_WEATHER_CHOOSE_REGION);
    } else if (s_view.depth == 1U) {
        wt_update_label(s_view.region_title, s_view.branch[0].name);
    } else {
        snprintf(title, sizeof(title), "%s / %s", s_view.branch[0].name, s_view.branch[1].name);
        wt_update_label(s_view.region_title, title);
    }
    bool can_use_current = s_view.depth == 2U || parent == 110000U || parent == 120000U ||
                           parent == 310000U || parent == 500000U;
    if (can_use_current) {
        lv_obj_clear_flag(s_view.region_use_current, LV_OBJ_FLAG_HIDDEN);
    } else {
        lv_obj_add_flag(s_view.region_use_current, LV_OBJ_FLAG_HIDDEN);
    }
    lv_obj_clean(s_view.region_list);
    lv_obj_scroll_to_y(s_view.region_list, 0, LV_ANIM_OFF);

    weather_time_region_t region;
    for (uint32_t i = weather_time_regions_first_child(&s_view.regions, parent);
         weather_time_regions_at(&s_view.regions, i, &region) && region.parent == parent; ++i) {
        bool selected = s_view.draft.area_code == region.code;
        lv_obj_t *row = wt_button(s_view.region_list, region.name, &s_view.display.region_font,
                                  selected ? WT_TINT : WT_BG, WT_ACCENT, wt_region_clicked, (void *)(uintptr_t)i);
        lv_obj_set_width(row, LV_PCT(100));
        if (weather_time_regions_has_children(&s_view.regions, region.code)) {
            lv_obj_align(wt_label(row, LV_SYMBOL_RIGHT, &lv_font_montserrat_16, WT_MUTED), LV_ALIGN_RIGHT_MID, -12, 0);
        }
    }
}

void wt_open_regions(lv_event_t *event)
{
    (void)event;
    if (!weather_time_regions_open(&s_view.regions)) {
        const char *error = UI_WEATHER_REGION_UNAVAILABLE;
        if (s_view.choose_city_directly) {
            lv_obj_t *panel = wt_modal_panel();
            wt_label(panel, error, &jz_ui_font_16, WT_ERROR);
            wt_button(wt_action_row(panel), UI_WEATHER_BACK, &jz_ui_font_16,
                      WT_TINT, WT_INK, wt_close_settings, NULL);
        } else {
            wt_update_label(s_view.settings.error, error);
        }
        return;
    }
    wt_update_label(s_view.settings.error, "");
    if (!s_view.choose_city_directly) {
        lv_obj_add_flag(s_view.settings.panel, LV_OBJ_FLAG_HIDDEN);
    }
    s_view.region_panel = wt_modal_panel();
    lv_obj_set_height(s_view.region_panel, LV_PCT(88));
    s_view.region_title = wt_label(s_view.region_panel, "", &s_view.display.region_font, WT_INK);
    lv_obj_set_width(s_view.region_title, LV_PCT(100));
    s_view.region_list = wt_box(s_view.region_panel);
    lv_obj_set_width(s_view.region_list, LV_PCT(100));
    lv_obj_set_flex_grow(s_view.region_list, 1);
    lv_obj_add_flag(s_view.region_list, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_scroll_dir(s_view.region_list, LV_DIR_VER);
    lv_obj_set_flex_flow(s_view.region_list, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_style_pad_row(s_view.region_list, 6, 0);
    if (s_view.choose_city_directly) {
        s_view.settings.error = wt_label(s_view.region_panel, "", &jz_ui_font_16, WT_ERROR);
    }
    lv_obj_t *actions = wt_action_row(s_view.region_panel);
    wt_button(actions, UI_WEATHER_BACK, &jz_ui_font_16, WT_BG, WT_INK, wt_region_back, NULL);
    s_view.region_use_current = wt_button(actions, UI_WEATHER_USE_CITY, &jz_ui_font_16,
                                         WT_PRIMARY, WT_ON_PRIMARY, wt_use_current_region, NULL);
    wt_render_regions();
}

static bool wt_create_overlay(bool choose_city_directly)
{
    if (s_view.overlay != NULL) {
        return false;
    }
    s_view.choose_city_directly = choose_city_directly;
    s_view.settings.error = NULL;
    s_view.settings.area = NULL;
    s_view.draft = s_view.display.saved;
    s_view.overlay = wt_box(s_view.page);
    lv_obj_set_size(s_view.overlay, LV_PCT(100), LV_PCT(100));
    wt_style_overlay(s_view.overlay);
    lv_obj_add_flag(s_view.overlay, LV_OBJ_FLAG_CLICKABLE);
    return true;
}

void wt_open_city(lv_event_t *event)
{
    if (wt_create_overlay(true)) {
        wt_open_regions(event);
    }
}

wt_city_settings_t *wt_begin_city_settings(void)
{
    if (!wt_create_overlay(false)) {
        return NULL;
    }
    s_view.settings.panel = wt_modal_panel();
    return &s_view.settings;
}

void wt_back(lv_event_t *event)
{
    (void)event;
    ui_switch_page(PAGE_MAIN);
}

static void wt_page_deleted(lv_event_t *event)
{
    (void)event;
    wt_display_cleanup(&s_view.display);
    weather_time_regions_close(&s_view.regions);
    memset(&s_view, 0, sizeof(s_view));
}

wt_display_t *wt_prepare_page(lv_obj_t *page)
{
    wt_display_t *display = &s_view.display;
    s_view.page = page;
    wt_display_load_font(display);
    lv_obj_set_size(page, get_screen_width(), get_screen_height());
    wt_fill(page, WT_BG, 0);
    lv_obj_add_event_cb(page, wt_page_deleted, LV_EVENT_DELETE, NULL);
    return display;
}
