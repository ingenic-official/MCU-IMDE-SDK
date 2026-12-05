#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ui_audio_setting.h>
#include "jz_lvgl_widget.h"
#include "im_log.h"
#include "ui_config.h"

static int audio_player_volume_level;
static int audio_saved_capture_level;
static lv_obj_t *player_slider;
static lv_obj_t *capture_slider;
static lv_obj_t *kws_threshold_input;
static lv_obj_t *kws_response_switch;
static lv_obj_t *keyboard = NULL;

jz_lv_style_t ui_audio_setting_style_d[] = {
    {"POPUP",
     {
         {JZ_LV_STYLE_SET_SIZE, {.width = UI_LCD_WIDTH, .height = UI_LCD_HEIGHT}},
         {JZ_LV_STYLE_PAD_ALL, {.num = 0, .part = LV_PART_MAIN}},
         {JZ_LV_STYLE_BG_COLOR, {.color = 0xDDEFF3, .part = LV_PART_MAIN}},
         {JZ_LV_STYLE_FLEX_FLOW, {.flex_flow = LV_FLEX_FLOW_COLUMN}},
         {JZ_LV_STYLE_BORDER_WIDTH, {.num = 0, .part = LV_PART_MAIN}},
         {JZ_LV_STYLE_RADIUS, {.num = 0, .part = LV_PART_MAIN}},
     },
     6},
    {"TOP_BAR",
     {
         {JZ_LV_STYLE_SET_SIZE, {.width = UI_LCD_WIDTH, .height = 50}},
         {JZ_LV_STYLE_PAD_ALL, {.num = 0, .part = LV_PART_MAIN}},
         {JZ_LV_STYLE_BG_COLOR, {.color = 0x3B82F6, .part = LV_PART_MAIN}},
         {JZ_LV_STYLE_FLEX_FLOW, {.flex_flow = LV_FLEX_FLOW_ROW}},
         {JZ_LV_STYLE_BORDER_WIDTH, {.num = 0, .part = LV_PART_MAIN}},
         {JZ_LV_STYLE_RADIUS, {.num = 0, .part = LV_PART_MAIN}},
         {JZ_LV_STYLE_ALIGN, {.align = {.align = LV_ALIGN_TOP_MID, .x_ofs = 0, .y_ofs = 0}}},
     },
     7},
    {"BTN",
     {
         {JZ_LV_STYLE_SET_SIZE, {.width = 40, .height = 40}},
         {JZ_LV_STYLE_BG_COLOR, {.color = 0x2563EB, .part = LV_PART_MAIN}},
         {JZ_LV_STYLE_RADIUS, {.num = 5, .part = LV_PART_MAIN}}
     },
     3},
    {"TITLE",
     {
         {JZ_LV_STYLE_TEXT_FONT, {.font = &jz_ui_font_16, .part = LV_PART_MAIN}},
         {JZ_LV_STYLE_TEXT_COLOR, {.color = 0xFFFFFF, .part = LV_PART_MAIN}},
         {JZ_LV_STYLE_ALIGN, {.align = {.align = LV_ALIGN_CENTER, .x_ofs = 0, .y_ofs = 0}}},
     },
     3},
    {"KWS_RESPONSE_ROW",
     {
         {JZ_LV_STYLE_SET_SIZE, {.width = LV_PCT(AUDIO_SETTING_ROW_WIDTH_PCT), .height = LV_SIZE_CONTENT}},
         {JZ_LV_STYLE_BG_OPA, {.opa = LV_OPA_TRANSP, .part = LV_PART_MAIN}},
         {JZ_LV_STYLE_BORDER_WIDTH, {.num = 0, .part = LV_PART_MAIN}},
         {JZ_LV_STYLE_PAD_ALL, {.num = 8, .part = LV_PART_MAIN}},
         {JZ_LV_STYLE_FLEX_FLOW, {.flex_flow = LV_FLEX_FLOW_ROW}},
     },
     5},
    {"KWS_RESPONSE_LABEL",
     {
         {JZ_LV_STYLE_TEXT_FONT, {.font = &jz_ui_font_16, .part = LV_PART_MAIN}},
         {JZ_LV_STYLE_TEXT_COLOR, {.color = 0x333333, .part = LV_PART_MAIN}},
         {JZ_LV_STYLE_FLEX_GROW, {.num = 1}},
     },
     3},
    {"KWS_THRESHOLD_ROW",
     {
         {JZ_LV_STYLE_SET_SIZE, {.width = LV_PCT(AUDIO_SETTING_ROW_WIDTH_PCT), .height = LV_SIZE_CONTENT}},
         {JZ_LV_STYLE_BG_OPA, {.opa = LV_OPA_TRANSP, .part = LV_PART_MAIN}},
         {JZ_LV_STYLE_BORDER_WIDTH, {.num = 0, .part = LV_PART_MAIN}},
         {JZ_LV_STYLE_PAD_ALL, {.num = 8, .part = LV_PART_MAIN}},
         {JZ_LV_STYLE_FLEX_FLOW, {.flex_flow = LV_FLEX_FLOW_ROW}},
     },
     5},
    {"KWS_THRESHOLD_LABEL",
     {
         {JZ_LV_STYLE_TEXT_FONT, {.font = &jz_ui_font_16, .part = LV_PART_MAIN}},
         {JZ_LV_STYLE_TEXT_COLOR, {.color = 0x333333, .part = LV_PART_MAIN}},
         {JZ_LV_STYLE_PAD_RIGHT, {.num = 10, .part = LV_PART_MAIN}},
     },
     3},
    {"KWS_THRESHOLD_INPUT",
     {
         {JZ_LV_STYLE_SET_SIZE, {.width = 80, .height = 40}},
         {JZ_LV_STYLE_BG_COLOR, {.color = 0xFFFFFF, .part = LV_PART_MAIN}},
         {JZ_LV_STYLE_BORDER_COLOR, {.color = 0xCCCCCC, .part = LV_PART_MAIN}},   
     },
     3},
};

