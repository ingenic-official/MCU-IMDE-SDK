#include "im_config.h"
#include "ui_theme_style.h"

#include "im_status_bar.h"
#include "ui_common.h"
#include "ui_language_clock.h"
#include "../ui_clock_layout.h"
#include "../ui_clock_style.h"

void clock_layout_create(lv_obj_t *page, clock_layout_t *layout,
                         lv_event_cb_t back_clicked, lv_event_cb_t add_clicked)
{
    lv_obj_t *header;
    lv_obj_t *content;
    lv_obj_t *title;
    lv_obj_t *back;

    im_status_bar_create(page);
    content = clock_box(page);
    lv_obj_set_width(content, LV_PCT(92));
    lv_obj_set_style_max_width(content, 760, 0);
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
    layout->summary = clock_label(content, "", &jz_ui_font_16);
    lv_obj_set_style_text_color(layout->summary, lv_color_hex(CLOCK_MUTED), 0);
    layout->list_parent = content;
}

void clock_layout_update_add(lv_obj_t *add, bool full)
{
    lv_label_set_text(lv_obj_get_child(add, 0),
                      full ? UI_CLOCK_LIST_FULL : UI_CLOCK_NEW_ALARM_BUTTON);
}

void clock_layout_add_edit_chevron(lv_obj_t *edit)
{
    (void)edit;
}
