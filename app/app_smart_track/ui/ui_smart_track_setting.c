#include "lvgl.h"
#include "jz_lvgl_widget.h"
#include "jz_lvgl_style.h"

#include "ui_config.h"
#include "ui_language_smart_track.h"
#include "smart_track_app.h"
#include "smart_track_vf.h"
#include "ui_smart_track_setting.h"

#define UI_SMART_TRACK_SETTING_ROW_WIDTH_PCT 95
#define SMART_TRACK_DISPLAY_FRAME_SKIP_MIN 1U
#define SMART_TRACK_DISPLAY_FRAME_SKIP_MAX 20U

extern lv_font_t jz_ui_font_16;

jz_lv_style_t ui_smart_track_setting_style_d[] = {
    {
        "SETTING_POPUP",
        {
            {JZ_LV_STYLE_SET_SIZE, {.width = UI_LCD_WIDTH, .height = UI_LCD_HEIGHT}},
            {JZ_LV_STYLE_PAD_ALL, {.num = 0, .part = LV_PART_MAIN}},
            {JZ_LV_STYLE_BG_COLOR, {.color = 0xDDEFF3, .part = LV_PART_MAIN}},
            {JZ_LV_STYLE_FLEX_FLOW, {.flex_flow = LV_FLEX_FLOW_COLUMN}},
            {JZ_LV_STYLE_BORDER_WIDTH, {.num = 0, .part = LV_PART_MAIN}},
            {JZ_LV_STYLE_RADIUS, {.num = 0, .part = LV_PART_MAIN}},
        },
        6
    },
    {
        "SETTING_TOP_BAR",
        {
            {JZ_LV_STYLE_SET_SIZE, {.width = UI_LCD_WIDTH, .height = 50}},
            {JZ_LV_STYLE_PAD_ALL, {.num = 0, .part = LV_PART_MAIN}},
            {JZ_LV_STYLE_BG_COLOR, {.color = 0x3B82F6, .part = LV_PART_MAIN}},
            {JZ_LV_STYLE_FLEX_FLOW, {.flex_flow = LV_FLEX_FLOW_ROW}},
            {JZ_LV_STYLE_BORDER_WIDTH, {.num = 0, .part = LV_PART_MAIN}},
            {JZ_LV_STYLE_RADIUS, {.num = 0, .part = LV_PART_MAIN}},
        },
        6
    },
    {
        "SETTING_BACK_BTN",
        {
            {JZ_LV_STYLE_SET_SIZE, {.width = 40, .height = 40}},
            /* Same blue as the home page icons so the back button matches them. */
            {JZ_LV_STYLE_BG_COLOR, {.color = 0x139DE5, .part = LV_PART_MAIN}},
            {JZ_LV_STYLE_RADIUS, {.num = 5, .part = LV_PART_MAIN}},
        },
        3
    },
    {
        "SETTING_TITLE",
        {
            {JZ_LV_STYLE_TEXT_FONT, {.font = &jz_ui_font_16, .part = LV_PART_MAIN}},
            {JZ_LV_STYLE_TEXT_COLOR, {.color = 0xFFFFFF, .part = LV_PART_MAIN}},
            {JZ_LV_STYLE_FLEX_GROW, {.num = 1}},
            {JZ_LV_STYLE_ALIGN, {.align = {.align = LV_ALIGN_CENTER, .x_ofs = 0, .y_ofs = 0}}},
        },
        4
    },
};

static void setting_back_btn_click_handler(lv_event_t *e)
{
    lv_obj_t *popup = lv_event_get_user_data(e);

    if (popup && lv_obj_is_valid(popup)) {
        lv_obj_del(popup);
    }

    /* The detection page expects the boxes again once this page is gone. */
    jz_smart_track_vf_set_boxes_visible(true);
}

static void frame_skip_value_changed_handler(lv_event_t *e)
{
    lv_obj_t *slider = lv_event_get_target(e);
    unsigned int frame_skip = (unsigned int)lv_slider_get_value(slider);

    jz_smart_track_vf_set_frame_skip(frame_skip);
}

lv_obj_t *create_smart_track_setting(lv_obj_t *parent)
{
    unsigned int frame_skip = jz_smart_track_vf_get_frame_skip();

    if (frame_skip < SMART_TRACK_DISPLAY_FRAME_SKIP_MIN ||
        frame_skip > SMART_TRACK_DISPLAY_FRAME_SKIP_MAX) {
        frame_skip = SMART_TRACK_DISPLAY_FRAME_SKIP_MIN;
        jz_smart_track_vf_set_frame_skip(frame_skip);
    }

    lv_obj_t *popup = lv_obj_create(parent);
    lv_obj_set_pos(popup, 0, 0);
    lv_obj_clear_flag(popup, LV_OBJ_FLAG_SCROLLABLE);
    jz_lv_apply_style_by_name(popup, "SETTING_POPUP", ui_smart_track_setting_style_d,
                              JZ_LV_ARRAY_SIZE(ui_smart_track_setting_style_d));

    lv_obj_t *top_bar = lv_obj_create(popup);
    lv_obj_clear_flag(top_bar, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_flex_align(top_bar, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    jz_lv_apply_style_by_name(top_bar, "SETTING_TOP_BAR", ui_smart_track_setting_style_d,
                              JZ_LV_ARRAY_SIZE(ui_smart_track_setting_style_d));

    lv_obj_t *back_btn = lv_btn_create(top_bar);
    jz_lv_apply_style_by_name(back_btn, "SETTING_BACK_BTN", ui_smart_track_setting_style_d,
                              JZ_LV_ARRAY_SIZE(ui_smart_track_setting_style_d));
    lv_obj_add_event_cb(back_btn, setting_back_btn_click_handler, LV_EVENT_CLICKED, popup);

    lv_obj_t *back_icon = lv_label_create(back_btn);
    lv_label_set_text(back_icon, LV_SYMBOL_LEFT);
    lv_obj_set_style_text_color(back_icon, lv_color_hex(0xFFFFFF), 0);
    lv_obj_center(back_icon);

    lv_obj_t *title_label = lv_label_create(top_bar);
    lv_label_set_text(title_label, UI_SMART_TRACK_SETTING_TITLE);
    jz_lv_apply_style_by_name(title_label, "SETTING_TITLE", ui_smart_track_setting_style_d,
                              JZ_LV_ARRAY_SIZE(ui_smart_track_setting_style_d));

    lv_obj_t *slider_section = lv_menu_section_create(popup);
    lv_obj_set_width(slider_section, LV_PCT(100));
    lv_obj_set_style_pad_top(slider_section, 20, 0);

    lv_obj_t *frame_skip_slider = jz_lv_menu_slider_create(
        slider_section,
        NULL,
        UI_SMART_TRACK_DISPLAY_FRAME_SKIP,
        SMART_TRACK_DISPLAY_FRAME_SKIP_MIN,
        SMART_TRACK_DISPLAY_FRAME_SKIP_MAX,
        frame_skip,
        frame_skip_value_changed_handler,
        NULL);
    lv_obj_set_width(lv_obj_get_parent(frame_skip_slider), LV_PCT(UI_SMART_TRACK_SETTING_ROW_WIDTH_PCT));

    return popup;
}