extern lv_font_t jz_ui_font_16;

/** @brief Close the on-screen keyboard if it is open. */
static void delete_keyboard(void)
{
    if (keyboard) {
        lv_obj_del(keyboard);
        keyboard = NULL;
    }
}

static void audio_cfg_save_cb(lv_event_t *e)
{
    im_audio_cfg_t config = *im_get_audio_param();
    int player_level = lv_slider_get_value(player_slider);
    int capture_level = lv_slider_get_value(capture_slider);
    bool player_changed = false;
    bool capture_changed = false;
    int ret;

    delete_keyboard();
    IM_LOGI("Save audio setting.\n");

    if (player_level != audio_player_volume_level) {
        player_changed = true;
        config.play_volume = (unsigned int)im_audio_player_ui_to_volume(player_level);
    }
    if (capture_level != audio_saved_capture_level) {
        capture_changed = true;
        config.cap_volume = (unsigned int)im_audio_capture_ui_to_volume(capture_level);
    }
    if (kws_response_switch && lv_obj_is_valid(kws_response_switch)) {
        config.kws_response_enabled = lv_obj_has_state(kws_response_switch, LV_STATE_CHECKED);
    }

    /* Save the keyword detection threshold. */
    if (kws_threshold_input && lv_obj_is_valid(kws_threshold_input)) {
        const char *text = lv_textarea_get_text(kws_threshold_input);
        if (text && strlen(text) > 0) {
            float threshold = atof(text);
            /* Clamp the threshold to the range 0.0 to 1.0. */
            if (threshold < 0.0f) threshold = 0.0f;
            if (threshold > 1.0f) threshold = 1.0f;
            config.kws_threshold = threshold;

            char threshold_str[16];
            snprintf(threshold_str, sizeof(threshold_str), "%.2f", threshold);
            lv_textarea_set_text(kws_threshold_input, threshold_str);
            IM_LOGI("KWS threshold set to %.2f\n", threshold);
        }
    }

    ret = im_audio_save_setting(&config, player_changed, capture_changed);
    if (ret != 0) {
        IM_LOGE("save audio setting failed: %d\n", ret);
        return;
    }
    audio_player_volume_level = player_level;
    audio_saved_capture_level = capture_level;
}

