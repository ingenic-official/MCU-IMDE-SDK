#include "im_config.h"
#include "ui_theme_style.h"

#include "ui_weather_time.h"

#include "ui_common.h"
#include "ui_language_weather_time.h"
#include "../ui_weather_time_layout.h"
#include "../ui_weather_time_style.h"

#define WT_ACTION_STACK_GAP    6

void wt_layout_update_details(wt_display_t *display, const weather_time_snapshot_t *snapshot)
{
    (void)display;
    (void)snapshot;
}

void wt_layout_release_details(wt_display_t *display)
{
    (void)display;
}

static lv_obj_t *wt_home_column(lv_obj_t *card)
{
    lv_obj_t *column = wt_box(card);
    lv_obj_set_height(column, LV_SIZE_CONTENT);
    lv_obj_set_flex_flow(column, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_style_pad_row(column, 5, 0);
    lv_obj_set_style_text_align(column, LV_TEXT_ALIGN_CENTER, 0);
    return column;
}

lv_obj_t *ui_weather_time_home_card_create(lv_obj_t *parent, lv_coord_t height)
{
    static const lv_coord_t split_rows[] = {LV_GRID_FR(1), LV_GRID_TEMPLATE_LAST};
    static const lv_coord_t split_cols[] = {LV_GRID_FR(1), LV_GRID_FR(1), LV_GRID_TEMPLATE_LAST};
    static const lv_coord_t stacked_cols[] = {LV_GRID_FR(1), LV_GRID_TEMPLATE_LAST};
    static const lv_coord_t stacked_rows[] = {LV_GRID_CONTENT, LV_GRID_CONTENT, LV_GRID_TEMPLATE_LAST};
    const bool split = get_screen_width() >= 440;
    lv_obj_t *card = wt_box(parent);
    lv_obj_t *clock = wt_home_column(card);
    lv_obj_t *weather = wt_home_column(card);

    wt_fill(card, WT_TIME_BG, 28);
    lv_obj_set_style_bg_opa(card, LV_OPA_80, LV_STATE_PRESSED);
    lv_obj_set_style_pad_all(card, 16, 0);
    lv_obj_set_style_pad_column(card, 16, 0);
    lv_obj_set_style_pad_row(card, 10, 0);
    lv_obj_set_style_max_width(card, 760, 0);
    lv_obj_set_grid_dsc_array(card, split ? split_cols : stacked_cols, split ? split_rows : stacked_rows);
    lv_obj_set_style_border_color(card, lv_color_hex(WT_LINE), 0);
    lv_obj_set_style_border_width(card, 1, 0);
    lv_obj_set_size(card, LV_PCT(86), height);
    lv_obj_add_flag(card, LV_OBJ_FLAG_CLICKABLE);
    wt_display_t *display = wt_bind_home_card(card, LV_EVENT_CLICKED);

    lv_obj_set_grid_align(card, LV_GRID_ALIGN_START, LV_GRID_ALIGN_CENTER);
    lv_obj_set_grid_cell(clock, LV_GRID_ALIGN_STRETCH, 0, 1, LV_GRID_ALIGN_CENTER, 0, 1);
    lv_obj_set_grid_cell(weather, LV_GRID_ALIGN_STRETCH, split ? 1 : 0, 1,
                        LV_GRID_ALIGN_CENTER, split ? 0 : 1, 1);

    wt_display_load_font(display);
    display->time = wt_home_label(clock, "--:--", &lv_font_montserrat_48, WT_INK);
    display->date = wt_home_label(clock, "", &jz_ui_font_16, WT_MUTED);
    display->city = wt_home_label(weather, "", &display->region_font, WT_ACCENT);
    display->weather = wt_home_label(weather, "--", &display->region_font, WT_INK);
    display->hint = wt_home_label(weather, "", &jz_ui_font_16, WT_MUTED);
    wt_display_start(display);
    return card;
}

void wt_layout_update_refresh_text(wt_display_t *display, bool busy)
{
    lv_obj_t *button = display->refresh_button;
    wt_update_label(lv_obj_get_child(button, 0),
                    busy ? UI_WEATHER_REFRESHING :
                    (get_screen_width() >= 640 ? UI_WEATHER_REFRESH : UI_WEATHER_REFRESH_SHORT));
}

static void wt_open_settings(lv_event_t *event)
{
    wt_city_settings_t *settings = wt_begin_city_settings();
    if (settings == NULL) {
        return;
    }
    lv_obj_t *panel = settings->panel;
    const lv_font_t *font = lv_event_get_user_data(event);

    wt_label(panel, UI_WEATHER_SETTINGS, &jz_ui_font_16, WT_INK);
    settings->area = wt_label(panel, "", font, WT_INK);
    lv_obj_set_width(settings->area, LV_PCT(100));
    wt_show_draft_area();

    lv_obj_t *actions = wt_action_row(panel);
    wt_button(actions, UI_WEATHER_CLEAR_CITY, &jz_ui_font_16, WT_BG, WT_INK, wt_clear_area, NULL);
    wt_button(actions, UI_WEATHER_CHOOSE_CITY, &jz_ui_font_16, WT_TINT, WT_ACCENT, wt_open_regions, NULL);
    settings->error = wt_label(panel, "", &jz_ui_font_16, WT_ERROR);
    lv_obj_set_width(settings->error, LV_PCT(100));

    actions = wt_action_row(panel);
    wt_button(actions, UI_WEATHER_CANCEL, &jz_ui_font_16, WT_BG, WT_INK, wt_close_settings, NULL);
    wt_button(actions, UI_WEATHER_SAVE, &jz_ui_font_16, WT_PRIMARY, WT_ON_PRIMARY, wt_save_settings, NULL);
}

static void wt_create_weather_card(wt_display_t *display, lv_obj_t *parent, bool wide)
{
    static const lv_coord_t wide_columns[] = {54, LV_GRID_FR(1), 142, LV_GRID_TEMPLATE_LAST};
    static const lv_coord_t wide_rows[] = {LV_GRID_FR(1), LV_GRID_TEMPLATE_LAST};
    static const lv_coord_t narrow_columns[] = {44, LV_GRID_FR(1), LV_GRID_TEMPLATE_LAST};
    static const lv_coord_t narrow_rows[] = {LV_GRID_FR(1), WT_BUTTON_HEIGHT, LV_GRID_TEMPLATE_LAST};
    lv_obj_t *weather = wt_box(parent);
    lv_obj_t *badge = wt_box(weather);
    lv_obj_t *text = wt_box(weather);
    lv_obj_t *actions = wt_action_row(weather);
    lv_obj_t *settings_button;

    wt_fill(weather, WT_SURFACE, 24);
    lv_obj_set_style_border_color(weather, lv_color_hex(WT_LINE), 0);
    lv_obj_set_style_border_width(weather, 1, 0);
    lv_obj_set_style_pad_all(weather, wide ? 24 : 14, 0);
    if (wide) {
        lv_obj_set_style_pad_ver(weather, 16, 0);
    }
    lv_obj_set_style_pad_column(weather, wide ? 18 : 10, 0);
    lv_obj_set_style_pad_row(weather, 6, 0);
    lv_obj_set_size(weather, LV_PCT(100), wide ? 136 : 174);
    lv_obj_set_grid_dsc_array(weather, wide ? wide_columns : narrow_columns, wide ? wide_rows : narrow_rows);

    wt_fill(badge, WT_TINT, 14);
    lv_obj_set_size(badge, wide ? 54 : 44, wide ? 54 : 44);
    lv_obj_set_grid_cell(badge, LV_GRID_ALIGN_CENTER, 0, 1, LV_GRID_ALIGN_CENTER, 0, 1);
    lv_obj_center(wt_label(badge, LV_SYMBOL_GPS, &lv_font_montserrat_24, WT_ACCENT));

    lv_obj_set_height(text, LV_SIZE_CONTENT);
    lv_obj_set_flex_flow(text, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_style_pad_row(text, 6, 0);
    lv_obj_set_grid_cell(text, LV_GRID_ALIGN_STRETCH, 1, 1, LV_GRID_ALIGN_CENTER, 0, 1);
    display->city = wt_label(text, "", &display->region_font, WT_INK);
    lv_obj_set_width(display->city, LV_PCT(100));
    display->weather = wt_label(text, "--", &display->region_font, WT_INK);
    lv_obj_set_width(display->weather, LV_PCT(100));
    lv_label_set_long_mode(display->weather, LV_LABEL_LONG_WRAP);
    display->hint = wt_label(text, "", &jz_ui_font_16, WT_MUTED);
    lv_obj_set_width(display->hint, LV_PCT(100));
    lv_label_set_long_mode(display->hint, LV_LABEL_LONG_WRAP);

    if (wide) {
        /* Reserve both button rows so the top action cannot be clipped. */
        lv_obj_set_height(actions, 2 * WT_BUTTON_HEIGHT + WT_ACTION_STACK_GAP);
        lv_obj_set_flex_flow(actions, LV_FLEX_FLOW_COLUMN);
        lv_obj_set_flex_align(actions, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
        lv_obj_set_style_pad_row(actions, WT_ACTION_STACK_GAP, 0);
    }
    lv_obj_set_grid_cell(actions, LV_GRID_ALIGN_STRETCH, wide ? 2 : 0, wide ? 1 : 2,
                         LV_GRID_ALIGN_CENTER, wide ? 0 : 1, 1);
    display->refresh_button = wt_button(actions, "", &jz_ui_font_16, WT_PRIMARY, WT_ON_PRIMARY,
                                         wt_manual_refresh, display);
    lv_obj_set_style_bg_opa(display->refresh_button, LV_OPA_50, LV_STATE_DISABLED);
    settings_button = wt_button(actions, wide ? UI_WEATHER_SETTINGS : UI_WEATHER_SETTINGS_SHORT,
                                &jz_ui_font_16, WT_TINT, WT_ACCENT, wt_open_settings, &display->region_font);
    if (wide) {
        lv_obj_set_width(display->refresh_button, LV_PCT(100));
        lv_obj_set_width(settings_button, LV_PCT(100));
    } else {
        lv_obj_set_flex_grow(display->refresh_button, 1);
        lv_obj_set_flex_grow(settings_button, 1);
    }
}

void ui_weather_time_create_page(int page_id)
{
    lv_obj_t *page = wt_box(NULL);
    lv_obj_t *header = wt_box(page);
    lv_obj_t *stack = wt_box(page);
    const bool wide = get_screen_width() >= 640;
    lv_obj_t *clock = wt_box(stack);
    wt_display_t *display = wt_prepare_page(page);

    lv_obj_set_size(header, LV_PCT(92), 54);
    lv_obj_align(header, LV_ALIGN_TOP_MID, 0, 12);
    lv_obj_t *back = wt_button(header, LV_SYMBOL_LEFT, &lv_font_montserrat_20, WT_TINT, WT_ACCENT, wt_back, NULL);
    lv_obj_set_width(back, 46);
    lv_obj_align(back, LV_ALIGN_LEFT_MID, 0, 0);
    lv_obj_t *title = wt_label(header, UI_WEATHER_TIME_TITLE, &jz_ui_font_16, WT_INK);
    lv_obj_align(title, LV_ALIGN_LEFT_MID, 61, 0);
    lv_obj_set_size(stack, LV_PCT(88), LV_SIZE_CONTENT);
    lv_obj_set_style_max_width(stack, 760, 0);
    lv_obj_set_style_pad_row(stack, 14, 0);
    lv_obj_set_flex_flow(stack, LV_FLEX_FLOW_COLUMN);
    lv_obj_align(stack, LV_ALIGN_CENTER, 0, 18);

    wt_fill(clock, WT_TIME_BG, 24);
    lv_obj_set_size(clock, LV_PCT(100), wide ? 180 : 146);
    lv_obj_set_style_pad_all(clock, wide ? 34 : 18, 0);
    display->time = wt_label(clock, "--:--", &lv_font_montserrat_48, WT_INK);
    display->date = wt_label(clock, "", &jz_ui_font_16, WT_MUTED);
    lv_obj_align(display->time, wide ? LV_ALIGN_LEFT_MID : LV_ALIGN_TOP_LEFT, 0, 0);
    lv_obj_align(display->date, wide ? LV_ALIGN_RIGHT_MID : LV_ALIGN_BOTTOM_LEFT, 0, 0);

    wt_create_weather_card(display, stack, wide);
    wt_display_start(display);
    ui_set_page(page, page_id);
}
