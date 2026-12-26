#include "im_config.h"
#include "ui_theme_style.h"

#include "im_status_bar.h"
#include "ui_common.h"
#include "ui_language_clock.h"
#include "ui_panel_icons_landscape.h"
#include "ui_panel_paint_landscape.h"
#include "../ui_clock_layout.h"
#include "../ui_clock_style.h"

void clock_layout_create(lv_obj_t *page, clock_layout_t *layout,
                         lv_event_cb_t back_clicked, lv_event_cb_t add_clicked)
{
    lv_obj_t *header;
    lv_obj_t *content;
    lv_obj_t *title;
    lv_obj_t *back;
    lv_obj_t *list_parent;
    const bool split = get_screen_width() >= 640 && get_screen_height() >= 320;

    ui_panel_paint(page, UI_PANEL_PAINT_PAGE);
    im_status_bar_create_panel(page);
    content = clock_box(page);
    lv_obj_set_width(content, LV_PCT(92));
    lv_obj_set_height(content, get_screen_height() - UI_STATUS_BAR_HEIGHT - 24);
    lv_obj_align(content, LV_ALIGN_TOP_MID, 0, UI_STATUS_BAR_HEIGHT + 12);
    lv_obj_set_flex_flow(content, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_style_pad_row(content, 10, 0);

    header = clock_box(content);
    lv_obj_set_size(header, LV_PCT(100), 50);
    back = clock_action(header, LV_SYMBOL_LEFT, back_clicked, 46, CLOCK_TINT, CLOCK_ACCENT);
    lv_obj_align(back, LV_ALIGN_LEFT_MID, 0, 0);
    lv_obj_set_style_text_font(lv_obj_get_child(back, 0), &lv_font_montserrat_20, 0);
    title = clock_label(header, UI_CLOCK_TITLE, &jz_ui_font_16);
    lv_obj_align(title, LV_ALIGN_LEFT_MID, 60, 0);
    layout->add = clock_action(header, UI_CLOCK_NEW_ALARM_BUTTON, add_clicked,
                               128, CLOCK_PRIMARY, CLOCK_ON_PRIMARY);
    lv_obj_align(layout->add, LV_ALIGN_RIGHT_MID, 0, 0);
    list_parent = content;
    const bool full = get_screen_height() >= 490 && get_screen_width() >= 700;
    const lv_coord_t title_x = full ? 104 : 60;
    lv_obj_set_height(header, full ? 78 : 60);
    lv_obj_set_size(back, 54, 54);
    lv_obj_align(back, LV_ALIGN_LEFT_MID, 0, 0);
    lv_label_set_text(lv_obj_get_child(back, 0), "");
    lv_obj_t *home_icon = ui_panel_icon(back, UI_PANEL_ICON_HOME, ui_panel_arrow_color(), 17);
    lv_obj_center(home_icon);
    if (full) {
        lv_obj_set_pos(ui_panel_badge(header, UI_PANEL_ICON_ALARM, 34, 20), 58, 8);
    }
    lv_obj_set_style_text_font(title, &jz_ui_font_20, 0);
    lv_obj_align(title, LV_ALIGN_TOP_LEFT, title_x, 17);
    lv_obj_t *eyebrow = ui_panel_label(header, UI_CLOCK_EYEBROW, &lv_font_montserrat_12, ui_panel_eyebrow());
    lv_obj_set_style_text_letter_space(eyebrow, 2, 0);
    lv_obj_set_pos(eyebrow, title_x, 0);
    if (full) {
        lv_obj_t *desc = clock_label(header, UI_CLOCK_DESCRIPTION, &jz_ui_font_16);
        lv_obj_set_style_text_color(desc, lv_color_hex(CLOCK_MUTED), 0);
        lv_obj_set_pos(desc, title_x, 47);
    }
    lv_obj_align(lv_obj_get_child(layout->add, 0), LV_ALIGN_CENTER, 9, 0);
    lv_obj_align(ui_panel_icon(layout->add, UI_PANEL_ICON_ADD, CLOCK_ON_PRIMARY, 18), LV_ALIGN_LEFT_MID, 8, 0);
    if (split) {
        lv_obj_t *row = clock_box(content);
        lv_obj_set_width(row, LV_PCT(100));
        if (full) {
            lv_obj_set_height(row, 368);
        } else {
            lv_obj_set_flex_grow(row, 1);
        }
        lv_obj_set_flex_flow(row, LV_FLEX_FLOW_ROW);
        lv_obj_set_style_pad_column(row, 16, 0);

        lv_obj_t *summary_card = clock_box(row);
        ui_panel_surface(summary_card, CLOCK_SURFACE, UI_THEME_LINE);
        ui_panel_paint(summary_card, UI_PANEL_PAINT_ALARM);
        lv_obj_set_size(summary_card, LV_PCT(35), LV_PCT(100));
        lv_obj_set_style_pad_all(summary_card, full ? 22 : 12, 0);
        lv_obj_set_flex_flow(summary_card, LV_FLEX_FLOW_COLUMN);
        lv_obj_set_flex_align(summary_card, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER);
        lv_obj_set_style_pad_row(summary_card, full ? 12 : 5, 0);
        lv_obj_set_style_text_color(clock_label(summary_card, UI_CLOCK_NEXT_ALARM, &jz_ui_font_16),
                                    lv_color_hex(CLOCK_MUTED), 0);
        lv_obj_t *badge_row = clock_box(summary_card);
        lv_obj_set_size(badge_row, LV_PCT(100), full ? 84 : 55);
        lv_obj_align(ui_panel_badge(badge_row, UI_PANEL_ICON_ALARM, full ? 62 : 48, full ? 34 : 27),
                     LV_ALIGN_BOTTOM_MID, 0, 0);
        layout->summary_time = clock_label(summary_card, "--:--",
                                    get_screen_height() >= 390 ? &lv_font_montserrat_48 : &lv_font_montserrat_24);
        lv_obj_set_width(layout->summary_time, LV_PCT(100));
        lv_obj_set_style_text_align(layout->summary_time, LV_TEXT_ALIGN_CENTER, 0);
        layout->summary = clock_label(summary_card, "", &jz_ui_font_16);
        lv_obj_set_width(layout->summary, LV_PCT(100));
        lv_obj_set_style_text_align(layout->summary, LV_TEXT_ALIGN_CENTER, 0);
        lv_label_set_long_mode(layout->summary, LV_LABEL_LONG_WRAP);

        list_parent = clock_box(row);
        ui_panel_surface(list_parent, CLOCK_SURFACE, UI_THEME_LINE);
        ui_panel_paint(list_parent, UI_PANEL_PAINT_CARD);
        lv_obj_set_height(list_parent, LV_PCT(100));
        lv_obj_set_flex_grow(list_parent, 1);
        lv_obj_set_style_pad_all(list_parent, 14, 0);
        lv_obj_set_style_pad_row(list_parent, 10, 0);
        lv_obj_set_flex_flow(list_parent, LV_FLEX_FLOW_COLUMN);
        lv_obj_t *list_heading = clock_box(list_parent);
        lv_obj_set_size(list_heading, LV_PCT(100), 32);
        lv_obj_align(clock_label(list_heading, UI_CLOCK_MY_ALARMS, &jz_ui_font_20),
                     LV_ALIGN_LEFT_MID, 0, 0);
        layout->alarm_count = ui_panel_label(list_heading, "", &jz_ui_font_16, CLOCK_MUTED);
        lv_obj_align(layout->alarm_count, LV_ALIGN_RIGHT_MID, 0, 0);
    } else {
        layout->summary = clock_label(content, "", &jz_ui_font_16);
    }
    lv_obj_set_style_text_color(layout->summary, lv_color_hex(CLOCK_MUTED), 0);
    layout->list_parent = list_parent;
}

void clock_layout_update_add(lv_obj_t *add, bool full)
{
    lv_label_set_text(lv_obj_get_child(add, 0), full ? UI_CLOCK_LIST_FULL : UI_CLOCK_ADD_ALARM);
    if (full) {
        lv_obj_add_flag(lv_obj_get_child(add, 1), LV_OBJ_FLAG_HIDDEN);
    } else {
        lv_obj_clear_flag(lv_obj_get_child(add, 1), LV_OBJ_FLAG_HIDDEN);
    }
}

void clock_layout_add_edit_chevron(lv_obj_t *edit)
{
    if (get_screen_width() >= 480) {
        lv_obj_t *chev = ui_panel_icon(edit, UI_PANEL_ICON_CHEV, ui_panel_arrow_color(), 17);
        lv_obj_set_width(chev, 22);
    }
}