static void audio_cfg_restore_cb(lv_event_t *e)
{
    im_audio_cfg_t config;

    IM_LOGI("Restore audio setting draft.\n");

    im_audio_get_default_config(&config);
    im_audio_get_system_volume(&config);

    if (player_slider && lv_obj_is_valid(player_slider)) {
        lv_slider_set_value(player_slider,
                            im_audio_player_volume_to_ui(config.play_volume),
                            LV_ANIM_OFF);
        lv_event_send(player_slider, LV_EVENT_VALUE_CHANGED, NULL);
    }
    if (capture_slider && lv_obj_is_valid(capture_slider)) {
        lv_slider_set_value(capture_slider,
                            im_audio_capture_volume_to_ui(config.cap_volume),
                            LV_ANIM_OFF);
        lv_event_send(capture_slider, LV_EVENT_VALUE_CHANGED, NULL);
    }

    /* Refresh the KWS threshold field. */
    if (kws_threshold_input && lv_obj_is_valid(kws_threshold_input)) {
        char threshold_str[16];
        snprintf(threshold_str, sizeof(threshold_str), "%.2f", config.kws_threshold);
        lv_textarea_set_text(kws_threshold_input, threshold_str);
    }

    /* Refresh the KWS response sound switch. */
    if (kws_response_switch && lv_obj_is_valid(kws_response_switch)) {
        if (config.kws_response_enabled) {
            lv_obj_add_state(kws_response_switch, LV_STATE_CHECKED);
        } else {
            lv_obj_clear_state(kws_response_switch, LV_STATE_CHECKED);
        }
    }
}

/** @brief Close the keyboard when input is confirmed or canceled. */
static void keyboard_event_cb(lv_event_t *e)
{
    lv_event_code_t code = lv_event_get_code(e);

    if (code == LV_EVENT_READY || code == LV_EVENT_CANCEL) {

        delete_keyboard();

    }
}

/** @brief Open the keyboard for the selected input field. */
static void kws_threshold_input_event_cb(lv_event_t *e)
{
    lv_obj_t *ta = lv_event_get_target(e);

    if (keyboard == NULL) {
        keyboard = lv_keyboard_create(lv_layer_top());
        lv_obj_set_size(keyboard, LV_HOR_RES, LV_VER_RES / 3);
        lv_keyboard_set_mode(keyboard, LV_KEYBOARD_MODE_NUMBER); /* Use the numeric keyboard. */
        lv_keyboard_set_textarea(keyboard, ta);
        lv_obj_add_event_cb(keyboard, keyboard_event_cb, LV_EVENT_ALL, NULL);
        lv_obj_align(keyboard, LV_ALIGN_BOTTOM_MID, 0, 0);
    } else {
        lv_keyboard_set_textarea(keyboard, ta);
    }
}

static void back_btn_click_handler(lv_event_t *e)
{
    if (keyboard != NULL) {
        delete_keyboard();
        IM_LOGI("Keyboard closed before exit\n");
    }

    lv_obj_t *popup = lv_event_get_user_data(e);
    if (popup) {
        lv_obj_del(popup);
    }

}

/** @brief Create a row container with a text label. */
lv_obj_t *create_label_row(lv_obj_t *parent, const char *row_style, const char *label_text, const char *label_style,
                                   lv_flex_align_t main_place, lv_flex_align_t cross_place, lv_flex_align_t track_place)
{
    lv_obj_t *row = lv_obj_create(parent);
    lv_obj_clear_flag(row, LV_OBJ_FLAG_SCROLLABLE);
    jz_lv_apply_style_by_name(row, row_style, ui_audio_setting_style_d, JZ_LV_ARRAY_SIZE(ui_audio_setting_style_d));
    lv_obj_set_flex_align(row, main_place, cross_place, track_place);

    lv_obj_t *label = lv_label_create(row);
    lv_label_set_text(label, label_text);
    jz_lv_apply_style_by_name(label, label_style, ui_audio_setting_style_d, JZ_LV_ARRAY_SIZE(ui_audio_setting_style_d));

    return row;
}

