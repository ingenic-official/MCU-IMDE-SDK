#include "im_config.h"
#include "ui_theme_style.h"

#include <stdio.h>
#include <string.h>

#include "ui_weather_time.h"

#include "im_log.h"
#include "im_status_bar.h"
#include "im_time_service.h"
#include "ui_common.h"
#include "ui_language_weather_time.h"
#include "ui_panel_icons_landscape.h"
#include "ui_panel_paint_landscape.h"
#include "../ui_weather_time_layout.h"
#include "../ui_weather_time_style.h"
#include "weather_detail_images_landscape.h"

typedef struct {
    uint32_t border, location, unit, metric, rule, divider, value;
    uint32_t tile, first, icon, hour_text, forecast_value, day_rule;
} wt_panel_colors_t;

static const wt_panel_colors_t wt_colors[UI_PANEL_THEME_COUNT] = {
    [UI_PANEL_NEON] = {0x4a4778, 0xc9c1ee, 0xc9c1ee, 0xc7c4e6, 0x484673, 0x53517e, 0xf1eaff,
                       0x192d3e, 0x274058, 0xc9b9ff, 0xbdcce2, 0xf1f6ff, 0x294655},
    [UI_PANEL_DARK] = {0x39607f, 0xc9dff5, 0xc8e2f5, 0xc1d5eb, 0x476784, 0x54729a, 0xf4f8ff,
                       0x23334a, 0x31506e, 0xffd18a, 0xbdcce2, 0xf1f6ff, 0x32455f},
    [UI_PANEL_WARM] = {0xb8cedd, 0x315d7e, 0x315d7e, 0x325773, 0xacc9db, 0xb0cadb, 0x253c53,
                       0xedf1f1, 0xdcebf6, 0x9b651e, 0x53677b, 0x26384b, 0xddd6ca},
    [UI_PANEL_MIST] = {0xdcc7e7, 0x684c80, 0x684c80, 0x643f7b, 0xd4b8de, 0xd9bfdf, 0x422e56,
                       0xf1eaf5, 0xeadcf6, 0x915277, 0x655172, 0x43334f, 0xe5d9ea},
};

/* Reserve room for the translated labels in the landscape layout. */
#if defined(CONFIG_APPLICATION_LANGUAGE_EN)
#define WT_HOME_HUMIDITY_VALUE_OFFSET    197
#define WT_DETAIL_CITY_TITLE_RESERVE    150
#define WT_DETAIL_HUMIDITY_VALUE_OFFSET   73
#else
#define WT_HOME_HUMIDITY_VALUE_OFFSET    169
#define WT_DETAIL_CITY_TITLE_RESERVE     99
#define WT_DETAIL_HUMIDITY_VALUE_OFFSET   46
#endif

#define WT_VISIBLE_HOURS       6U

typedef struct wt_panel_display {
    lv_obj_t *current_icon;
    lv_img_decoder_dsc_t art_decoder;
    lv_img_dsc_t art_pixels;
    const lv_img_dsc_t *current_art;
    lv_obj_t *feels_like;
    lv_obj_t *humidity;
    struct {
        lv_obj_t *time;
        lv_obj_t *icon;
        lv_obj_t *temperature;
    } hours[WT_VISIBLE_HOURS];
    lv_obj_t *forecast_note;
    lv_obj_t *forecast_source;
    struct {
        lv_obj_t *row;
        lv_obj_t *date;
        lv_obj_t *range;
        lv_obj_t *description;
        lv_obj_t *icon;
    } forecast_rows[WEATHER_TIME_FORECAST_MAX];
} wt_panel_display_t;

static wt_panel_display_t s_home_panel;
static wt_panel_display_t s_detail_panel;

static void wt_set_hidden(lv_obj_t *obj, bool hidden)
{
    if (lv_obj_has_flag(obj, LV_OBJ_FLAG_HIDDEN) != hidden) {
        if (hidden) {
            lv_obj_add_flag(obj, LV_OBJ_FLAG_HIDDEN);
        } else {
            lv_obj_clear_flag(obj, LV_OBJ_FLAG_HIDDEN);
        }
    }
}

