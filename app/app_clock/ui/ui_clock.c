#include "im_config.h"
#include "im_clock.h"

#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "im_log.h"
#include "im_clock_alarm.h"
#include "jz_lvgl_widget.h"
#include "ui_common.h"
#include "ui_config.h"
#include "ui_language_clock.h"
#include "ui_clock_layout.h"
#include "ui_clock_style.h"

#define CLOCK_CHECK_MS 500U

static lv_timer_t *s_timer;
static lv_obj_t *s_page;
static lv_obj_t *s_list;
static clock_layout_t s_layout;
static lv_obj_t *s_repeat_dropdown;
static lv_obj_t *s_name_input;
static lv_obj_t *s_editor;
static lv_obj_t *s_editor_panel;
static lv_obj_t *s_editor_message;
static lv_obj_t *s_keyboard;
static unsigned int s_edit_index;
static const char *s_feedback;
static lv_obj_t *s_popup;
static lv_obj_t *s_popup_status;
static lv_obj_t *s_popup_snooze;

typedef enum {
    CLOCK_TIME_HOUR,
    CLOCK_TIME_MINUTE,
    CLOCK_TIME_FIELD_COUNT,
} clock_time_field_t;

/* The editor draft changes only when the keypad is confirmed. */
static lv_obj_t *s_time_buttons[CLOCK_TIME_FIELD_COUNT];
static unsigned int s_edit_time[CLOCK_TIME_FIELD_COUNT];
static struct {
    lv_obj_t *overlay;
    lv_obj_t *buttons[CLOCK_TIME_FIELD_COUNT];
    lv_obj_t *message;
    char digits[CLOCK_TIME_FIELD_COUNT][3];
    clock_time_field_t active_field;
    bool replace_on_digit;
} s_time_pad;

static struct {
    lv_obj_t *time;
    lv_obj_t *toggle;
} s_rows[CLOCK_ALARM_MAX];

static const char *const s_repeat_labels[] = {
    UI_CLOCK_REPEAT_ONCE,
    UI_CLOCK_REPEAT_DAILY,
    UI_CLOCK_REPEAT_WEEKDAYS,
    UI_CLOCK_REPEAT_WEEKENDS,
};

lv_obj_t *clock_label(lv_obj_t *parent, const char *text, const lv_font_t *font)
{
    lv_obj_t *label = lv_label_create(parent);
    lv_obj_set_style_text_font(label, font, 0);
    clock_style_label(label);
    lv_label_set_text(label, text);
    return label;
}

static void clock_update_label(lv_obj_t *label, const char *text)
{
    if (label != NULL && strcmp(lv_label_get_text(label), text) != 0) {
        lv_label_set_text(label, text);
    }
}

static lv_obj_t *clock_button(lv_obj_t *parent, const char *text, lv_event_cb_t cb)
{
    lv_obj_t *button = lv_btn_create(parent);
    lv_obj_set_size(button, 112, 46);
    lv_obj_center(clock_label(button, text, &jz_ui_font_16));
    lv_obj_add_event_cb(button, cb, LV_EVENT_CLICKED, NULL);
    return button;
}

static void clock_tint(lv_obj_t *obj, uint32_t color, lv_coord_t radius)
{
    lv_obj_set_style_bg_color(obj, lv_color_hex(color), 0);
    lv_obj_set_style_bg_opa(obj, LV_OPA_COVER, 0);
    lv_obj_set_style_radius(obj, radius, 0);
}

static void clock_panel_style(lv_obj_t *obj)
{
    clock_tint(obj, CLOCK_PANEL, 18);
    clock_style_panel(obj);
}

lv_obj_t *clock_action(lv_obj_t *parent, const char *text, lv_event_cb_t cb,
                       lv_coord_t width, uint32_t bg, uint32_t fg)
{
    lv_obj_t *button = clock_button(parent, text, cb);
    lv_obj_set_width(button, width);
    lv_obj_set_style_shadow_width(button, 0, 0);
    clock_tint(button, bg, 12);
    lv_obj_set_style_text_color(lv_obj_get_child(button, 0), lv_color_hex(fg), 0);
    clock_style_action(button);
    return button;
}

static void clock_sync_row(unsigned int index, bool enabled)
{
    lv_obj_t *toggle = s_rows[index].toggle;
    lv_obj_t *time = s_rows[index].time;

    if (toggle == NULL || lv_obj_has_state(toggle, LV_STATE_CHECKED) == enabled) {
        return;
    }
    if (enabled) {
        lv_obj_add_state(toggle, LV_STATE_CHECKED);
    } else {
        lv_obj_clear_state(toggle, LV_STATE_CHECKED);
    }
    lv_obj_set_style_text_color(time, lv_color_hex(enabled ? CLOCK_INK : CLOCK_MUTED), 0);
}