lv_obj_t *create_audio_setting(lv_obj_t *parent)
{
    /* Create the settings popup. */
    lv_obj_t *popup = lv_obj_create(parent);
    lv_obj_set_pos(popup, 0, 0);
    lv_obj_clear_flag(popup, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_style_pad_left(popup, 0, 0);
    jz_lv_apply_style_by_name(popup, "POPUP", ui_audio_setting_style_d, JZ_LV_ARRAY_SIZE(ui_audio_setting_style_d));

    /* Create the top bar. */
    lv_obj_t *top_bar = lv_obj_create(popup);
    lv_obj_clear_flag(top_bar, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_flex_align(top_bar, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    jz_lv_apply_style_by_name(top_bar, "TOP_BAR", ui_audio_setting_style_d, JZ_LV_ARRAY_SIZE(ui_audio_setting_style_d));

    /* Create the back button. */
    lv_obj_t *back_btn = lv_btn_create(top_bar);
    lv_obj_add_flag(back_btn, LV_OBJ_FLAG_FLEX_IN_NEW_TRACK);
    lv_obj_set_style_pad_left(back_btn, 10, 0);
    jz_lv_apply_style_by_name(back_btn, "BTN", ui_audio_setting_style_d, JZ_LV_ARRAY_SIZE(ui_audio_setting_style_d));

    /* Set the back button icon. */
    lv_obj_t *back_icon = lv_label_create(back_btn);
    lv_label_set_text(back_icon, LV_SYMBOL_LEFT);
    lv_obj_set_style_text_color(back_icon, lv_color_hex(0xFFFFFF), 0);
    lv_obj_center(back_icon);

    /* Register the back button callback. */
    lv_obj_add_event_cb(back_btn, back_btn_click_handler, LV_EVENT_CLICKED, popup);

    /* Create the title label. */
    lv_obj_t *title_label = lv_label_create(top_bar);
    lv_label_set_text(title_label, UI_AUDIO_SETTING_TITLE);
    lv_obj_set_flex_grow(title_label, 1);
    jz_lv_apply_style_by_name(title_label, "TITLE", ui_audio_setting_style_d, JZ_LV_ARRAY_SIZE(ui_audio_setting_style_d));

    im_audio_cfg_t config = *im_get_audio_param();
    im_audio_get_system_volume(&config);
    audio_player_volume_level = im_audio_player_volume_to_ui(config.play_volume);
    audio_saved_capture_level = im_audio_capture_volume_to_ui(config.cap_volume);

    lv_obj_t *setting_cont = lv_menu_section_create(popup);
    player_slider = jz_lv_menu_slider_create(
        setting_cont, NULL, UI_AUDIO_PLAY_VOLUME, 0, 10,
        audio_player_volume_level, NULL, NULL);
    lv_obj_t *player_container = lv_obj_get_parent(player_slider);
    lv_obj_set_width(player_container, LV_PCT(AUDIO_SETTING_ROW_WIDTH_PCT));

    capture_slider = jz_lv_menu_slider_create(
        setting_cont, NULL, UI_AUDIO_CAP_VOLUME, 0, 10,
        audio_saved_capture_level, NULL, NULL);
    lv_obj_t *capture_container = lv_obj_get_parent(capture_slider);
    lv_obj_set_width(capture_container, LV_PCT(AUDIO_SETTING_ROW_WIDTH_PCT));

    /* Create the KWS response sound row. */
    lv_obj_t *kws_response_row = create_label_row(setting_cont, "KWS_RESPONSE_ROW", UI_AUDIO_KWS_RESPONSE, "KWS_RESPONSE_LABEL",
                                                   LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);

    /* Create the response sound switch. */
    kws_response_switch = lv_switch_create(kws_response_row);

    /* Create the KWS detection threshold row. */
    lv_obj_t *kws_threshold_row = create_label_row(setting_cont, "KWS_THRESHOLD_ROW", UI_AUDIO_KWS_THRESHOLD, "KWS_THRESHOLD_LABEL",
                                                    LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);

    /* Create the threshold input field. */
    kws_threshold_input = lv_textarea_create(kws_threshold_row);
    lv_textarea_set_one_line(kws_threshold_input, true);
    lv_textarea_set_max_length(kws_threshold_input, 4);
    char threshold_str[16];
    snprintf(threshold_str, sizeof(threshold_str), "%.2f", config.kws_threshold);
    lv_textarea_set_text(kws_threshold_input, threshold_str);
    lv_obj_add_event_cb(kws_threshold_input, kws_threshold_input_event_cb, LV_EVENT_CLICKED, NULL);
    jz_lv_apply_style_by_name(kws_threshold_input, "KWS_THRESHOLD_INPUT", ui_audio_setting_style_d, JZ_LV_ARRAY_SIZE(ui_audio_setting_style_d));

    /* Initialize the response sound switch. */
    if (config.kws_response_enabled) {
        lv_obj_add_state(kws_response_switch, LV_STATE_CHECKED);
    }

    lv_obj_t *audio_cfg_btn = jz_lv_btn_create(setting_cont, NULL, UI_GENERAL_RESET, audio_cfg_restore_cb, NULL);
    lv_obj_align_to(audio_cfg_btn, setting_cont, LV_ALIGN_CENTER, 0, 0);
    jz_lv_btn_create(audio_cfg_btn, NULL, UI_GENERAL_SAVE, audio_cfg_save_cb, NULL);
    return popup;
}