static void wt_set_weather_icon(lv_obj_t *obj, weather_time_icon_t icon)
{
    static const lv_img_dsc_t *const icons[] = {
        [WEATHER_ICON_UNKNOWN] = &wt_icon_unknown,
        [WEATHER_ICON_CLEAR] = &wt_icon_sun,
        [WEATHER_ICON_PARTLY_CLOUDY] = &wt_icon_partly,
        [WEATHER_ICON_CLOUDY] = &wt_icon_cloud,
        [WEATHER_ICON_RAIN] = &wt_icon_rain,
        [WEATHER_ICON_SNOW] = &wt_icon_snow,
        [WEATHER_ICON_FOG] = &wt_icon_fog,
        [WEATHER_ICON_STORM] = &wt_icon_storm,
    };
    const lv_img_dsc_t *src = icons[(unsigned int)icon < sizeof(icons) / sizeof(icons[0]) ?
                                  icon : WEATHER_ICON_UNKNOWN];
    if (lv_img_get_src(obj) != src) {
        lv_img_set_src(obj, src);
    }
}

static void wt_release_detail_art(wt_panel_display_t *panel)
{
    if (panel->art_pixels.data != NULL) {
        lv_img_cache_invalidate_src(&panel->art_pixels);
        lv_img_decoder_close(&panel->art_decoder);
        panel->art_pixels.data = NULL;
    }
}

static void wt_set_current_art(wt_panel_display_t *panel, weather_time_icon_t icon)
{
    static const lv_img_dsc_t *const art[] = {
        [WEATHER_ICON_CLEAR] = &wt_clear,
        [WEATHER_ICON_PARTLY_CLOUDY] = &wt_partly,
        [WEATHER_ICON_CLOUDY] = &wt_cloud,
        [WEATHER_ICON_RAIN] = &wt_rain,
        [WEATHER_ICON_SNOW] = &wt_snow,
        [WEATHER_ICON_FOG] = &wt_fog,
        [WEATHER_ICON_STORM] = &wt_storm,
    };
    const lv_img_dsc_t *src = (unsigned int)icon < sizeof(art) / sizeof(art[0]) ? art[icon] : NULL;
    if (src == NULL || icon == WEATHER_ICON_PARTLY_CLOUDY) {
        /* The default illustration is decorative; it never supplies weather data. */
        src = &wt_partly;
        if (ui_panel_theme_get() == UI_PANEL_NEON) {
            src = &wt_neon;
        } else if (ui_panel_theme_get() == UI_PANEL_MIST) {
            src = &wt_mist;
        }
    }
    if (panel->current_art == src) {
        return;
    }

    wt_set_hidden(panel->current_icon, true);
    wt_release_detail_art(panel);
    panel->current_art = NULL;
    /* Decode only when the artwork changes, not on each LVGL redraw. */
    if (lv_img_decoder_open(&panel->art_decoder, src, lv_color_white(), 0) != LV_RES_OK) {
        IM_LOGE("weather/time: could not decode weather illustration");
        return;
    }
    panel->art_pixels.header = src->header;
    panel->art_pixels.header.cf = LV_IMG_CF_TRUE_COLOR_ALPHA;
    panel->art_pixels.data = panel->art_decoder.img_data;
    panel->art_pixels.data_size = src->header.w * src->header.h * LV_IMG_PX_SIZE_ALPHA_BYTE;
    panel->current_art = src;
    lv_img_set_src(panel->current_icon, &panel->art_pixels);
    wt_set_hidden(panel->current_icon, false);
}

static void wt_refresh_hours(wt_panel_display_t *panel, const weather_time_snapshot_t *snapshot,
                             const char *today, int now_minute)
{
    unsigned int shown = 0U;
    char text[24];
    if (snapshot != NULL && snapshot->conditions.temperature[0] != '\0') {
        snprintf(text, sizeof(text), "%s°", snapshot->conditions.temperature);
        wt_update_label(panel->hours[shown].time, UI_WEATHER_NOW);
        wt_update_label(panel->hours[shown].temperature, text);
        wt_set_weather_icon(panel->hours[shown++].icon, snapshot->conditions.icon);
    }
    if (snapshot != NULL && today[0] != '\0') {
        for (unsigned int i = 0; i < snapshot->hourly.count && shown < WT_VISIBLE_HOURS; ++i) {
            const weather_time_hour_t *hour = &snapshot->hourly.hours[i];
            const int order = strcmp(hour->date, today);
            if (order < 0 || (order == 0 && hour->minute_of_day <= now_minute)) {
                continue;
            }
            snprintf(text, sizeof(text), "%02u:%02u",
                     (unsigned int)hour->minute_of_day / 60U, (unsigned int)hour->minute_of_day % 60U);
            wt_update_label(panel->hours[shown].time, text);
            snprintf(text, sizeof(text), "%d°", (int)hour->temperature_c);
            wt_update_label(panel->hours[shown].temperature, text);
            wt_set_weather_icon(panel->hours[shown++].icon, hour->icon);
        }
    }
    /* Preserve the six-column layout without inventing unavailable temperatures. */
    for (; shown < WT_VISIBLE_HOURS; ++shown) {
        wt_update_label(panel->hours[shown].time, "--");
        wt_update_label(panel->hours[shown].temperature, "--");
        wt_set_weather_icon(panel->hours[shown].icon, WEATHER_ICON_UNKNOWN);
    }
}