static void clock_summary(const struct tm *now)
{
    static const char *const days[] = {
        UI_CLOCK_DAY_SUN, UI_CLOCK_DAY_MON, UI_CLOCK_DAY_TUE, UI_CLOCK_DAY_WED,
        UI_CLOCK_DAY_THU, UI_CLOCK_DAY_FRI, UI_CLOCK_DAY_SAT,
    };
    clock_alarm_next_t next;
    char text[96];

    if (s_layout.summary == NULL) {
        return;
    }
    const bool has_next = s_timer != NULL && now != NULL && im_clock_alarm_next(now, &next);
    if (s_layout.summary_time != NULL) {
        char value[16] = "--:--";
        if (has_next) {
            snprintf(value, sizeof(value), "%02u:%02u", next.hour, next.minute);
        }
        clock_update_label(s_layout.summary_time, value);
    }
    if (s_feedback != NULL) {
        clock_update_label(s_layout.summary, s_feedback);
    } else if (s_timer == NULL) {
        clock_update_label(s_layout.summary, UI_CLOCK_SERVICE_UNAVAILABLE);
    } else if (now == NULL) {
        clock_update_label(s_layout.summary, UI_CLOCK_SET_TIME);
    } else if (!has_next) {
        clock_update_label(s_layout.summary, UI_CLOCK_NO_UPCOMING_ALARMS);
    } else {
        const char *day = next.days_away == 0U ? UI_CLOCK_TODAY :
                          next.days_away == 1U ? UI_CLOCK_TOMORROW :
                          days[(now->tm_wday + (int)next.days_away) % 7];
        if (s_layout.summary_time != NULL) {
            snprintf(text, sizeof(text), "%s", day);
        } else {
            snprintf(text, sizeof(text), UI_CLOCK_NEXT_ALARM_FMT,
                     day, next.hour, next.minute);
        }
        clock_update_label(s_layout.summary, text);
    }
}

static void clock_popup_deleted(lv_event_t *event)
{
    (void)event;
    s_popup = NULL;
    s_popup_status = NULL;
    s_popup_snooze = NULL;
}

static void clock_stop_clicked(lv_event_t *event)
{
    (void)event;
    im_clock_alarm_stop();
    lv_obj_del(s_popup);
}

static void clock_snooze_clicked(lv_event_t *event)
{
    (void)event;
    if (im_clock_alarm_snooze()) {
        lv_obj_del(s_popup);
    }
}

static void clock_show_popup(void)
{
    lv_obj_t *panel;
    lv_obj_t *buttons;

    if (s_popup != NULL) {
        return;
    }
    /* Top-layer modal survives navigation and prevents clicks through to the page. */
    s_popup = lv_obj_create(lv_layer_top());
    lv_obj_remove_style_all(s_popup);
    lv_obj_set_size(s_popup, LV_PCT(100), LV_PCT(100));
    lv_obj_center(s_popup);
    lv_obj_set_style_bg_color(s_popup, lv_color_black(), 0);
    lv_obj_set_style_bg_opa(s_popup, LV_OPA_50, 0);
    lv_obj_add_flag(s_popup, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_clear_flag(s_popup, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_event_cb(s_popup, clock_popup_deleted, LV_EVENT_DELETE, NULL);

    panel = lv_obj_create(s_popup);
    lv_obj_set_width(panel, LV_PCT(80));
    lv_obj_set_style_max_width(panel, 420, 0);
    lv_obj_set_height(panel, LV_SIZE_CONTENT);
    lv_obj_set_flex_flow(panel, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_align(panel, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_row(panel, 16, 0);
    lv_obj_clear_flag(panel, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_center(panel);
    if (UI_LANDSCAPE_PANEL_UI) {
        clock_panel_style(panel);
        lv_obj_set_style_pad_all(panel, 18, 0);
    }

    clock_label(panel, UI_CLOCK_TITLE, &jz_ui_font_16);
    s_popup_status = clock_label(panel, UI_CLOCK_WAITING_FOR_AUDIO, &jz_ui_font_16);
    buttons = lv_obj_create(panel);
    lv_obj_remove_style_all(buttons);
    lv_obj_set_size(buttons, LV_PCT(100), LV_SIZE_CONTENT);
    lv_obj_set_flex_flow(buttons, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(buttons, LV_FLEX_ALIGN_SPACE_EVENLY, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    if (UI_LANDSCAPE_PANEL_UI) {
        clock_action(buttons, UI_CLOCK_STOP_ALARM, clock_stop_clicked,
                     112, CLOCK_PRIMARY, CLOCK_ON_PRIMARY);
        s_popup_snooze = clock_action(buttons, UI_CLOCK_SNOOZE, clock_snooze_clicked,
                                      112, CLOCK_TINT, CLOCK_INK);
    } else {
        clock_button(buttons, UI_CLOCK_STOP_ALARM, clock_stop_clicked);
        s_popup_snooze = clock_button(buttons, UI_CLOCK_SNOOZE, clock_snooze_clicked);
    }
}

static void clock_tick(lv_timer_t *timer)
{
    struct tm now;
    bool valid;

    (void)timer;
    valid = im_clock_alarm_check(&now);
    if (s_list != NULL) {
        for (unsigned int i = 0U; i < im_clock_alarm_count(); ++i) {
            clock_alarm_t alarm;
            if (im_clock_alarm_get(i, &alarm)) {
                clock_sync_row(i, alarm.enabled);
            }
        }
        clock_summary(valid ? &now : NULL);
    }

    clock_alarm_status_t status = im_clock_alarm_status();
    if (status == CLOCK_ALARM_RINGING || status == CLOCK_ALARM_WAITING) {
        clock_show_popup();
        if (im_clock_alarm_can_snooze()) {
            lv_obj_clear_flag(s_popup_snooze, LV_OBJ_FLAG_HIDDEN);
        } else {
            lv_obj_add_flag(s_popup_snooze, LV_OBJ_FLAG_HIDDEN);
        }
        clock_update_label(s_popup_status, status == CLOCK_ALARM_RINGING ?
                           UI_CLOCK_RINGING : UI_CLOCK_WAITING_FOR_AUDIO);
    } else if (s_popup != NULL) {
        lv_obj_del(s_popup);
    }
}

void im_clock_init(void)
{
    if (s_timer != NULL) {
        return;
    }
    s_timer = lv_timer_create(clock_tick, CLOCK_CHECK_MS, NULL);
    if (s_timer == NULL) {
        IM_LOGE("clock: cannot create alarm timer");
        return;
    }
    if (!im_clock_alarm_start()) {
        lv_timer_del(s_timer);
        s_timer = NULL;
    }
}

bool im_clock_next_alarm(const struct tm *now, unsigned int *hour,
                         unsigned int *minute, unsigned int *days_away)
{
    clock_alarm_next_t next;
    if (s_timer == NULL || now == NULL || hour == NULL || minute == NULL || days_away == NULL ||
        !im_clock_alarm_next(now, &next)) {
        return false;
    }
    *hour = next.hour;
    *minute = next.minute;
    *days_away = next.days_away;
    return true;
}

void im_clock_home_icon_create(lv_obj_t *parent)
{
    lv_obj_t *icon = clock_label(parent, LV_SYMBOL_BELL, &lv_font_montserrat_48);
    lv_obj_set_style_text_color(icon, lv_color_hex(CLOCK_ACCENT), 0);
    lv_obj_center(icon);
}

static void clock_page_deleted(lv_event_t *event)
{
    (void)event;
    if (s_keyboard != NULL) {
        jz_lv_keyboard_destroy(s_keyboard);
        s_keyboard = NULL;
    }
    s_page = NULL;
    s_list = NULL;
    s_layout = (clock_layout_t){0};
    s_feedback = NULL;
    memset(s_rows, 0, sizeof(s_rows));
}

static void clock_back_clicked(lv_event_t *event)
{
    (void)event;
    ui_switch_page(PAGE_MAIN);
}

lv_obj_t *clock_box(lv_obj_t *parent)
{
    lv_obj_t *box = lv_obj_create(parent);
    lv_obj_remove_style_all(box);
    lv_obj_clear_flag(box, LV_OBJ_FLAG_SCROLLABLE);
    return box;
}

static const char *clock_save_message(clock_alarm_result_t result)
{
    return result == CLOCK_ALARM_TIME_NOT_READY ?
        UI_CLOCK_SET_TIME_FIRST : UI_CLOCK_SAVE_FAILED;
}

static void clock_open_editor(unsigned int index);

static void clock_edit_clicked(lv_event_t *event)
{
    clock_open_editor((unsigned int)(uintptr_t)lv_event_get_user_data(event));
}

static void clock_add_clicked(lv_event_t *event)
{
    (void)event;
    clock_open_editor(im_clock_alarm_count());
}

static void clock_toggle_changed(lv_event_t *event)
{
    unsigned int index = (unsigned int)(uintptr_t)lv_event_get_user_data(event);
    clock_alarm_t alarm;
    lv_obj_t *toggle = lv_event_get_target(event);

    if (!im_clock_alarm_get(index, &alarm)) {
        return;
    }
    alarm.enabled = lv_obj_has_state(toggle, LV_STATE_CHECKED);
    clock_alarm_result_t result = im_clock_alarm_save(index, &alarm);
    if (result != CLOCK_ALARM_SAVE_OK) {
        clock_sync_row(index, !alarm.enabled);
        s_feedback = clock_save_message(result);
        clock_summary(NULL);
        return;
    }
    s_feedback = NULL;
    lv_obj_set_style_text_color(s_rows[index].time, lv_color_hex(alarm.enabled ? CLOCK_INK : CLOCK_MUTED), 0);
}

static lv_obj_t *clock_create_row(unsigned int index, const clock_alarm_t *alarm)
{
    lv_obj_t *row = clock_box(s_list);
    lv_obj_t *edit = clock_box(row);
    lv_obj_t *details;
    lv_obj_t *label;
    char time[6];

    lv_obj_set_size(row, LV_PCT(100), 88);
    clock_tint(row, CLOCK_SURFACE, 18);
    clock_style_row(row);
    lv_obj_set_flex_flow(row, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(row, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_hor(row, 16, 0);
    lv_obj_set_style_pad_column(row, 12, 0);

    lv_obj_set_height(edit, LV_PCT(100));
    lv_obj_set_flex_grow(edit, 1);
    lv_obj_set_flex_flow(edit, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(edit, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_column(edit, 18, 0);
    lv_obj_set_style_bg_color(edit, lv_color_hex(CLOCK_TINT), LV_STATE_PRESSED);
    lv_obj_set_style_bg_opa(edit, LV_OPA_50, LV_STATE_PRESSED);
    lv_obj_set_style_radius(edit, 12, 0);
    lv_obj_add_flag(edit, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(edit, clock_edit_clicked, LV_EVENT_CLICKED, (void *)(uintptr_t)index);

    snprintf(time, sizeof(time), "%02u:%02u", alarm->hour, alarm->minute);
    s_rows[index].time = clock_label(edit, time, get_screen_width() < 420 ? &lv_font_montserrat_24 : &lv_font_montserrat_48);
    lv_obj_set_style_text_color(s_rows[index].time, lv_color_hex(alarm->enabled ? CLOCK_INK : CLOCK_MUTED), 0);
    details = clock_box(edit);
    lv_obj_set_flex_grow(details, 1);
    lv_obj_set_height(details, LV_SIZE_CONTENT);
    lv_obj_set_flex_flow(details, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_style_pad_row(details, 3, 0);
    label = clock_label(details, alarm->name[0] != '\0' ? alarm->name : UI_CLOCK_TITLE, &jz_ui_font_16);
    lv_obj_set_width(label, LV_PCT(100));
    lv_label_set_long_mode(label, LV_LABEL_LONG_DOT);
    lv_obj_set_style_text_color(label, lv_color_hex(CLOCK_INK), 0);
    label = clock_label(details, s_repeat_labels[alarm->repeat], &jz_ui_font_16);
    lv_obj_set_style_text_color(label, lv_color_hex(CLOCK_MUTED), 0);
    clock_layout_add_edit_chevron(edit);

    lv_obj_t *toggle = lv_switch_create(row);
    s_rows[index].toggle = toggle;
    lv_obj_set_size(toggle, 52, 28);
    lv_obj_set_ext_click_area(toggle, 8);
    lv_obj_set_style_bg_color(toggle, lv_color_hex(CLOCK_TRACK), LV_PART_MAIN);
    lv_obj_set_style_bg_color(toggle, lv_color_hex(CLOCK_ACCENT), LV_PART_INDICATOR | LV_STATE_CHECKED);
    lv_obj_set_style_bg_color(toggle, lv_color_white(), LV_PART_KNOB);
    clock_style_switch(toggle);
    if (alarm->enabled) {
        lv_obj_add_state(toggle, LV_STATE_CHECKED);
    }
    lv_obj_add_event_cb(toggle, clock_toggle_changed, LV_EVENT_VALUE_CHANGED, (void *)(uintptr_t)index);
    return row;
}

static void clock_render_rows(unsigned int reveal_index)
{
    unsigned int count = im_clock_alarm_count();
    unsigned int order[CLOCK_ALARM_MAX];
    unsigned int times[CLOCK_ALARM_MAX];
    clock_alarm_t alarm;
    lv_obj_t *reveal = NULL;

    lv_obj_clean(s_list);
    memset(s_rows, 0, sizeof(s_rows));
    if (s_layout.alarm_count != NULL) {
        lv_label_set_text_fmt(s_layout.alarm_count, UI_CLOCK_ALARM_COUNT_FMT, count);
    }
    for (unsigned int i = 0U; i < count; ++i) {
        im_clock_alarm_get(i, &alarm);
        times[i] = 60U * alarm.hour + alarm.minute;
        unsigned int pos = i;
        while (pos > 0U && times[order[pos - 1U]] > times[i]) {
            order[pos] = order[pos - 1U];
            --pos;
        }
        order[pos] = i;
    }
    for (unsigned int i = 0U; i < count; ++i) {
        unsigned int index = order[i];
        im_clock_alarm_get(index, &alarm);
        lv_obj_t *row = clock_create_row(index, &alarm);
        if (index == reveal_index) {
            reveal = row;
        }
    }
    if (count == 0U) {
        lv_obj_t *empty = clock_label(s_list, UI_CLOCK_EMPTY_LIST,
                                     &jz_ui_font_16);
        lv_obj_set_width(empty, LV_PCT(100));
        lv_obj_set_style_pad_top(empty, 28, 0);
        lv_obj_set_style_text_align(empty, LV_TEXT_ALIGN_CENTER, 0);
        lv_obj_set_style_text_color(empty, lv_color_hex(CLOCK_MUTED), 0);
    }
    const bool full = count == CLOCK_ALARM_MAX;
    if (full) {
        lv_obj_add_state(s_layout.add, LV_STATE_DISABLED);
    } else {
        lv_obj_clear_state(s_layout.add, LV_STATE_DISABLED);
    }
    clock_layout_update_add(s_layout.add, full);
    if (reveal != NULL) {
        lv_obj_scroll_to_view(reveal, LV_ANIM_OFF);
    }
}

static void clock_keyboard_close(void)
{
    if (s_keyboard != NULL) {
        jz_lv_keyboard_destroy(s_keyboard);
        s_keyboard = NULL;
        lv_obj_center(s_editor_panel);
    }
}

static void clock_keyboard_finished(lv_event_t *event)
{
    (void)event;
    clock_keyboard_close();
}

static void clock_name_clicked(lv_event_t *event)
{
    (void)event;
    if (s_keyboard != NULL) {
        return;
    }
    s_keyboard = jz_lv_keyboard_create(s_name_input);
    if (s_keyboard != NULL) {
        clock_style_keyboard(s_keyboard);
        lv_obj_add_event_cb(s_keyboard, clock_keyboard_finished, LV_EVENT_READY, NULL);
        lv_obj_add_event_cb(s_keyboard, clock_keyboard_finished, LV_EVENT_CANCEL, NULL);
        lv_obj_align(s_editor_panel, LV_ALIGN_TOP_MID, 0, 8);
    }
}

static void clock_time_format(char digits[3], unsigned int value)
{
    digits[0] = (char)('0' + value / 10U);
    digits[1] = (char)('0' + value % 10U);
    digits[2] = '\0';
}

static lv_obj_t *clock_time_button(lv_obj_t *parent, lv_event_cb_t clicked)
{
    lv_obj_t *button = clock_action(parent, "", clicked, 76, CLOCK_TINT, CLOCK_ACCENT);
    lv_obj_set_height(button, 58);
    lv_obj_set_style_text_font(lv_obj_get_child(button, 0), &lv_font_montserrat_24, 0);
    return button;
}

static void clock_update_edit_time(void)
{
    char digits[3];

    for (unsigned int i = 0; i < CLOCK_TIME_FIELD_COUNT; ++i) {
        clock_time_format(digits, s_edit_time[i]);
        clock_update_label(lv_obj_get_child(s_time_buttons[i], 0), digits);
    }
}

static void clock_time_pad_update(const char *message)
{
    for (unsigned int i = 0; i < CLOCK_TIME_FIELD_COUNT; ++i) {
        lv_obj_t *button = s_time_pad.buttons[i];
        lv_obj_t *label = lv_obj_get_child(button, 0);
        bool selected = i == s_time_pad.active_field;
        clock_tint(button, selected ? CLOCK_PRIMARY : CLOCK_TINT, 12);
        lv_obj_set_style_text_color(label, lv_color_hex(selected ? CLOCK_ON_PRIMARY : CLOCK_ACCENT), 0);
        clock_update_label(label, s_time_pad.digits[i][0] != '\0' ? s_time_pad.digits[i] : "--");
    }
    clock_update_label(s_time_pad.message, message);
}

static void clock_time_pad_select(lv_event_t *event)
{
    s_time_pad.active_field = lv_event_get_target(event) == s_time_pad.buttons[CLOCK_TIME_HOUR] ?
        CLOCK_TIME_HOUR : CLOCK_TIME_MINUTE;
    s_time_pad.replace_on_digit = true;
    clock_time_pad_update("");
}

static const char *clock_time_pad_read(clock_time_field_t field, unsigned int *value)
{
    /* Only the numeric keypad can populate these two-digit buffers. */
    const char *digits = s_time_pad.digits[field];
    unsigned int limit = field == CLOCK_TIME_HOUR ? 23U : 59U;

    if (digits[0] != '\0') {
        *value = (unsigned int)(digits[0] - '0');
        if (digits[1] != '\0') {
            *value = *value * 10U + (unsigned int)(digits[1] - '0');
        }
        if (*value <= limit) {
            return NULL;
        }
    }
    return field == CLOCK_TIME_HOUR ? UI_CLOCK_HOUR_HINT : UI_CLOCK_MINUTE_HINT;
}

static void clock_time_pad_key(lv_event_t *event)
{
    lv_obj_t *keypad = lv_event_get_target(event);
    const char *key = lv_btnmatrix_get_btn_text(keypad, lv_btnmatrix_get_selected_btn(keypad));
    clock_time_field_t field = s_time_pad.active_field;
    char *digits = s_time_pad.digits[field];
    size_t len = strlen(digits);
    const char *message = NULL;
    unsigned int value;

    if (key == NULL) {
        return;
    }
    if (strcmp(key, LV_SYMBOL_BACKSPACE) == 0) {
        if (len != 0U) {
            digits[len - 1U] = '\0';
        }
        s_time_pad.replace_on_digit = false;
    } else if (key[0] >= '0' && key[0] <= '9') {
        if (s_time_pad.replace_on_digit || len == 2U) {
            len = 0U;
        }
        digits[len++] = key[0];
        digits[len] = '\0';
        s_time_pad.replace_on_digit = false;
        if (len == 2U) {
            message = clock_time_pad_read(field, &value);
            if (message == NULL && field == CLOCK_TIME_HOUR) {
                s_time_pad.active_field = CLOCK_TIME_MINUTE;
                s_time_pad.replace_on_digit = true;
            }
        }
    }
    clock_time_pad_update(message != NULL ? message : "");
}

static void clock_time_pad_deleted(lv_event_t *event)
{
    (void)event;
    memset(&s_time_pad, 0, sizeof(s_time_pad));
}

static void clock_time_pad_cancel(lv_event_t *event)
{
    (void)event;
    lv_obj_del(s_time_pad.overlay);
}

static void clock_time_pad_confirm(lv_event_t *event)
{
    unsigned int time[CLOCK_TIME_FIELD_COUNT];

    for (unsigned int i = 0; i < CLOCK_TIME_FIELD_COUNT; ++i) {
        const char *message = clock_time_pad_read((clock_time_field_t)i, &time[i]);
        if (message != NULL) {
            s_time_pad.active_field = (clock_time_field_t)i;
            s_time_pad.replace_on_digit = true;
            clock_time_pad_update(message);
            return;
        }
    }
    memcpy(s_edit_time, time, sizeof(s_edit_time));
    clock_update_edit_time();
    clock_time_pad_cancel(event);
}

static void clock_time_pad_open(lv_event_t *event)
{
    static const char *keys[] = {
        "1", "2", "3", "\n",
        "4", "5", "6", "\n",
        "7", "8", "9", "\n",
        "0", LV_SYMBOL_BACKSPACE, "",
    };
    bool wide = get_screen_width() >= 640;
    lv_obj_t *panel;
    lv_obj_t *body;
    lv_obj_t *preview;
    lv_obj_t *time_row;
    lv_obj_t *keypad;
    lv_obj_t *actions;

    if (s_time_pad.overlay != NULL) {
        return;
    }
    clock_keyboard_close();
    s_time_pad.active_field = lv_event_get_target(event) == s_time_buttons[CLOCK_TIME_HOUR] ?
        CLOCK_TIME_HOUR : CLOCK_TIME_MINUTE;
    s_time_pad.replace_on_digit = true;
    for (unsigned int i = 0; i < CLOCK_TIME_FIELD_COUNT; ++i) {
        clock_time_format(s_time_pad.digits[i], s_edit_time[i]);
    }

    s_time_pad.overlay = clock_box(s_editor);
    lv_obj_set_size(s_time_pad.overlay, LV_PCT(100), LV_PCT(100));
    lv_obj_add_flag(s_time_pad.overlay, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_style_bg_color(s_time_pad.overlay, lv_color_black(), 0);
    lv_obj_set_style_bg_opa(s_time_pad.overlay, LV_OPA_50, 0);
    lv_obj_add_event_cb(s_time_pad.overlay, clock_time_pad_deleted, LV_EVENT_DELETE, NULL);

    panel = clock_box(s_time_pad.overlay);
    lv_obj_set_size(panel, LV_PCT(92), LV_SIZE_CONTENT);
    lv_obj_set_style_max_width(panel, 520, 0);
    clock_panel_style(panel);
    lv_obj_set_style_text_color(panel, lv_color_hex(CLOCK_INK), 0);
    lv_obj_set_style_pad_all(panel, 14, 0);
    lv_obj_set_style_pad_row(panel, 8, 0);
    lv_obj_set_flex_flow(panel, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_align(panel, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_center(panel);
    clock_label(panel, UI_CLOCK_ENTER_ALARM_TIME, &jz_ui_font_16);

    body = clock_box(panel);
    lv_obj_set_size(body, LV_PCT(100), wide ? 208 : 286);
    lv_obj_set_style_pad_gap(body, 12, 0);
    lv_obj_set_flex_flow(body, wide ? LV_FLEX_FLOW_ROW : LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_align(body, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);

    preview = clock_box(body);
    lv_obj_set_size(preview, wide ? 184 : LV_PCT(100), 82);
    lv_obj_set_flex_flow(preview, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_align(preview, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_row(preview, 4, 0);
    time_row = clock_box(preview);
    lv_obj_set_size(time_row, LV_PCT(100), 58);
    lv_obj_set_flex_flow(time_row, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(time_row, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_column(time_row, 6, 0);
    s_time_pad.buttons[CLOCK_TIME_HOUR] = clock_time_button(time_row, clock_time_pad_select);
    clock_label(time_row, ":", &lv_font_montserrat_24);
    s_time_pad.buttons[CLOCK_TIME_MINUTE] = clock_time_button(time_row, clock_time_pad_select);
    s_time_pad.message = clock_label(preview, "", &jz_ui_font_16);
    lv_obj_set_style_text_color(s_time_pad.message, lv_color_hex(CLOCK_ERROR), 0);

    keypad = lv_btnmatrix_create(body);
    lv_btnmatrix_set_map(keypad, keys);
    lv_btnmatrix_set_btn_ctrl_all(keypad, LV_BTNMATRIX_CTRL_CLICK_TRIG | LV_BTNMATRIX_CTRL_NO_REPEAT);
    lv_obj_set_size(keypad, LV_PCT(100), wide ? LV_PCT(100) : 192);
    if (wide) {
        lv_obj_set_flex_grow(keypad, 1);
    }
    lv_obj_set_style_bg_opa(keypad, LV_OPA_TRANSP, LV_PART_MAIN);
    lv_obj_set_style_border_width(keypad, 0, LV_PART_MAIN);
    lv_obj_set_style_pad_all(keypad, 0, LV_PART_MAIN);
    lv_obj_set_style_pad_gap(keypad, 6, LV_PART_MAIN);
    lv_obj_set_style_text_font(keypad, &lv_font_montserrat_24, LV_PART_ITEMS);
    clock_style_keypad(keypad);
    lv_obj_add_event_cb(keypad, clock_time_pad_key, LV_EVENT_VALUE_CHANGED, NULL);

    actions = clock_box(panel);
    lv_obj_set_size(actions, LV_PCT(100), 46);
    lv_obj_set_flex_flow(actions, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(actions, LV_FLEX_ALIGN_SPACE_EVENLY, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    clock_action(actions, UI_CLOCK_CANCEL, clock_time_pad_cancel, 92, CLOCK_BG, CLOCK_INK);
    clock_action(actions, UI_CLOCK_CONFIRM, clock_time_pad_confirm, 92, CLOCK_PRIMARY, CLOCK_ON_PRIMARY);
    clock_time_pad_update("");
}

static void clock_editor_deleted(lv_event_t *event)
{
    (void)event;
    s_editor = NULL;
    s_editor_panel = NULL;
    s_editor_message = NULL;
    memset(s_time_buttons, 0, sizeof(s_time_buttons));
    s_repeat_dropdown = NULL;
    s_name_input = NULL;
}

static void clock_editor_close(lv_event_t *event)
{
    (void)event;
    clock_keyboard_close();
    lv_obj_del(s_editor);
}

static void clock_editor_save(lv_event_t *event)
{
    unsigned int index = s_edit_index;
    clock_alarm_t alarm = { .enabled = true };
    (void)im_clock_alarm_get(index, &alarm);
    alarm.hour = s_edit_time[CLOCK_TIME_HOUR];
    alarm.minute = s_edit_time[CLOCK_TIME_MINUTE];
    alarm.repeat = (clock_repeat_t)lv_dropdown_get_selected(s_repeat_dropdown);
    snprintf(alarm.name, sizeof(alarm.name), "%s", lv_textarea_get_text(s_name_input));

    clock_alarm_result_t result = im_clock_alarm_save(index, &alarm);
    if (result != CLOCK_ALARM_SAVE_OK) {
        clock_update_label(s_editor_message, clock_save_message(result));
        return;
    }
    s_feedback = NULL;
    clock_editor_close(event);
    clock_render_rows(index);
}

static void clock_editor_delete_alarm(lv_event_t *event)
{
    if (!im_clock_alarm_remove(s_edit_index)) {
        clock_update_label(s_editor_message, clock_save_message(CLOCK_ALARM_SAVE_ERROR));
        return;
    }
    s_feedback = NULL;
    clock_editor_close(event);
    clock_render_rows(CLOCK_ALARM_MAX);
}

static void clock_open_editor(unsigned int index)
{
    clock_alarm_t alarm = { .hour = 7U, .repeat = CLOCK_REPEAT_DAILY };
    bool existing = im_clock_alarm_get(index, &alarm);
    lv_obj_t *time_row;
    lv_obj_t *fields;
    lv_obj_t *actions;

    if (s_editor != NULL || index >= CLOCK_ALARM_MAX) {
        return;
    }
    s_edit_index = index;
    s_editor = clock_box(s_page);
    lv_obj_set_size(s_editor, LV_PCT(100), LV_PCT(100));
    lv_obj_add_flag(s_editor, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_style_bg_color(s_editor, lv_color_black(), 0);
    lv_obj_set_style_bg_opa(s_editor, LV_OPA_50, 0);
    lv_obj_add_event_cb(s_editor, clock_editor_deleted, LV_EVENT_DELETE, NULL);

    s_editor_panel = clock_box(s_editor);
    lv_obj_set_width(s_editor_panel, LV_PCT(90));
    lv_obj_set_style_max_width(s_editor_panel, 470, 0);
    lv_obj_set_height(s_editor_panel, LV_SIZE_CONTENT);
    clock_panel_style(s_editor_panel);
    lv_obj_set_style_text_color(s_editor_panel, lv_color_hex(CLOCK_INK), 0);
    lv_obj_set_style_pad_all(s_editor_panel, 14, 0);
    lv_obj_set_style_pad_row(s_editor_panel, 8, 0);
    lv_obj_set_flex_flow(s_editor_panel, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_align(s_editor_panel, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_center(s_editor_panel);
    clock_label(s_editor_panel, existing ? UI_CLOCK_EDIT_ALARM : UI_CLOCK_NEW_ALARM, &jz_ui_font_16);

    time_row = clock_box(s_editor_panel);
    lv_obj_set_size(time_row, LV_PCT(100), 58);
    lv_obj_set_flex_flow(time_row, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(time_row, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_column(time_row, 8, 0);
    s_edit_time[CLOCK_TIME_HOUR] = alarm.hour;
    s_edit_time[CLOCK_TIME_MINUTE] = alarm.minute;
    s_time_buttons[CLOCK_TIME_HOUR] = clock_time_button(time_row, clock_time_pad_open);
    clock_label(time_row, ":", &lv_font_montserrat_24);
    s_time_buttons[CLOCK_TIME_MINUTE] = clock_time_button(time_row, clock_time_pad_open);
    clock_update_edit_time();

    fields = clock_box(s_editor_panel);
    lv_obj_set_size(fields, LV_PCT(100), LV_SIZE_CONTENT);
    lv_obj_set_layout(fields, LV_LAYOUT_GRID);
    static const lv_coord_t columns[] = { LV_GRID_FR(1), LV_GRID_FR(2), LV_GRID_TEMPLATE_LAST };
    static const lv_coord_t rows[] = { 44, 44, LV_GRID_TEMPLATE_LAST };
    lv_obj_set_grid_dsc_array(fields, columns, rows);
    lv_obj_set_style_pad_row(fields, 7, 0);
    lv_obj_set_grid_cell(clock_label(fields, UI_CLOCK_REPEAT, &jz_ui_font_16),
                         LV_GRID_ALIGN_START, 0, 1, LV_GRID_ALIGN_CENTER, 0, 1);
    s_repeat_dropdown = lv_dropdown_create(fields);
    lv_obj_set_style_text_font(s_repeat_dropdown, &jz_ui_font_16, LV_PART_MAIN);
    lv_obj_set_style_text_font(s_repeat_dropdown, &lv_font_montserrat_16, LV_PART_INDICATOR);
    lv_dropdown_set_options_static(s_repeat_dropdown, UI_CLOCK_REPEAT_OPTIONS);
    lv_obj_t *repeat_list = lv_dropdown_get_list(s_repeat_dropdown);
    lv_obj_set_style_text_font(repeat_list, &jz_ui_font_16, 0);
    clock_style_repeat(s_repeat_dropdown, repeat_list);
    lv_dropdown_set_selected(s_repeat_dropdown, (uint16_t)alarm.repeat);
    lv_obj_set_grid_cell(s_repeat_dropdown, LV_GRID_ALIGN_STRETCH, 1, 1, LV_GRID_ALIGN_STRETCH, 0, 1);

    lv_obj_set_grid_cell(clock_label(fields, UI_CLOCK_NAME, &jz_ui_font_16),
                         LV_GRID_ALIGN_START, 0, 1, LV_GRID_ALIGN_CENTER, 1, 1);
    s_name_input = lv_textarea_create(fields);
    lv_obj_set_style_text_font(s_name_input, &jz_ui_font_16, 0);
    clock_style_name(s_name_input);
    lv_textarea_set_one_line(s_name_input, true);
    lv_textarea_set_max_length(s_name_input, CLOCK_ALARM_NAME_MAX);
    lv_textarea_set_placeholder_text(s_name_input, UI_CLOCK_TITLE);
    lv_textarea_set_text(s_name_input, alarm.name);
    lv_obj_set_grid_cell(s_name_input, LV_GRID_ALIGN_STRETCH, 1, 1, LV_GRID_ALIGN_STRETCH, 1, 1);
    lv_obj_add_event_cb(s_name_input, clock_name_clicked, LV_EVENT_CLICKED, NULL);

    s_editor_message = clock_label(s_editor_panel, "", &jz_ui_font_16);
    lv_obj_set_style_text_color(s_editor_message, lv_color_hex(CLOCK_ERROR), 0);
    actions = clock_box(s_editor_panel);
    lv_obj_set_size(actions, LV_PCT(100), LV_SIZE_CONTENT);
    lv_obj_set_flex_flow(actions, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(actions, LV_FLEX_ALIGN_SPACE_EVENLY, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    if (existing) {
        clock_action(actions, UI_CLOCK_DELETE, clock_editor_delete_alarm, 68, CLOCK_DANGER, CLOCK_ERROR);
    }
    clock_action(actions, UI_CLOCK_CANCEL, clock_editor_close, 68, CLOCK_BG, CLOCK_INK);
    clock_action(actions, UI_CLOCK_SAVE, clock_editor_save, 68, CLOCK_PRIMARY, CLOCK_ON_PRIMARY);
}

void im_clock_create_page(int page_id)
{
    lv_obj_t *page = lv_obj_create(NULL);

    if (page == NULL) {
        return;
    }
    s_page = page;
    lv_obj_set_size(page, get_screen_width(), get_screen_height());
    clock_tint(page, CLOCK_BG, 0);
    lv_obj_set_style_pad_all(page, 0, 0);
    lv_obj_clear_flag(page, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_event_cb(page, clock_page_deleted, LV_EVENT_DELETE, NULL);

    clock_layout_create(page, &s_layout, clock_back_clicked, clock_add_clicked);

    s_list = clock_box(s_layout.list_parent);
    lv_obj_set_width(s_list, LV_PCT(100));
    lv_obj_set_flex_grow(s_list, 1);
    lv_obj_set_flex_flow(s_list, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_style_pad_row(s_list, 10, 0);
    lv_obj_add_flag(s_list, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_scroll_dir(s_list, LV_DIR_VER);
    lv_obj_set_scrollbar_mode(s_list, LV_SCROLLBAR_MODE_AUTO);
    lv_obj_set_style_width(s_list, 4, LV_PART_SCROLLBAR);
    lv_obj_set_style_radius(s_list, 2, LV_PART_SCROLLBAR);
    lv_obj_set_style_bg_color(s_list, lv_color_hex(CLOCK_TRACK), LV_PART_SCROLLBAR);
    lv_obj_set_style_bg_opa(s_list, LV_OPA_60, LV_PART_SCROLLBAR);
    clock_render_rows(CLOCK_ALARM_MAX);
    ui_set_page(page, page_id);
    clock_tick(NULL);
}