static void wt_refresh_forecast(wt_panel_display_t *panel, const weather_time_snapshot_t *snapshot)
{
    if (panel->forecast_note == NULL) {
        return;
    }
    static const char *const relative_days[] = {
        UI_WEATHER_TODAY, UI_WEATHER_TOMORROW, UI_WEATHER_DAY_AFTER,
    };
    struct tm now;
    char today[11] = {0};
    int now_minute = -1;
    if (im_time_get_local_tm(&now) == IM_OK && strftime(today, sizeof(today), "%Y-%m-%d", &now) == 10U) {
        now_minute = now.tm_hour * 60 + now.tm_min;
    }
    wt_refresh_hours(panel, snapshot, today, now_minute);
    unsigned int shown = 0U;
    if (snapshot != NULL) {
        const weather_time_forecast_t *forecast = &snapshot->forecast;
        const bool relative = today[0] != '\0' && forecast->count == WEATHER_TIME_FORECAST_MAX &&
                              strcmp(forecast->days[0].date, today) == 0;
        for (unsigned int i = 0; i < forecast->count && i < WEATHER_TIME_FORECAST_MAX; ++i) {
            const weather_time_forecast_day_t *day = &forecast->days[i];
            char date[8], range[24];
            if (strcmp(day->date, today) < 0) {
                continue;
            }
            snprintf(date, sizeof(date), "%.2s/%.2s", day->date + 5, day->date + 8);
            snprintf(range, sizeof(range), "%d° / %d°", (int)day->min_c, (int)day->max_c);
            wt_update_label(panel->forecast_rows[shown].date, relative ? relative_days[i] : date);
            wt_update_label(panel->forecast_rows[shown].range, range);
            wt_update_label(panel->forecast_rows[shown].description,
                            day->text_day[0] != '\0' ? day->text_day : "--");
            wt_set_weather_icon(panel->forecast_rows[shown].icon, day->icon);
            ++shown;
        }
    }
    for (unsigned int i = 0; i < WEATHER_TIME_FORECAST_MAX; ++i) {
        wt_set_hidden(panel->forecast_rows[i].row, i >= shown);
    }
    wt_set_hidden(panel->forecast_note, shown != 0U);
    wt_set_hidden(panel->forecast_source, shown == 0U);
    if (shown != 0U) {
        wt_update_label(panel->forecast_source, UI_WEATHER_SOURCE_WTTR);
    }
}

static void wt_refresh_current_stats(wt_panel_display_t *panel, const weather_time_conditions_t *conditions)
{
    char text[24];
    if (panel->current_icon != NULL) {
        wt_set_current_art(panel, conditions->icon);
    }
    snprintf(text, sizeof(text), "%s%s", conditions->feels_like[0] ? conditions->feels_like : "--",
             conditions->feels_like[0] ? "°" : "");
    wt_update_label(panel->feels_like, text);
    snprintf(text, sizeof(text), "%s%s", conditions->humidity[0] ? conditions->humidity : "--",
             conditions->humidity[0] ? "%" : "");
    wt_update_label(panel->humidity, text);
}

void wt_layout_update_details(wt_display_t *display, const weather_time_snapshot_t *snapshot)
{
    wt_panel_display_t *panel = display->panel;
    if (panel == NULL) {
        return;
    }
    const weather_time_conditions_t empty = {0};
    wt_refresh_current_stats(panel, snapshot != NULL ? &snapshot->conditions : &empty);
    wt_refresh_forecast(panel, snapshot);
}

void wt_layout_release_details(wt_display_t *display)
{
    if (display->panel != NULL) {
        wt_release_detail_art(display->panel);
        memset(display->panel, 0, sizeof(*display->panel));
    }
}

void wt_layout_update_refresh_text(wt_display_t *display, bool busy)
{
    const char *status = busy ? UI_WEATHER_REFRESHING : display->refresh_notice;
    wt_update_label(display->refresh_status, status != NULL ? status : UI_WEATHER_DESCRIPTION);
}

static void wt_detail_rule(lv_obj_t *parent, lv_coord_t x, lv_coord_t y, lv_coord_t width, uint32_t color);

static void wt_metric_divider(lv_obj_t *card, lv_coord_t x, lv_coord_t y, uint32_t color)
{
    lv_obj_t *divider = wt_box(card);
    wt_fill(divider, color, 0);
    lv_obj_set_size(divider, 1, 19);
    lv_obj_set_pos(divider, x, y);
}

lv_obj_t *ui_weather_time_panel_card_create(lv_obj_t *parent, lv_coord_t width, lv_coord_t height)
{
    const ui_panel_palette_t *p = ui_panel_palette();
    const wt_panel_colors_t *c = &wt_colors[ui_panel_theme_get()];
    const bool roomy = width >= 200 && height >= 130;
    const bool artwork = width >= 360 && height >= 157;
    const bool full = width >= 440 && height >= 215;
    const lv_coord_t pad = roomy ? 24 : 9;
    lv_obj_t *card = wt_box(parent);
    lv_obj_set_size(card, width, height);
    ui_panel_surface(card, p->weather, c->border);
    ui_panel_paint(card, UI_PANEL_PAINT_WEATHER);
    lv_obj_add_flag(card, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_style_bg_color(card, lv_color_hex(p->pressed), LV_STATE_PRESSED);
    wt_display_t *display = wt_bind_home_card(card, LV_EVENT_SHORT_CLICKED);
    wt_display_load_font(display);
    wt_panel_display_t *panel = &s_home_panel;
    display->panel = panel;

    if (artwork) {
        panel->current_icon = lv_img_create(card);
        lv_obj_set_size(panel->current_icon, wt_partly.header.w, wt_partly.header.h);
        lv_img_set_zoom(panel->current_icon, full ? 236 : 160);
        lv_obj_align(panel->current_icon, LV_ALIGN_TOP_RIGHT, full ? -52 : 22, full ? 34 : 5);
        lv_obj_add_flag(panel->current_icon, LV_OBJ_FLAG_HIDDEN);
    }
    lv_obj_t *body = wt_box(card);
    lv_obj_set_size(body, width - 2 * pad - (full ? 288 : artwork ? 162 : 12), LV_SIZE_CONTENT);
    lv_obj_set_flex_flow(body, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_style_pad_row(body, full ? 6 : roomy ? 8 : 2, 0);
    lv_obj_align(body, full ? LV_ALIGN_TOP_LEFT : LV_ALIGN_LEFT_MID, pad, full ? 17 : 0);
    if (full) {
        wt_label(body, UI_WEATHER_LOCAL_WEATHER, &jz_ui_font_16, p->ink);
        lv_obj_align(ui_panel_icon(card, UI_PANEL_ICON_PIN, c->location, 17), LV_ALIGN_TOP_RIGHT, -178, 15);
        display->city = wt_label(card, "", &display->region_font, c->location);
        lv_obj_set_width(display->city, 142);
        lv_obj_align(display->city, LV_ALIGN_TOP_RIGHT, -34, 15);
    } else {
        display->city = wt_home_label(body, "", &display->region_font, c->location);
    }
    lv_label_set_long_mode(display->city, LV_LABEL_LONG_DOT);
    if (full) {
        lv_obj_t *temp = wt_box(body);
        lv_obj_set_size(temp, LV_PCT(100), 92);
        lv_obj_set_flex_flow(temp, LV_FLEX_FLOW_ROW);
        lv_obj_set_style_pad_column(temp, 8, 0);
        display->separate_unit = true;
        display->temperature = wt_label(temp, "--", &ui_panel_font_82, p->ink);
        lv_obj_set_style_text_letter_space(display->temperature, -4, 0);
        lv_obj_t *unit = wt_label(temp, "°C", &lv_font_montserrat_24, c->unit);
        lv_obj_set_style_translate_y(unit, 10, 0);
    } else {
        display->temperature = wt_home_label(body, "--", roomy ? &lv_font_montserrat_48 :
                                             &lv_font_montserrat_24, p->ink);
    }
    display->weather = wt_home_label(body, "", &display->region_font, p->ink);
    lv_label_set_long_mode(display->weather, LV_LABEL_LONG_DOT);
    if (full) {
        const lv_coord_t y = height - 44;
        wt_detail_rule(card, pad, y - 8, width - 2 * pad, c->rule);
        lv_obj_set_pos(wt_label(card, UI_WEATHER_FEELS_LIKE, &jz_ui_font_16, c->metric), pad, y);
        panel->feels_like = wt_label(card, "--", &jz_ui_font_16, c->value);
        lv_obj_set_pos(panel->feels_like, pad + 51, y);
        wt_metric_divider(card, pad + 107, y, c->divider);
        lv_obj_set_pos(wt_label(card, UI_WEATHER_HUMIDITY, &jz_ui_font_16, c->metric), pad + 122, y);
        panel->humidity = wt_label(card, "--", &jz_ui_font_16, c->value);
        lv_obj_set_pos(panel->humidity, pad + WT_HOME_HUMIDITY_VALUE_OFFSET, y);
    } else if (height >= 97) {
        display->hint = wt_home_label(body, "", &jz_ui_font_16, p->muted);
        lv_label_set_long_mode(display->hint, LV_LABEL_LONG_DOT);
    }
    lv_obj_align(ui_panel_icon(card, UI_PANEL_ICON_CHEV, c->location, 18),
                 LV_ALIGN_TOP_RIGHT, -pad, pad);
    wt_display_start(display);
    return card;
}

static lv_obj_t *wt_detail_icon(lv_obj_t *parent, const lv_img_dsc_t *src, uint32_t color)
{
    lv_obj_t *icon = lv_img_create(parent);
    lv_obj_set_style_img_recolor(icon, lv_color_hex(color), 0);
    lv_obj_set_style_img_recolor_opa(icon, LV_OPA_COVER, 0);
    lv_img_set_src(icon, src);
    return icon;
}

static lv_obj_t *wt_detail_label(lv_obj_t *parent, const char *text, const lv_font_t *font,
                                 uint32_t color, lv_coord_t width)
{
    lv_obj_t *label = wt_label(parent, text, font, color);
    lv_obj_set_width(label, width);
    lv_label_set_long_mode(label, LV_LABEL_LONG_DOT);
    return label;
}

static void wt_detail_rule(lv_obj_t *parent, lv_coord_t x, lv_coord_t y, lv_coord_t width, uint32_t color)
{
    lv_obj_t *rule = wt_box(parent);
    lv_obj_set_size(rule, width, 1);
    lv_obj_set_pos(rule, x, y);
    wt_fill(rule, color, 0);
}

static void wt_create_panel_weather(wt_display_t *display, lv_obj_t *parent,
                                    lv_coord_t width, lv_coord_t height, bool split)
{
    const ui_panel_palette_t *p = ui_panel_palette();
    const lv_coord_t gap = 18;
    const lv_coord_t current_width = split ? width * 340 / 960 : width;
    const lv_coord_t next_width = split ? width - gap - current_width : width;
    const lv_coord_t card_height = split ? LV_MIN(height, 368) : 290;
    const lv_coord_t forecast_height = split ? card_height : 342;
    const bool roomy = card_height >= 344;
    const lv_coord_t pad = width >= 700 ? 22 : 12;
    const lv_coord_t forecast_inner = next_width - 2 * pad;
    const lv_coord_t hours_y = roomy ? 49 : 39;
    const lv_coord_t tile_height = roomy ? 82 : 66;
    const lv_coord_t day_title_y = hours_y + tile_height + (roomy ? 18 : 10);
    const lv_coord_t row_y = day_title_y + 29;
    const lv_coord_t row_height = roomy ? 44 : 36;
    const lv_coord_t temp_y = card_height - (roomy ? 169 : 128);
    const lv_font_t *temp_font = roomy ? &lv_font_montserrat_48 : &lv_font_montserrat_24;
    const lv_font_t *unit_font = roomy ? &lv_font_montserrat_24 : &lv_font_montserrat_16;
    wt_panel_display_t *panel = display->panel;
    const lv_font_t *body_font = &display->region_font;
    const wt_panel_colors_t *c = &wt_colors[ui_panel_theme_get()];
    lv_obj_t *current = wt_box(parent);
    lv_obj_t *forecast = wt_box(parent);

    ui_panel_surface(current, p->weather, c->border);
    ui_panel_paint(current, UI_PANEL_PAINT_WEATHER);
    lv_obj_set_size(current, current_width, card_height);
    lv_obj_set_pos(current, 0, 0);
    lv_obj_set_pos(wt_label(current, UI_WEATHER_CURRENT_WEATHER, &jz_ui_font_16, p->ink),
                   pad, pad);
    lv_obj_t *location = wt_box(current);
    lv_obj_set_size(location, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
    lv_obj_set_flex_flow(location, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(location, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_column(location, 7, 0);
    lv_obj_align(location, LV_ALIGN_TOP_RIGHT, -pad, pad);
    wt_detail_icon(location, &wt_icon_pin, c->location);
    display->city = wt_detail_label(location, "", &display->region_font, c->location, LV_SIZE_CONTENT);
    lv_obj_set_style_max_width(display->city, LV_MAX(40, current_width - 2 * pad - WT_DETAIL_CITY_TITLE_RESERVE), 0);

    panel->current_icon = lv_img_create(current);
    lv_obj_set_size(panel->current_icon, wt_partly.header.w, wt_partly.header.h);
    lv_obj_add_flag(panel->current_icon, LV_OBJ_FLAG_HIDDEN);
    if (roomy && current_width >= 315) {
        lv_obj_align(panel->current_icon, LV_ALIGN_TOP_RIGHT, -41, 49);
    } else {
        const lv_coord_t art_h = roomy ? 147 : 116;
        const lv_coord_t art_w = LV_MIN(current_width - 2 * pad, art_h * 245 / 147);
        const uint16_t zoom = LV_MIN(256, art_w * 256 / 245);
        lv_img_set_zoom(panel->current_icon, zoom);
        lv_obj_align(panel->current_icon, LV_ALIGN_TOP_MID, 0,
                     (roomy ? 49 : 36) - (147 - 147 * zoom / 256) / 2);
    }
    lv_obj_t *temperature = wt_box(current);
    lv_obj_set_size(temperature, current_width - 2 * pad, LV_SIZE_CONTENT);
    lv_obj_set_pos(temperature, pad, temp_y);
    lv_obj_set_flex_flow(temperature, LV_FLEX_FLOW_ROW);
    lv_obj_set_style_pad_column(temperature, 9, 0);
    display->separate_unit = true;
    display->temperature = wt_label(temperature, "--", temp_font, p->ink);
    lv_obj_t *unit = wt_label(temperature, "°C", unit_font, c->unit);
    lv_obj_set_style_translate_y(unit, roomy ? 9 : 3, 0);
    display->weather = wt_detail_label(current, "", body_font, p->ink,
                                       current_width - 2 * pad);
    lv_obj_set_pos(display->weather, pad, temp_y + temp_font->line_height + 8);
    wt_detail_rule(current, pad, card_height - 66, current_width - 2 * pad, c->rule);
    lv_obj_set_pos(wt_label(current, UI_WEATHER_FEELS_LIKE, body_font, c->metric), pad, card_height - 50);
    panel->feels_like = wt_label(current, "--", body_font, c->value);
    lv_obj_set_pos(panel->feels_like, pad + 47, card_height - 50);
    const lv_coord_t half = current_width / 2;
    wt_metric_divider(current, half - 11, card_height - 50, c->divider);
    lv_obj_set_pos(wt_label(current, UI_WEATHER_HUMIDITY, body_font, c->metric), half,
                   card_height - 50);
    panel->humidity = wt_label(current, "--", body_font, c->value);
    lv_obj_set_pos(panel->humidity, half + WT_DETAIL_HUMIDITY_VALUE_OFFSET, card_height - 50);

    ui_panel_surface(forecast, p->surface, p->line);
    ui_panel_paint(forecast, UI_PANEL_PAINT_CARD);
    lv_obj_set_size(forecast, next_width, forecast_height);
    lv_obj_set_pos(forecast, split ? current_width + gap : 0, split ? 0 : card_height + gap);
    lv_obj_set_pos(wt_label(forecast, UI_WEATHER_HOURLY_FORECAST, &jz_ui_font_16, p->ink), pad, pad);
    lv_obj_align(wt_label(forecast, UI_WEATHER_HOUR_INTERVAL, body_font, p->muted),
                 LV_ALIGN_TOP_RIGHT, -pad, pad);
    lv_obj_t *hours = wt_box(forecast);
    lv_obj_set_size(hours, forecast_inner, tile_height);
    lv_obj_set_pos(hours, pad, hours_y);
    const lv_coord_t tile_gap = 6;
    for (unsigned int i = 0; i < WT_VISIBLE_HOURS; ++i) {
        const lv_coord_t step = (forecast_inner + tile_gap) / WT_VISIBLE_HOURS;
        const lv_coord_t x = i * step;
        const lv_coord_t tile_width = i == WT_VISIBLE_HOURS - 1U ? forecast_inner - x : step - tile_gap;
        lv_obj_t *tile = wt_box(hours);
        lv_obj_set_size(tile, tile_width, tile_height);
        lv_obj_set_pos(tile, x, 0);
        wt_fill(tile, i == 0U ? c->first : c->tile, 9);
        panel->hours[i].time = wt_label(tile, "--", body_font, c->hour_text);
        lv_obj_align(panel->hours[i].time, LV_ALIGN_TOP_MID, 0, 7);
        panel->hours[i].icon = wt_detail_icon(tile, &wt_icon_unknown, c->icon);
        lv_obj_center(panel->hours[i].icon);
        panel->hours[i].temperature = wt_label(tile, "--", body_font, c->forecast_value);
        lv_obj_align(panel->hours[i].temperature, LV_ALIGN_BOTTOM_MID, 0, -7);
    }
    lv_obj_set_pos(wt_label(forecast, UI_WEATHER_THREE_DAY_FORECAST, &jz_ui_font_16, p->ink),
                   pad, day_title_y);
    panel->forecast_source = wt_label(forecast, "", body_font, p->muted);
    lv_obj_align(panel->forecast_source, LV_ALIGN_TOP_RIGHT, -pad, day_title_y);
    lv_obj_add_flag(panel->forecast_source, LV_OBJ_FLAG_HIDDEN);
    panel->forecast_note = wt_label(forecast, UI_WEATHER_NO_FORECAST,
                                      body_font, p->muted);
    lv_obj_align(panel->forecast_note, LV_ALIGN_TOP_MID, 0, row_y + 20);
    for (unsigned int i = 0; i < WEATHER_TIME_FORECAST_MAX; ++i) {
        lv_obj_t *row = wt_box(forecast);
        const lv_coord_t middle = forecast_inner / 3;
        lv_obj_set_size(row, forecast_inner, row_height);
        lv_obj_set_pos(row, pad, row_y + i * row_height);
        wt_detail_rule(row, 0, 0, forecast_inner, c->day_rule);
        panel->forecast_rows[i].row = row;
        panel->forecast_rows[i].date = wt_label(row, "", body_font, p->ink);
        panel->forecast_rows[i].range = wt_label(row, "", body_font, c->forecast_value);
        panel->forecast_rows[i].icon = wt_detail_icon(row, &wt_icon_unknown, c->icon);
        panel->forecast_rows[i].description = wt_detail_label(row, "", body_font, p->muted,
                                                                forecast_inner - middle - 30 - 99);
        lv_obj_align(panel->forecast_rows[i].date, LV_ALIGN_LEFT_MID, 0, 0);
        lv_obj_align(panel->forecast_rows[i].icon, LV_ALIGN_LEFT_MID, middle, 0);
        lv_obj_align(panel->forecast_rows[i].description, LV_ALIGN_LEFT_MID, middle + 30, 0);
        lv_obj_align(panel->forecast_rows[i].range, LV_ALIGN_RIGHT_MID, 0, 0);
        lv_obj_add_flag(row, LV_OBJ_FLAG_HIDDEN);
    }
}

void ui_weather_time_create_page(int page_id)
{
    lv_obj_t *page = wt_box(NULL);
    lv_obj_t *header = wt_box(page);
    lv_obj_t *stack = wt_box(page);
    wt_display_t *display = wt_prepare_page(page);
    display->panel = &s_detail_panel;

    const bool full = get_screen_width() >= 760 && get_screen_height() >= 480;
    const lv_coord_t margin = LV_CLAMP(10, get_screen_width() / 32, 32);
    const lv_coord_t width = get_screen_width() - 2 * margin;
    const lv_coord_t header_y = full ? im_status_bar_home_height() + 19 : UI_STATUS_BAR_HEIGHT + 8;
    const lv_coord_t top = header_y + (full ? 94 : 72);
    const lv_coord_t height = get_screen_height() - top - 12;
    const bool split = width >= 600 && height >= 270;
    const lv_coord_t button_width = full ? 132 : 108;
    const lv_coord_t title_x = full ? 99 : 55;
    const ui_panel_palette_t *p = ui_panel_palette();
    ui_panel_paint(page, UI_PANEL_PAINT_PAGE);
    im_status_bar_create_panel(page);
    lv_obj_set_size(header, width, full ? 79 : 72);
    lv_obj_set_pos(header, margin, header_y);
    lv_obj_t *back = wt_button(header, "", &lv_font_montserrat_20, WT_TINT, WT_ACCENT, wt_back, NULL);
    lv_obj_set_size(back, 50, 50);
    lv_obj_set_pos(back, 0, full ? 13 : 0);
    lv_obj_t *back_icon = ui_panel_icon(back, UI_PANEL_ICON_HOME, ui_panel_arrow_color(), 17);
    lv_obj_center(back_icon);
    if (full) {
        lv_obj_set_pos(ui_panel_badge(header, UI_PANEL_ICON_WEATHER, 34, 20), 54, 16);
    }
    lv_obj_t *eyebrow = wt_label(header, UI_WEATHER_EYEBROW, &lv_font_montserrat_12, ui_panel_eyebrow());
    lv_obj_set_style_text_letter_space(eyebrow, 2, 0);
    lv_obj_set_pos(eyebrow, title_x, 0);
    lv_obj_set_pos(wt_label(header, UI_WEATHER_TITLE, &jz_ui_font_20, p->ink), title_x, 17);
    display->refresh_status = wt_detail_label(header, UI_WEATHER_DESCRIPTION, &jz_ui_font_16,
                                               p->muted, width - title_x);
    lv_obj_set_pos(display->refresh_status, title_x, full ? 56 : 50);
    lv_obj_t *city = wt_button(header, "", &jz_ui_font_16, p->action, p->ink, wt_open_city, NULL);
    ui_panel_surface(city, p->action, p->line);
    lv_obj_set_size(city, button_width, 42);
    lv_obj_align(city, LV_ALIGN_TOP_RIGHT, 0, full ? 13 : 0);
    display->city_button_text = lv_obj_get_child(city, 0);
    lv_obj_set_style_text_font(display->city_button_text, &display->region_font, 0);
    lv_obj_set_width(display->city_button_text, button_width - 51);
    lv_label_set_long_mode(display->city_button_text, LV_LABEL_LONG_DOT);
    lv_obj_align(display->city_button_text, LV_ALIGN_LEFT_MID, 29, 0);
    lv_obj_align(wt_detail_icon(city, &wt_icon_pin, p->muted), LV_ALIGN_LEFT_MID, 8, 0);
    lv_obj_align(wt_detail_icon(city, &wt_icon_down, p->muted), LV_ALIGN_RIGHT_MID, -6, 0);
    display->refresh_button = wt_button(header, LV_SYMBOL_REFRESH, &lv_font_montserrat_20,
                                        p->action, p->ink, wt_manual_refresh, display);
    ui_panel_surface(display->refresh_button, p->action, p->line);
    lv_obj_set_style_bg_opa(display->refresh_button, LV_OPA_50, LV_STATE_DISABLED);
    lv_obj_set_size(display->refresh_button, 42, 42);
    lv_obj_align(display->refresh_button, LV_ALIGN_TOP_RIGHT, -(button_width + 8), full ? 13 : 0);

    lv_obj_set_size(stack, width, height);
    lv_obj_align(stack, LV_ALIGN_TOP_MID, 0, top);
    if (!split) {
        lv_obj_add_flag(stack, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE);
        lv_obj_set_scroll_dir(stack, LV_DIR_VER);
        lv_obj_set_scrollbar_mode(stack, LV_SCROLLBAR_MODE_AUTO);
    }
    wt_create_panel_weather(display, stack, width, height, split);
    wt_display_start(display);
    ui_set_page(page, page_id);
}
