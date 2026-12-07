#include "ui_face_setting.h"
#include "ui_face_style.h"
#include "face_app.h"
#include "face_ae.h"
#include "face_ir_ae.h"
#include "board_led.h"
#include "ui_config.h"
#include "ui_language_face.h"
#include "jz_lvgl_widget.h"
#include "im_config.h"
#include "im_log.h"
#if defined(CONFIG_SYSTEM_WATCHDOG_REBOOT)
#include "im_system_watchdog.h"
#endif

// clang-format off
jz_lv_style_t ui_face_setting_style_d[] = {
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
         {JZ_LV_STYLE_ALIGN, {.align = {.align = LV_ALIGN_CENTER,.x_ofs = 0,.y_ofs = 0}}},
     },
     7},
    {"BTN",
     {{JZ_LV_STYLE_SET_SIZE, {.width = 40, .height = 40}},
      /* Same blue as the home page icons so the back button matches them. */
      {JZ_LV_STYLE_BG_COLOR, {.color = 0x139DE5, .part = LV_PART_MAIN}},
      {JZ_LV_STYLE_RADIUS, {.num = 5, .part = LV_PART_MAIN}}},
     3},
    {"TITLE",
     {
         {JZ_LV_STYLE_TEXT_FONT, {.font = &jz_ui_font_16, .part = LV_PART_MAIN}},
         {JZ_LV_STYLE_TEXT_COLOR, {.color = 0xFFFFFF, .part = LV_PART_MAIN}},
         {JZ_LV_STYLE_ALIGN, {.align = {.align = LV_ALIGN_CENTER,.x_ofs = 0,.y_ofs = 0}}},
     },
     3},
    {"FACE_AE_MODE_ROW",
     {
         {JZ_LV_STYLE_SET_SIZE, {.width = LV_PCT(FACE_AE_ROW_WIDTH_PCT), .height = LV_SIZE_CONTENT}},
         {JZ_LV_STYLE_BG_OPA, {.opa = LV_OPA_TRANSP, .part = LV_PART_MAIN}},
         {JZ_LV_STYLE_BORDER_WIDTH, {.num = 0, .part = LV_PART_MAIN}},
         {JZ_LV_STYLE_PAD_ALL, {.num = 8, .part = LV_PART_MAIN}},
         {JZ_LV_STYLE_PAD_BOTTOM, {.num = 5, .part = LV_PART_MAIN}},
     },
     5},
    {"FACE_AE_SETTINGS_SECTION",
     {
         {JZ_LV_STYLE_SET_SIZE, {.width = LV_PCT(100), .height = LV_SIZE_CONTENT}},
         {JZ_LV_STYLE_BG_OPA, {.opa = LV_OPA_TRANSP, .part = LV_PART_MAIN}},
         {JZ_LV_STYLE_BORDER_WIDTH, {.num = 0, .part = LV_PART_MAIN}},
         {JZ_LV_STYLE_PAD_ALL, {.num = 4, .part = LV_PART_MAIN}},
         {JZ_LV_STYLE_PAD_TOP, {.num = 2, .part = LV_PART_MAIN}},
    },
     5},
    {"FACE_AE_LABEL",
     {
         {JZ_LV_STYLE_TEXT_FONT, {.font = &jz_ui_font_16, .part = LV_PART_MAIN}},
         {JZ_LV_STYLE_TEXT_COLOR, {.color = 0x333333, .part = LV_PART_MAIN}},
         {JZ_LV_STYLE_FLEX_GROW, {.num = 1}},
     },
     3},
    {"FACE_AE_CONTROL_ROW",
     {
         {JZ_LV_STYLE_SET_SIZE, {.width = LV_PCT(100), .height = LV_SIZE_CONTENT}},
         {JZ_LV_STYLE_BG_COLOR, {.color = 0xF3F9FA, .part = LV_PART_MAIN}},
         {JZ_LV_STYLE_BG_OPA, {.opa = LV_OPA_COVER, .part = LV_PART_MAIN}},
         {JZ_LV_STYLE_BORDER_WIDTH, {.num = 0, .part = LV_PART_MAIN}},
         {JZ_LV_STYLE_RADIUS, {.num = 5, .part = LV_PART_MAIN}},
         {JZ_LV_STYLE_PAD_ALL, {.num = 6, .part = LV_PART_MAIN}},
         {JZ_LV_STYLE_FLEX_FLOW, {.flex_flow = LV_FLEX_FLOW_ROW}},
     },
     7},
    {"REC_SOUND_ROW",
     {
         {JZ_LV_STYLE_SET_SIZE, {.width = LV_PCT(REC_SOUND_ROW_WIDTH_PCT), .height = LV_SIZE_CONTENT}},
         {JZ_LV_STYLE_BG_OPA, {.opa = LV_OPA_TRANSP, .part = LV_PART_MAIN}},
         {JZ_LV_STYLE_BORDER_WIDTH, {.num = 0, .part = LV_PART_MAIN}},
         {JZ_LV_STYLE_PAD_ALL, {.num = 8, .part = LV_PART_MAIN}},
         {JZ_LV_STYLE_FLEX_FLOW, {.flex_flow = LV_FLEX_FLOW_ROW}},
     },
     5},
    {"FACE_AE_BUTTON_CONTAINER",
     {
         {JZ_LV_STYLE_SET_SIZE, {.width = LV_PCT(100), .height = LV_SIZE_CONTENT}},
         {JZ_LV_STYLE_BG_OPA, {.opa = LV_OPA_TRANSP, .part = LV_PART_MAIN}},
         {JZ_LV_STYLE_BORDER_WIDTH, {.num = 0, .part = LV_PART_MAIN}},
         {JZ_LV_STYLE_PAD_ALL, {.num = 4, .part = LV_PART_MAIN}},
         {JZ_LV_STYLE_PAD_TOP, {.num = 4, .part = LV_PART_MAIN}},
         {JZ_LV_STYLE_FLEX_FLOW, {.flex_flow = LV_FLEX_FLOW_ROW}},
     },
     6},
};
// clang-format on
typedef enum {
    LV_FACE_RANGE_TYPE_1,
    LV_FACE_RANGE_TYPE_2,
    LV_FACE_RANGE_TYPE_3,
} im_lv_face_range_type_t;

typedef struct {
    lv_obj_t *slider;
    int step;
} face_ae_brightness_step_ctx_t;

typedef struct {
    lv_obj_t *root;
    lv_obj_t *arrow_label;
    lv_obj_t *settings_section;
    lv_obj_t *enable_switch;
    lv_obj_t *normal_slider;
    lv_obj_t *low_light_slider;
    lv_obj_t *high_light_slider;
} face_ae_section_ui_t;

static im_face_rec_param *g_face_rec_param;

static face_ae_section_ui_t rgb_ae_ui;
static face_ae_section_ui_t ir_ae_ui;
static face_ae_section_ui_t *expanded_ae_section = NULL;

static lv_obj_t *filllight_switch = NULL;
static lv_obj_t *ir_filllight_switch = NULL;
static lv_obj_t *alive_th_slider = NULL;
static lv_obj_t *compare_th_slider = NULL;
static lv_obj_t *det_conf_slider = NULL;
static lv_obj_t *rec_sound_switch = NULL;
static lv_obj_t *display_source_switch = NULL;
static lv_obj_t *liveness_mode_switch = NULL;
static lv_obj_t *toast_label = NULL;
static lv_timer_t *toast_timer = NULL;
static lv_obj_t *ae_loading_label = NULL;   /* Loading hint while the AE instance is not ready */
static lv_timer_t *ae_ready_timer = NULL;   /* Polling timer for the AE instance to become ready */
static lv_obj_t *reset_dialog_overlay = NULL;
static lv_obj_t *liveness_mode_dialog_overlay = NULL;
static bool liveness_mode_updating = false;
static face_ae_brightness_step_ctx_t brightness_step_ctx[12];
static size_t brightness_step_ctx_count = 0;
lv_obj_t *jz_lv_menu_slider_create(lv_obj_t *parent, const char *icon, const char *txt, int32_t min, int32_t max,
                                   int32_t val, lv_event_cb_t cb, void *user_data);
extern lv_font_t jz_ui_font_16;

static void save_face_settings(void);
static void face_setting_reset_cb(lv_event_t *e);
static void face_ae_save_cb(lv_event_t *e);
static void face_ae_section_click_cb(lv_event_t *e);
static void face_ae_switch_event_cb(lv_event_t *e);
static void face_ae_brightness_value_cb(lv_event_t *e);
static void face_ae_brightness_step_cb(lv_event_t *e);
static void toast_timer_cb(lv_timer_t *timer);
static void show_toast(const char *text);
static void reset_confirm_cb(lv_event_t *e);
static void reset_dialog_overlay_delete_cb(lv_event_t *e);
static void create_reset_dialog(void);
static void liveness_mode_switch_event_cb(lv_event_t *e);
static void liveness_mode_confirm_ok_cb(lv_event_t *e);
static void liveness_mode_confirm_cancel_cb(lv_event_t *e);
static void liveness_mode_dialog_overlay_delete_cb(lv_event_t *e);
static void create_liveness_mode_confirm_dialog(void);
static void cleanup_setting_overlay(void);
static void apply_face_setting_reset(void);
static void update_face_ae_section_ui(face_ae_section_ui_t *section,
                                      int enabled,
                                      int normal_target,
                                      int low_light_target,
                                      int high_light_target);
static void create_face_ae_rows(lv_obj_t *parent);
static void ae_ready_timer_cb(lv_timer_t *timer);

static void face_slider_event_cb(lv_event_t *e)
{
    lv_obj_t *slider = lv_event_get_target(e);
    int value = lv_slider_get_value(slider);
    im_lv_face_range_type_t variant = (im_lv_face_range_type_t)lv_event_get_user_data(e);
    switch (variant) {
    case LV_FACE_RANGE_TYPE_1:
        /* Write the field that belongs to the active liveness mode; off mode has no slider. */
        if (g_face_rec_param->liveness_mode == IM_FACE_LIVENESS_MODE_RGB) {
            g_face_rec_param->rgb_alive_th = value;
        } else if (g_face_rec_param->liveness_mode == IM_FACE_LIVENESS_MODE_IR) {
            g_face_rec_param->ir_alive_th = value;
        }
        break;
    case LV_FACE_RANGE_TYPE_2:
        g_face_rec_param->compare_th = value;
        break;
    case LV_FACE_RANGE_TYPE_3:
        g_face_rec_param->det_conf = value;
        break;
    default:
        break;
    }
}

static void filllight_switch_event_cb(lv_event_t *e)
{
    lv_obj_t *sw = lv_event_get_target(e);
    int level = lv_obj_has_state(sw, LV_STATE_CHECKED) ? 100 : 0;

    board_led_set(BOARD_LED_WHITE, level != 0);
    g_face_rec_param->fill_light = level;
}

static void ir_filllight_switch_event_cb(lv_event_t *e)
{
    lv_obj_t *sw = lv_event_get_target(e);
    int level = lv_obj_has_state(sw, LV_STATE_CHECKED) ? 100 : 0;

    /* The IR LED only has a consumer in IR mode; off and RGB modes keep it dark. */
    if (g_face_rec_param->liveness_mode == IM_FACE_LIVENESS_MODE_IR) {
        board_led_set(BOARD_LED_IR, level != 0);
    }
    g_face_rec_param->ir_fill_light = level;
}

static void back_btn_click_handler(lv_event_t *e)
{
    lv_obj_t *popup = lv_event_get_user_data(e);
    if (popup) {
        cleanup_setting_overlay();
        lv_obj_del(popup);
    }
    im_face_app_set_mode(IM_FACE_REC_MODE);
}

static void rec_sound_switch_event_cb(lv_event_t *e)
{
    lv_obj_t *sw = lv_event_get_target(e);
    int enabled = lv_obj_has_state(sw, LV_STATE_CHECKED) ? 1 : 0;
    im_set_rec_sound_enabled(enabled);
}

static void face_ae_switch_event_cb(lv_event_t *e)
{
    lv_obj_t *sw = lv_event_get_target(e);
    face_ae_section_ui_t *section = (face_ae_section_ui_t *)lv_event_get_user_data(e);

    if (sw == NULL || section == NULL || section->settings_section == NULL) {
        return;
    }

    if (lv_obj_has_state(sw, LV_STATE_CHECKED)) {
        /* Collapse both AE parameter sections first, then expand the current one */
        lv_obj_add_flag(rgb_ae_ui.settings_section, LV_OBJ_FLAG_HIDDEN);
        lv_obj_add_flag(ir_ae_ui.settings_section, LV_OBJ_FLAG_HIDDEN);
        lv_label_set_text(rgb_ae_ui.arrow_label, LV_SYMBOL_RIGHT);
        lv_label_set_text(ir_ae_ui.arrow_label, LV_SYMBOL_RIGHT);
        lv_obj_clear_flag(section->settings_section, LV_OBJ_FLAG_HIDDEN);
        lv_label_set_text(section->arrow_label, LV_SYMBOL_DOWN);
        expanded_ae_section = section;
        lv_obj_scroll_to_view(section->root, LV_ANIM_ON);
    } else {
        /* Hide the current parameter section immediately after disabling */
        lv_obj_add_flag(section->settings_section, LV_OBJ_FLAG_HIDDEN);
        lv_label_set_text(section->arrow_label, LV_SYMBOL_RIGHT);
        expanded_ae_section = NULL;

        if (section == &rgb_ae_ui &&
            ir_ae_ui.enable_switch != NULL &&
            lv_obj_is_valid(ir_ae_ui.enable_switch) &&
            lv_obj_has_state(ir_ae_ui.enable_switch, LV_STATE_CHECKED)) {
            /* RGB is disabled, so expand the IR section if IR is still enabled */
            lv_obj_clear_flag(ir_ae_ui.settings_section, LV_OBJ_FLAG_HIDDEN);
            lv_label_set_text(ir_ae_ui.arrow_label, LV_SYMBOL_DOWN);
            expanded_ae_section = &ir_ae_ui;
        } else if (section == &ir_ae_ui &&
                   rgb_ae_ui.enable_switch != NULL &&
                   lv_obj_is_valid(rgb_ae_ui.enable_switch) &&
                   lv_obj_has_state(rgb_ae_ui.enable_switch, LV_STATE_CHECKED)) {
            /* IR is disabled, so expand the RGB section if RGB is still enabled */
            lv_obj_clear_flag(rgb_ae_ui.settings_section, LV_OBJ_FLAG_HIDDEN);
            lv_label_set_text(rgb_ae_ui.arrow_label, LV_SYMBOL_DOWN);
            expanded_ae_section = &rgb_ae_ui;
        }
    }
}

/* Click callback for expanding/collapsing the RGB/IR AE settings sections */
static void face_ae_section_click_cb(lv_event_t *e)
{
    face_ae_section_ui_t *section = (face_ae_section_ui_t *)lv_event_get_user_data(e);
    bool expand;

    if (section == NULL || section->settings_section == NULL) {
        return;
    }

    /* Do not expand the settings section while AE is disabled; keep it collapsed */
    if (section->enable_switch != NULL &&
        lv_obj_is_valid(section->enable_switch) &&
        !lv_obj_has_state(section->enable_switch, LV_STATE_CHECKED)) {
        lv_obj_add_flag(section->settings_section, LV_OBJ_FLAG_HIDDEN);
        lv_label_set_text(section->arrow_label, LV_SYMBOL_RIGHT);
        if (expanded_ae_section == section) {
            expanded_ae_section = NULL;
        }
        return;
    }

    /* Toggle: collapse all sections first, then expand the clicked one */
    expand = (expanded_ae_section != section);
    // Hide the RGB AE settings section
    lv_obj_add_flag(rgb_ae_ui.settings_section, LV_OBJ_FLAG_HIDDEN);
    // Hide the IR AE settings section
    lv_obj_add_flag(ir_ae_ui.settings_section, LV_OBJ_FLAG_HIDDEN);
    // Restore both AE parameter section arrow icons to the collapsed state
    lv_label_set_text(rgb_ae_ui.arrow_label, LV_SYMBOL_RIGHT);
    lv_label_set_text(ir_ae_ui.arrow_label, LV_SYMBOL_RIGHT);
    expanded_ae_section = NULL;

    if (!expand) {
        return;
    }

    // Make the clicked section visible
    lv_obj_clear_flag(section->settings_section, LV_OBJ_FLAG_HIDDEN);
    // Show the expanded arrow icon
    lv_label_set_text(section->arrow_label, LV_SYMBOL_DOWN);
    // Record which section is expanded so the next click can tell collapse from switch
    expanded_ae_section = section;
    // Scroll into view after expanding so the widget is not left off-screen
    lv_obj_scroll_to_view(section->root, LV_ANIM_ON);

}

static void toast_timer_cb(lv_timer_t *timer)
{
    (void)timer;

    if (toast_label && lv_obj_is_valid(toast_label)) {
        lv_obj_del(toast_label);
        toast_label = NULL;
    }
    if (toast_timer) {
        lv_timer_del(toast_timer);
        toast_timer = NULL;
    }
}

static void show_toast(const char *text)
{
    if (toast_timer) {
        lv_timer_del(toast_timer);
        toast_timer = NULL;
    }
    if (toast_label && lv_obj_is_valid(toast_label)) {
        lv_obj_del(toast_label);
        toast_label = NULL;
    }

    toast_label = lv_label_create(lv_layer_top());
    lv_label_set_text(toast_label, text);
    lv_obj_set_style_text_font(toast_label, &jz_ui_font_16, 0);
    lv_obj_set_style_text_color(toast_label, lv_color_hex(0xFFFFFF), 0);
    lv_obj_set_style_bg_color(toast_label, lv_color_hex(0x333333), 0);
    lv_obj_set_style_bg_opa(toast_label, LV_OPA_80, 0);
    lv_obj_set_style_pad_all(toast_label, 12, 0);
    lv_obj_set_style_radius(toast_label, 8, 0);
    lv_obj_align(toast_label, LV_ALIGN_BOTTOM_MID, 0, -50);

    toast_timer = lv_timer_create(toast_timer_cb, 2000, NULL);
}

static void cleanup_setting_overlay(void)
{
    if (ae_ready_timer) {
        lv_timer_del(ae_ready_timer);
        ae_ready_timer = NULL;
    }
    ae_loading_label = NULL;

    if (toast_timer) {
        lv_timer_del(toast_timer);
        toast_timer = NULL;
    }
    if (toast_label && lv_obj_is_valid(toast_label)) {
        lv_obj_del(toast_label);
    }
    toast_label = NULL;

    if (reset_dialog_overlay && lv_obj_is_valid(reset_dialog_overlay)) {
        lv_obj_del(reset_dialog_overlay);
    }
    reset_dialog_overlay = NULL;

    if (liveness_mode_dialog_overlay && lv_obj_is_valid(liveness_mode_dialog_overlay)) {
        lv_obj_del(liveness_mode_dialog_overlay);
    }
    liveness_mode_dialog_overlay = NULL;
}

static void save_face_settings(void)
{
    int ret;

    if (!im_face_app_ready()) {
        /* AE instance has not published effective values; saving writes factory values to INI */
        show_toast(UI_FACE_LOADING);
        return;
    }

    /* Write IR AE UI control values back to the config parameters before saving */
    if (ir_ae_ui.enable_switch && lv_obj_is_valid(ir_ae_ui.enable_switch)) {
        g_face_rec_param->ir_ae_enabled = lv_obj_has_state(ir_ae_ui.enable_switch, LV_STATE_CHECKED) ? 1 : 0;
    }
    if (ir_ae_ui.normal_slider && lv_obj_is_valid(ir_ae_ui.normal_slider)) {
        g_face_rec_param->ir_target_brightness_normal = lv_slider_get_value(ir_ae_ui.normal_slider);
    }
    if (ir_ae_ui.low_light_slider && lv_obj_is_valid(ir_ae_ui.low_light_slider)) {
        g_face_rec_param->ir_target_brightness_low_light = lv_slider_get_value(ir_ae_ui.low_light_slider);
    }
    if (ir_ae_ui.high_light_slider && lv_obj_is_valid(ir_ae_ui.high_light_slider)) {
        g_face_rec_param->ir_target_brightness_high_light = lv_slider_get_value(ir_ae_ui.high_light_slider);
    }

    /* Write RGB AE UI control values back to the config parameters before saving */
    if (rgb_ae_ui.enable_switch && lv_obj_is_valid(rgb_ae_ui.enable_switch)) {
        g_face_rec_param->rgb_ae_enabled = lv_obj_has_state(rgb_ae_ui.enable_switch, LV_STATE_CHECKED) ? 1 : 0;
    }
    if (rgb_ae_ui.normal_slider && lv_obj_is_valid(rgb_ae_ui.normal_slider)) {
        g_face_rec_param->rgb_target_brightness_normal = lv_slider_get_value(rgb_ae_ui.normal_slider);
    }
    if (rgb_ae_ui.low_light_slider && lv_obj_is_valid(rgb_ae_ui.low_light_slider)) {
        g_face_rec_param->rgb_target_brightness_low_light = lv_slider_get_value(rgb_ae_ui.low_light_slider);
    }
    if (rgb_ae_ui.high_light_slider && lv_obj_is_valid(rgb_ae_ui.high_light_slider)) {
        g_face_rec_param->rgb_target_brightness_high_light = lv_slider_get_value(rgb_ae_ui.high_light_slider);
    }
    if (display_source_switch && lv_obj_is_valid(display_source_switch)) {
        g_face_rec_param->display_source = lv_obj_has_state(display_source_switch, LV_STATE_CHECKED) ?
            IM_FACE_DISPLAY_SOURCE_RGB : IM_FACE_DISPLAY_SOURCE_IR;
    }
    /* Save notifies face_ir_ae to reload; the display source applies once the save succeeds. */
    ret = im_save_face_rec_param(g_face_rec_param);
    if (ret < 0) {
        IM_LOGE("Face settings save failed\n");
        show_toast(UI_FACE_SAVE_FAILED);
        return;
    }

    im_face_app_display_source_apply();
    show_toast(UI_FACE_SAVE_SUCCESS);
}

static void apply_face_setting_reset(void)
{
    IM_LOGI("Face setting reset button clicked\n");

    if (!im_face_app_ready()) {
        /* AE instance is not ready; resetting would write factory values into the INI as current */
        show_toast(UI_FACE_LOADING);
        return;
    }

    /* Copy factory config into the current one; only the manual switch changes liveness mode. */
    im_face_rec_param *factory_config = im_get_face_rec_factory_config();
    im_face_liveness_mode_t liveness_mode = g_face_rec_param->liveness_mode;
    memcpy(g_face_rec_param, factory_config, sizeof(im_face_rec_param));
    g_face_rec_param->liveness_mode = liveness_mode;

    /* Refresh the three target brightness sliders of Face AE; value labels update via callback */
    update_face_ae_section_ui(&ir_ae_ui,
                              g_face_rec_param->ir_ae_enabled,
                              g_face_rec_param->ir_target_brightness_normal,
                              g_face_rec_param->ir_target_brightness_low_light,
                              g_face_rec_param->ir_target_brightness_high_light);
    update_face_ae_section_ui(&rgb_ae_ui,
                              g_face_rec_param->rgb_ae_enabled,
                              g_face_rec_param->rgb_target_brightness_normal,
                              g_face_rec_param->rgb_target_brightness_low_light,
                              g_face_rec_param->rgb_target_brightness_high_light);
    lv_obj_add_flag(rgb_ae_ui.settings_section, LV_OBJ_FLAG_HIDDEN);
    lv_obj_add_flag(ir_ae_ui.settings_section, LV_OBJ_FLAG_HIDDEN);
    lv_label_set_text(rgb_ae_ui.arrow_label, LV_SYMBOL_RIGHT);
    lv_label_set_text(ir_ae_ui.arrow_label, LV_SYMBOL_RIGHT);
    expanded_ae_section = NULL;
    /* Restore the default expanded section from the current enable states */
    if (g_face_rec_param->rgb_ae_enabled) {
        /* RGB AE is enabled, so expand the RGB section by default */
        lv_obj_clear_flag(rgb_ae_ui.settings_section, LV_OBJ_FLAG_HIDDEN);
        lv_label_set_text(rgb_ae_ui.arrow_label, LV_SYMBOL_DOWN);
        expanded_ae_section = &rgb_ae_ui;
    } else if (g_face_rec_param->ir_ae_enabled) {
        /* RGB AE is not enabled, so expand the IR section if IR is enabled */
        lv_obj_clear_flag(ir_ae_ui.settings_section, LV_OBJ_FLAG_HIDDEN);
        lv_label_set_text(ir_ae_ui.arrow_label, LV_SYMBOL_DOWN);
        expanded_ae_section = &ir_ae_ui;
    }

    if (filllight_switch && lv_obj_is_valid(filllight_switch)) {
        if (g_face_rec_param->fill_light != 0) {
            lv_obj_add_state(filllight_switch, LV_STATE_CHECKED);
        } else {
            lv_obj_clear_state(filllight_switch, LV_STATE_CHECKED);
        }
        lv_event_send(filllight_switch, LV_EVENT_VALUE_CHANGED, NULL);
    }

    if (ir_filllight_switch && lv_obj_is_valid(ir_filllight_switch)) {
        if (g_face_rec_param->ir_fill_light != 0) {
            lv_obj_add_state(ir_filllight_switch, LV_STATE_CHECKED);
        } else {
            lv_obj_clear_state(ir_filllight_switch, LV_STATE_CHECKED);
        }
        lv_event_send(ir_filllight_switch, LV_EVENT_VALUE_CHANGED, NULL);
    }

    if (alive_th_slider && lv_obj_is_valid(alive_th_slider)) {
        lv_slider_set_value(alive_th_slider,
                            (g_face_rec_param->liveness_mode == IM_FACE_LIVENESS_MODE_RGB) ?
                                g_face_rec_param->rgb_alive_th : g_face_rec_param->ir_alive_th,
                            LV_ANIM_OFF);
        lv_event_send(alive_th_slider, LV_EVENT_VALUE_CHANGED, NULL);
    }

    if (compare_th_slider && lv_obj_is_valid(compare_th_slider)) {
        lv_slider_set_value(compare_th_slider, g_face_rec_param->compare_th, LV_ANIM_OFF);
        lv_event_send(compare_th_slider, LV_EVENT_VALUE_CHANGED, NULL);
    }

    if (det_conf_slider && lv_obj_is_valid(det_conf_slider)) {
        lv_slider_set_value(det_conf_slider, g_face_rec_param->det_conf, LV_ANIM_OFF);
        lv_event_send(det_conf_slider, LV_EVENT_VALUE_CHANGED, NULL);
    }

    /* Update the recognition sound switch display */
    if (rec_sound_switch && lv_obj_is_valid(rec_sound_switch)) {
        if (g_face_rec_param->rec_sound_enabled) {
            lv_obj_add_state(rec_sound_switch, LV_STATE_CHECKED);
        } else {
            lv_obj_clear_state(rec_sound_switch, LV_STATE_CHECKED);
        }
    }

    /* Sync the display source switch state after the reset. */
    if (display_source_switch && lv_obj_is_valid(display_source_switch)) {
        if (g_face_rec_param->display_source == IM_FACE_DISPLAY_SOURCE_RGB) {
            lv_obj_add_state(display_source_switch, LV_STATE_CHECKED);
        } else {
            lv_obj_clear_state(display_source_switch, LV_STATE_CHECKED);
        }
    }

    IM_LOGI("All parameters reset to default values\n");

    /* Save all face recognition parameters to the config file */
    if (im_save_face_rec_param(g_face_rec_param) < 0) {
        IM_LOGE("Reset parameters save failed\n");
        show_toast(UI_FACE_RESET_FAILED);
        return;
    }

    IM_LOGI("Reset parameters saved to configuration file\n");
    im_face_app_display_source_apply();
    show_toast(UI_FACE_RESET_SUCCESS);
}

static void reset_confirm_cb(lv_event_t *e)
{
    (void)e;
    apply_face_setting_reset();
}

static void reset_dialog_overlay_delete_cb(lv_event_t *e)
{
    (void)e;
    reset_dialog_overlay = NULL;
}

static void create_reset_dialog(void)
{
    jz_popup_item_t reset_popup_items[] = {
        JZ_POPUP_LABEL(NULL, UI_FACE_RESET_CONFIRM_MESSAGE, NULL, NULL),
        JZ_POPUP_BUTTON(NULL, UI_FACE_BUTTON_CANCEL, NULL, NULL),
        JZ_POPUP_BUTTON(NULL, UI_FACE_BUTTON_OK, reset_confirm_cb, NULL),
    };

    if (reset_dialog_overlay && lv_obj_is_valid(reset_dialog_overlay)) {
        return;
    }

    reset_dialog_overlay = lv_obj_create(lv_layer_top());
    lv_obj_add_event_cb(reset_dialog_overlay,
                        reset_dialog_overlay_delete_cb,
                        LV_EVENT_DELETE,
                        NULL);
    lv_obj_set_size(reset_dialog_overlay, LV_HOR_RES, LV_VER_RES);
    lv_obj_set_style_bg_color(reset_dialog_overlay, lv_color_hex(0x000000), LV_PART_MAIN);
    lv_obj_set_style_bg_opa(reset_dialog_overlay, LV_OPA_60, LV_PART_MAIN);
    lv_obj_set_style_border_width(reset_dialog_overlay, 0, LV_PART_MAIN);
    lv_obj_clear_flag(reset_dialog_overlay, LV_OBJ_FLAG_SCROLLABLE);

    if (jz_lv_popup_create(reset_dialog_overlay,
                           UI_FACE_RESET_CONFIRM_TITLE,
                           reset_popup_items,
                           sizeof(reset_popup_items) / sizeof(reset_popup_items[0])) == NULL) {
        lv_obj_del(reset_dialog_overlay);
    }
}

/* Reset the SoC through the system watchdog so the persisted setting takes
 * effect at boot. The reset policy lives in the system/watchdog component. */
static void face_setting_reboot(void)
{
#if defined(CONFIG_SYSTEM_WATCHDOG_REBOOT)
    error_code_t ret = im_system_reboot();

    if (ret != IM_OK) {
        IM_LOGE("face setting: reboot failed ret=%d", (int)ret);
        show_toast(UI_FACE_REBOOT_FAILED);
    }
#else
    IM_LOGW("face setting: reboot unavailable, watchdog reset entry disabled");
    show_toast(UI_FACE_REBOOT_FAILED);
#endif
}

/* Liveness mode switch confirmation callback */
static void liveness_mode_confirm_ok_cb(lv_event_t *e)
{
    (void)e;

    /* Read the switch state back into the config; restart so the new liveness mode takes effect */
    if (liveness_mode_switch && lv_obj_is_valid(liveness_mode_switch)) {
        g_face_rec_param->liveness_mode = lv_obj_has_state(liveness_mode_switch, LV_STATE_CHECKED) ?
            IM_FACE_LIVENESS_MODE_RGB : IM_FACE_LIVENESS_MODE_IR;
    }   // Write the switch state into the in-memory config
    if (im_save_face_rec_param(g_face_rec_param) < 0) {
        IM_LOGE("save liveness model failed\n");
        show_toast(UI_FACE_SAVE_FAILED);
        return;
    }   // Persist to JSON
    face_setting_reboot();  // Restart
}

/* Liveness mode switch cancel callback */
static void liveness_mode_confirm_cancel_cb(lv_event_t *e)
{
    (void)e;

    /* On cancel, restore the switch visual state from the config; the flag avoids re-entering it */
    liveness_mode_updating = true;
    if (liveness_mode_switch && lv_obj_is_valid(liveness_mode_switch)) {
        if (g_face_rec_param->liveness_mode == IM_FACE_LIVENESS_MODE_RGB) {
            lv_obj_add_state(liveness_mode_switch, LV_STATE_CHECKED);
        } else {
            lv_obj_clear_state(liveness_mode_switch, LV_STATE_CHECKED);
        }
    }
    liveness_mode_updating = false;
}

static void liveness_mode_dialog_overlay_delete_cb(lv_event_t *e)
{
    (void)e;
    liveness_mode_dialog_overlay = NULL;
}

static void create_liveness_mode_confirm_dialog(void)
{
    jz_popup_item_t popup_items[] = {
        JZ_POPUP_LABEL(NULL, UI_FACE_LIVENESS_MODE_CONFIRM_MESSAGE, NULL, NULL),
        JZ_POPUP_BUTTON(NULL, UI_FACE_BUTTON_CANCEL, liveness_mode_confirm_cancel_cb, NULL),
        JZ_POPUP_BUTTON(NULL, UI_FACE_BUTTON_OK, liveness_mode_confirm_ok_cb, NULL),
    };

    if (liveness_mode_dialog_overlay && lv_obj_is_valid(liveness_mode_dialog_overlay)) {
        return;
    }

    liveness_mode_dialog_overlay = lv_obj_create(lv_layer_top());
    lv_obj_add_event_cb(liveness_mode_dialog_overlay,
                        liveness_mode_dialog_overlay_delete_cb,
                        LV_EVENT_DELETE,
                        NULL);
    lv_obj_set_size(liveness_mode_dialog_overlay, LV_HOR_RES, LV_VER_RES);
    lv_obj_set_style_bg_color(liveness_mode_dialog_overlay, lv_color_hex(0x000000), LV_PART_MAIN);
    lv_obj_set_style_bg_opa(liveness_mode_dialog_overlay, LV_OPA_60, LV_PART_MAIN);
    lv_obj_set_style_border_width(liveness_mode_dialog_overlay, 0, LV_PART_MAIN);
    lv_obj_clear_flag(liveness_mode_dialog_overlay, LV_OBJ_FLAG_SCROLLABLE);

    if (jz_lv_popup_create(liveness_mode_dialog_overlay,
                           UI_FACE_LIVENESS_MODE_CONFIRM_TITLE,
                           popup_items,
                           sizeof(popup_items) / sizeof(popup_items[0])) == NULL) {
        lv_obj_del(liveness_mode_dialog_overlay);
    }
}

static void liveness_mode_switch_event_cb(lv_event_t *e)
{
    (void)e;

    if (liveness_mode_updating) {
        return;
    }
    create_liveness_mode_confirm_dialog();
}

static void face_setting_reset_cb(lv_event_t *e)
{
    (void)e;
    create_reset_dialog();
}

static void face_ae_save_cb(lv_event_t *e)
{
    (void)e;
    IM_LOGI("Face settings save button clicked\n");

    save_face_settings();
}

static void face_ae_brightness_value_cb(lv_event_t *e)
{
    lv_obj_t *slider = lv_event_get_target(e);
    lv_obj_t *label = (lv_obj_t *)lv_event_get_user_data(e);
    char buf[8];

    if (slider == NULL || label == NULL || !lv_obj_is_valid(label)) {
        return;
    }

    lv_snprintf(buf, sizeof(buf), "%d", (int)lv_slider_get_value(slider));
    lv_label_set_text(label, buf);
}

static void face_ae_brightness_step_cb(lv_event_t *e)
{
    face_ae_brightness_step_ctx_t *ctx = (face_ae_brightness_step_ctx_t *)lv_event_get_user_data(e);
    int value;

    if (ctx == NULL || ctx->slider == NULL || !lv_obj_is_valid(ctx->slider)) {
        return;
    }

    value = lv_slider_get_value(ctx->slider) + ctx->step;
    if (value < IM_FACE_AE_TARGET_BRIGHTNESS_MIN) {
        value = IM_FACE_AE_TARGET_BRIGHTNESS_MIN;
    } else if (value > IM_FACE_AE_TARGET_BRIGHTNESS_MAX) {
        value = IM_FACE_AE_TARGET_BRIGHTNESS_MAX;
    }

    lv_slider_set_value(ctx->slider, value, LV_ANIM_OFF);
    lv_event_send(ctx->slider, LV_EVENT_VALUE_CHANGED, NULL);
}

/* Sync the face AE parameters to the UI controls */
static void update_face_ae_section_ui(face_ae_section_ui_t *section,
                                      int enabled,
                                      int normal_target,
                                      int low_light_target,
                                      int high_light_target)
{
    if (section == NULL) {
        return;
    }

    if (section->enable_switch && lv_obj_is_valid(section->enable_switch)) {
        if (enabled) {
            lv_obj_add_state(section->enable_switch, LV_STATE_CHECKED);
        } else {
            lv_obj_clear_state(section->enable_switch, LV_STATE_CHECKED);
        }
    }
    /* Hide and collapse the settings section when AE is disabled */
    if (!enabled && section->settings_section && lv_obj_is_valid(section->settings_section)) {
        lv_obj_add_flag(section->settings_section, LV_OBJ_FLAG_HIDDEN);
        lv_label_set_text(section->arrow_label, LV_SYMBOL_RIGHT);
        if (expanded_ae_section == section) {
            expanded_ae_section = NULL;
        }
    }
    if (section->normal_slider && lv_obj_is_valid(section->normal_slider)) {
        lv_slider_set_value(section->normal_slider, normal_target, LV_ANIM_OFF);
        lv_event_send(section->normal_slider, LV_EVENT_VALUE_CHANGED, NULL);
    }
    if (section->low_light_slider && lv_obj_is_valid(section->low_light_slider)) {
        lv_slider_set_value(section->low_light_slider, low_light_target, LV_ANIM_OFF);
        lv_event_send(section->low_light_slider, LV_EVENT_VALUE_CHANGED, NULL);
    }
    if (section->high_light_slider && lv_obj_is_valid(section->high_light_slider)) {
        lv_slider_set_value(section->high_light_slider, high_light_target, LV_ANIM_OFF);
        lv_event_send(section->high_light_slider, LV_EVENT_VALUE_CHANGED, NULL);
    }
}

/* Poll until the AE instances are ready, then build both AE sections so no re-entry is needed */
static void ae_ready_timer_cb(lv_timer_t *timer)
{
    lv_obj_t *parent = timer->user_data;

    if (parent == NULL || !lv_obj_is_valid(parent)) {
        /* The page is closed, stop polling */
        lv_timer_del(timer);
        ae_ready_timer = NULL;
        ae_loading_label = NULL;
        return;
    }

    if (!im_face_app_ready()) {
        return;
    }

    lv_timer_del(timer);
    ae_ready_timer = NULL;

    /* Once ready, drop the loading hint and build sections from the published effective values */
    if (ae_loading_label && lv_obj_is_valid(ae_loading_label)) {
        lv_obj_del(ae_loading_label);
    }
    ae_loading_label = NULL;
    im_face_ae_get_param(g_face_rec_param);
    im_face_ir_ae_get_param(g_face_rec_param);
    create_face_ae_rows(parent);
}

static void add_face_ae_brightness_step_button(lv_obj_t *row, lv_obj_t *slider, const char *text, int step)
{
    lv_obj_t *button;
    lv_obj_t *label;
    face_ae_brightness_step_ctx_t *ctx;

    if (row == NULL || slider == NULL || brightness_step_ctx_count >= JZ_LV_ARRAY_SIZE(brightness_step_ctx)) {
        return;
    }

    ctx = &brightness_step_ctx[brightness_step_ctx_count++];
    ctx->slider = slider;
    ctx->step = step;

    button = lv_btn_create(row);
    lv_obj_set_size(button, 28, 28);
    lv_obj_set_style_radius(button, 5, LV_PART_MAIN);
    lv_obj_set_style_pad_all(button, 0, LV_PART_MAIN);
    lv_obj_add_event_cb(button, face_ae_brightness_step_cb, LV_EVENT_CLICKED, ctx);

    label = lv_label_create(button);
    lv_label_set_text(label, text);
    lv_obj_set_style_text_font(label, &jz_ui_font_16, LV_PART_MAIN);
    lv_obj_center(label);
}

static lv_obj_t *create_face_ae_brightness_slider(lv_obj_t *parent, const char *label_text, int initial_value)
{
    lv_obj_t *row;
    lv_obj_t *label;
    lv_obj_t *slider;
    lv_obj_t *value_label;
    char buf[8];

    /* AE three-scene brightness uses a compact row to keep a wrapped slider off the buttons */
    row = lv_obj_create(parent);
    lv_obj_set_size(row, LV_PCT(100), 32);
    lv_obj_set_flex_flow(row, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(row, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_clear_flag(row, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_style_bg_opa(row, LV_OPA_TRANSP, LV_PART_MAIN);
    lv_obj_set_style_border_width(row, 0, LV_PART_MAIN);
    lv_obj_set_style_pad_all(row, 0, LV_PART_MAIN);
    lv_obj_set_style_pad_column(row, 4, LV_PART_MAIN);

    label = lv_label_create(row);
    lv_label_set_text(label, label_text);
    lv_label_set_long_mode(label, LV_LABEL_LONG_CLIP);
    lv_obj_set_width(label, 120);
    lv_obj_set_style_text_font(label, &jz_ui_font_16, LV_PART_MAIN);
    lv_obj_set_style_text_color(label, lv_color_hex(0x333333), LV_PART_MAIN);

    slider = lv_slider_create(row);
    lv_obj_set_flex_grow(slider, 1);
    lv_slider_set_range(slider, IM_FACE_AE_TARGET_BRIGHTNESS_MIN, IM_FACE_AE_TARGET_BRIGHTNESS_MAX);
    lv_slider_set_value(slider, initial_value, LV_ANIM_OFF);

    value_label = lv_label_create(row);
    lv_snprintf(buf, sizeof(buf), "%d", initial_value);
    lv_label_set_text(value_label, buf);
    lv_label_set_long_mode(value_label, LV_LABEL_LONG_CLIP);
    lv_obj_set_width(value_label, 32);
    lv_obj_set_style_text_font(value_label, &jz_ui_font_16, LV_PART_MAIN);
    lv_obj_set_style_text_align(value_label, LV_TEXT_ALIGN_RIGHT, LV_PART_MAIN);
    lv_obj_add_event_cb(slider, face_ae_brightness_value_cb, LV_EVENT_VALUE_CHANGED, value_label);

    add_face_ae_brightness_step_button(row, slider, "-", -1);
    add_face_ae_brightness_step_button(row, slider, "+", 1);

    return slider;
}

static lv_obj_t *create_face_ae_settings_section(lv_obj_t *parent,
                                                  face_ae_section_ui_t *section,
                                                  int normal_target,
                                                  int low_light_target,
                                                  int high_light_target)
{
    if (parent == NULL || section == NULL) {
        return NULL;
    }

    section->settings_section = lv_obj_create(parent);
    lv_obj_set_flex_flow(section->settings_section, LV_FLEX_FLOW_COLUMN);
    lv_obj_clear_flag(section->settings_section, LV_OBJ_FLAG_SCROLLABLE);
    jz_lv_apply_style_by_name(section->settings_section,
                              "FACE_AE_SETTINGS_SECTION",
                              ui_face_setting_style_d,
                              JZ_LV_ARRAY_SIZE(ui_face_setting_style_d));

    section->normal_slider = create_face_ae_brightness_slider(section->settings_section,
                                                              UI_FACE_NORMAL_TARGET_BRIGHTNESS,
                                                              normal_target);
    section->low_light_slider = create_face_ae_brightness_slider(section->settings_section,
                                                                 UI_FACE_LOW_LIGHT_TARGET_BRIGHTNESS,
                                                                 low_light_target);
    section->high_light_slider = create_face_ae_brightness_slider(section->settings_section,
                                                                  UI_FACE_HIGH_LIGHT_TARGET_BRIGHTNESS,
                                                                  high_light_target);
    lv_obj_add_flag(section->settings_section, LV_OBJ_FLAG_HIDDEN);
    return section->settings_section;
}

static lv_obj_t *create_setting_switch_row(lv_obj_t *parent, const char *label_text,
                                           lv_event_cb_t event_cb, lv_obj_t **out_switch)
{
    lv_obj_t *row = lv_obj_create(parent);
    lv_obj_t *label;

    lv_obj_set_flex_flow(row, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(row, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_clear_flag(row, LV_OBJ_FLAG_SCROLLABLE);
    jz_lv_apply_style_by_name(row, "REC_SOUND_ROW", ui_face_setting_style_d,
                              JZ_LV_ARRAY_SIZE(ui_face_setting_style_d));

    label = lv_label_create(row);
    lv_label_set_text(label, label_text);
    jz_lv_apply_style_by_name(label, "FACE_AE_LABEL", ui_face_setting_style_d,
                              JZ_LV_ARRAY_SIZE(ui_face_setting_style_d));

    *out_switch = lv_switch_create(row);
    lv_obj_add_event_cb(*out_switch, event_cb, LV_EVENT_VALUE_CHANGED, NULL);

    return row;
}

static lv_obj_t *create_rec_sound_switch_row(lv_obj_t *parent)
{
    lv_obj_t *sound_row = create_setting_switch_row(parent, UI_FACE_REC_SOUND,
                                                   rec_sound_switch_event_cb, &rec_sound_switch);

    /* Set the initial state */
    if (g_face_rec_param->rec_sound_enabled) {
        lv_obj_add_state(rec_sound_switch, LV_STATE_CHECKED);
    }

    return sound_row;
}

static lv_obj_t *create_display_source_switch_row(lv_obj_t *parent)
{
    lv_obj_t *source_row = lv_obj_create(parent);
    lv_obj_t *source_label;
    lv_obj_t *ir_label;
    lv_obj_t *rgb_label;

    lv_obj_set_flex_flow(source_row, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(source_row, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_clear_flag(source_row, LV_OBJ_FLAG_SCROLLABLE);
    jz_lv_apply_style_by_name(source_row, "REC_SOUND_ROW", ui_face_setting_style_d,
                              JZ_LV_ARRAY_SIZE(ui_face_setting_style_d));

    source_label = lv_label_create(source_row);
    lv_label_set_text(source_label, UI_FACE_DISPLAY_SOURCE);
    jz_lv_apply_style_by_name(source_label, "FACE_AE_LABEL", ui_face_setting_style_d,
                              JZ_LV_ARRAY_SIZE(ui_face_setting_style_d));

    ir_label = lv_label_create(source_row);
    lv_label_set_text(ir_label, UI_FACE_DISPLAY_SOURCE_IR);
    lv_obj_set_style_text_font(ir_label, &jz_ui_font_16, LV_PART_MAIN);
    lv_obj_set_style_text_color(ir_label, lv_color_hex(0x333333), LV_PART_MAIN);
    display_source_switch = lv_switch_create(source_row);
    rgb_label = lv_label_create(source_row);
    lv_label_set_text(rgb_label, UI_FACE_DISPLAY_SOURCE_RGB);
    lv_obj_set_style_text_font(rgb_label, &jz_ui_font_16, LV_PART_MAIN);
    lv_obj_set_style_text_color(rgb_label, lv_color_hex(0x333333), LV_PART_MAIN);

    if (g_face_rec_param->display_source == IM_FACE_DISPLAY_SOURCE_RGB) {
        lv_obj_add_state(display_source_switch, LV_STATE_CHECKED);
    }

    return source_row;
}

static lv_obj_t *create_liveness_mode_switch_row(lv_obj_t *parent)
{
    lv_obj_t *model_row = lv_obj_create(parent);
    lv_obj_t *model_label;
    lv_obj_t *ir_label;
    lv_obj_t *rgb_label;

    lv_obj_set_flex_flow(model_row, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(model_row, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_clear_flag(model_row, LV_OBJ_FLAG_SCROLLABLE);
    jz_lv_apply_style_by_name(model_row, "REC_SOUND_ROW", ui_face_setting_style_d,
                              JZ_LV_ARRAY_SIZE(ui_face_setting_style_d));

    model_label = lv_label_create(model_row);
    lv_label_set_text(model_label, UI_FACE_LIVENESS_MODE);
    jz_lv_apply_style_by_name(model_label, "FACE_AE_LABEL", ui_face_setting_style_d,
                              JZ_LV_ARRAY_SIZE(ui_face_setting_style_d));

    ir_label = lv_label_create(model_row);
    lv_label_set_text(ir_label, UI_FACE_DISPLAY_SOURCE_IR);
    lv_obj_set_style_text_font(ir_label, &jz_ui_font_16, LV_PART_MAIN);
    lv_obj_set_style_text_color(ir_label, lv_color_hex(0x333333), LV_PART_MAIN);
    liveness_mode_switch = lv_switch_create(model_row);
    rgb_label = lv_label_create(model_row);
    lv_label_set_text(rgb_label, UI_FACE_DISPLAY_SOURCE_RGB);
    lv_obj_set_style_text_font(rgb_label, &jz_ui_font_16, LV_PART_MAIN);
    lv_obj_set_style_text_color(rgb_label, lv_color_hex(0x333333), LV_PART_MAIN);

    if (g_face_rec_param->liveness_mode == IM_FACE_LIVENESS_MODE_RGB) {
        lv_obj_add_state(liveness_mode_switch, LV_STATE_CHECKED);
    }

    lv_obj_add_event_cb(liveness_mode_switch, liveness_mode_switch_event_cb, LV_EVENT_VALUE_CHANGED, NULL);
    /* RGB liveness model opens after the algorithm SDK fix; the switch is currently masked out. */
    // lv_obj_add_flag(model_row, LV_OBJ_FLAG_HIDDEN);

    return model_row;
}

/* Create one AE mode row (RGB or IR) with a header bar and an expandable three-scene slider */
static lv_obj_t *create_face_ae_mode_row(lv_obj_t *parent,
                                          face_ae_section_ui_t *section,
                                          const char *title,
                                          int enabled,
                                          int normal_target,
                                          int low_light_target,
                                          int high_light_target)
{
    lv_obj_t *control_row;
    lv_obj_t *mode_label;

    memset(section, 0, sizeof(*section));
    /* Outer container: vertical layout wrapping the header row plus the settings section */
    section->root = lv_obj_create(parent);
    lv_obj_set_flex_flow(section->root, LV_FLEX_FLOW_COLUMN);
    lv_obj_clear_flag(section->root, LV_OBJ_FLAG_SCROLLABLE);
    jz_lv_apply_style_by_name(section->root, "FACE_AE_MODE_ROW", ui_face_setting_style_d,
                              JZ_LV_ARRAY_SIZE(ui_face_setting_style_d));

    /* Header row: arrow + name + switch; clicking expands/collapses the settings section */
    control_row = lv_obj_create(section->root);
    lv_obj_set_flex_flow(control_row, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(control_row, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_add_flag(control_row, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_clear_flag(control_row, LV_OBJ_FLAG_SCROLLABLE);
    jz_lv_apply_style_by_name(control_row, "FACE_AE_CONTROL_ROW", ui_face_setting_style_d,
                              JZ_LV_ARRAY_SIZE(ui_face_setting_style_d));
    lv_obj_set_style_bg_color(control_row, lv_color_hex(0xE8F2F4), LV_STATE_PRESSED);
    lv_obj_add_event_cb(control_row, face_ae_section_click_cb, LV_EVENT_CLICKED, section);

    /* Expand/collapse arrow */
    section->arrow_label = lv_label_create(control_row);
    lv_label_set_text(section->arrow_label, LV_SYMBOL_RIGHT);
    lv_obj_set_width(section->arrow_label, 16);
    lv_obj_set_style_text_align(section->arrow_label, LV_TEXT_ALIGN_CENTER, LV_PART_MAIN);
    lv_obj_set_style_text_color(section->arrow_label, lv_color_hex(0x58757C), LV_PART_MAIN);
    lv_obj_set_style_text_font(section->arrow_label, &lv_font_montserrat_14, LV_PART_MAIN);

    /* AE mode name (RGB AE / IR AE) */
    mode_label = lv_label_create(control_row);
    lv_label_set_text(mode_label, title);
    jz_lv_apply_style_by_name(mode_label, "FACE_AE_LABEL", ui_face_setting_style_d,
                              JZ_LV_ARRAY_SIZE(ui_face_setting_style_d));

    /* Enable switch */
    section->enable_switch = lv_switch_create(control_row);
    lv_obj_add_event_cb(section->enable_switch, face_ae_switch_event_cb, LV_EVENT_VALUE_CHANGED, section);
    if (enabled) {
        lv_obj_add_state(section->enable_switch, LV_STATE_CHECKED);
    }

    /* Three-scene target brightness sliders (hidden by default, shown when expanded) */
    create_face_ae_settings_section(section->root,
                                    section,
                                    normal_target,
                                    low_light_target,
                                    high_light_target);
    return section->root;
}

/* Build both RGB/IR AE sections from the effective values and restore the default expanded one */
static void create_face_ae_rows(lv_obj_t *parent)
{
    create_face_ae_mode_row(parent,
                            &rgb_ae_ui,
                            UI_FACE_RGB_AE,
                            g_face_rec_param->rgb_ae_enabled,
                            g_face_rec_param->rgb_target_brightness_normal,
                            g_face_rec_param->rgb_target_brightness_low_light,
                            g_face_rec_param->rgb_target_brightness_high_light);
    create_face_ae_mode_row(parent,
                            &ir_ae_ui,
                            UI_FACE_IR_AE,
                            g_face_rec_param->ir_ae_enabled,
                            g_face_rec_param->ir_target_brightness_normal,
                            g_face_rec_param->ir_target_brightness_low_light,
                            g_face_rec_param->ir_target_brightness_high_light);
    /* IR AE only runs in IR mode, which is the only mode that opens the IR camera. */
    if (g_face_rec_param->liveness_mode != IM_FACE_LIVENESS_MODE_IR) {
        lv_obj_add_flag(ir_ae_ui.root, LV_OBJ_FLAG_HIDDEN);
    }

    if (g_face_rec_param->rgb_ae_enabled) {
        /* RGB AE is enabled, so expand the RGB section by default */
        lv_obj_clear_flag(rgb_ae_ui.settings_section, LV_OBJ_FLAG_HIDDEN);
        lv_label_set_text(rgb_ae_ui.arrow_label, LV_SYMBOL_DOWN);
        expanded_ae_section = &rgb_ae_ui;
    } else if (g_face_rec_param->liveness_mode == IM_FACE_LIVENESS_MODE_IR &&
               g_face_rec_param->ir_ae_enabled) {
        /* RGB AE is not enabled, so expand the IR section if IR is enabled */
        lv_obj_clear_flag(ir_ae_ui.settings_section, LV_OBJ_FLAG_HIDDEN);
        lv_label_set_text(ir_ae_ui.arrow_label, LV_SYMBOL_DOWN);
        expanded_ae_section = &ir_ae_ui;
    }
}

/* Create the action bar at the bottom of the settings page */
static void create_face_setting_footer(lv_obj_t *popup)
{
    lv_obj_t *footer;
    lv_obj_t *button_container;
    lv_obj_t *reset_btn;
    lv_obj_t *save_btn;
    lv_obj_t *reset_label;
    lv_obj_t *save_label;

    /* Bottom action bar: fixed height, horizontally centered */
    footer = lv_obj_create(popup);
    lv_obj_set_size(footer, LV_PCT(100), 72);
    lv_obj_set_flex_flow(footer, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(footer, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_clear_flag(footer, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_style_bg_color(footer, lv_color_hex(0xDDEFF3), LV_PART_MAIN);
    lv_obj_set_style_bg_opa(footer, LV_OPA_COVER, LV_PART_MAIN);
    lv_obj_set_style_border_width(footer, 0, LV_PART_MAIN);
    lv_obj_set_style_pad_all(footer, 6, LV_PART_MAIN);

    /* Reset + save buttons */
    /* Bottom buttons use explicit sizes so the container can grow while the buttons stay 32px. */
    button_container = lv_obj_create(footer);
    lv_obj_set_size(button_container, LV_PCT(100), LV_SIZE_CONTENT);
    lv_obj_set_flex_flow(button_container, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(button_container, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_clear_flag(button_container, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_style_bg_opa(button_container, LV_OPA_TRANSP, LV_PART_MAIN);
    lv_obj_set_style_border_width(button_container, 0, LV_PART_MAIN);
    lv_obj_set_style_pad_all(button_container, 0, LV_PART_MAIN);
    lv_obj_set_style_pad_column(button_container, 16, LV_PART_MAIN);

    reset_btn = lv_btn_create(button_container);
    lv_obj_set_size(reset_btn, 120, 45);
    lv_obj_set_style_bg_color(reset_btn, lv_color_hex(0x3B82F6), LV_PART_MAIN);
    lv_obj_set_style_radius(reset_btn, 5, LV_PART_MAIN);
    lv_obj_set_style_text_font(reset_btn, &jz_ui_font_16, LV_PART_MAIN);
    lv_obj_add_event_cb(reset_btn, face_setting_reset_cb, LV_EVENT_CLICKED, NULL);

    reset_label = lv_label_create(reset_btn);
    lv_label_set_text(reset_label, UI_FACE_RESET);
    lv_obj_set_style_text_color(reset_label, lv_color_hex(0xFFFFFF), LV_PART_MAIN);
    lv_obj_center(reset_label);

    save_btn = lv_btn_create(button_container);
    lv_obj_set_size(save_btn, 120, 45);
    lv_obj_set_style_bg_color(save_btn, lv_color_hex(0x3B82F6), LV_PART_MAIN);
    lv_obj_set_style_radius(save_btn, 5, LV_PART_MAIN);
    lv_obj_set_style_text_font(save_btn, &jz_ui_font_16, LV_PART_MAIN);
    lv_obj_add_event_cb(save_btn, face_ae_save_cb, LV_EVENT_CLICKED, NULL);

    save_label = lv_label_create(save_btn);
    lv_label_set_text(save_label, UI_FACE_SAVE);
    lv_obj_set_style_text_color(save_label, lv_color_hex(0xFFFFFF), LV_PART_MAIN);
    lv_obj_center(save_label);
    lv_obj_move_foreground(footer);
}

lv_obj_t *create_face_setting(lv_obj_t *parent)
{
    bool ae_ready;

    g_face_rec_param = im_get_face_rec_param();
    /* The three scene targets of both instances live in the instance INIs: show the values in
     * effect instead of the factory values. Before the instances are up they have published
     * nothing, so the AE sections stay disabled and are refreshed by ae_ready_timer_cb() once
     * the worker reports ready. */
    ae_ready = im_face_app_ready();
    if (ae_ready) {
        im_face_ae_get_param(g_face_rec_param);
        im_face_ir_ae_get_param(g_face_rec_param);
    }
    brightness_step_ctx_count = 0;
    expanded_ae_section = NULL;
    memset(&rgb_ae_ui, 0, sizeof(rgb_ae_ui));
    memset(&ir_ae_ui, 0, sizeof(ir_ae_ui));

    lv_obj_t *popup = lv_obj_create(parent);
    lv_obj_set_pos(popup, 0, 0);
    lv_obj_clear_flag(popup, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_style_pad_left(popup, 0, 0);
    jz_lv_apply_style_by_name(popup, "POPUP", ui_face_setting_style_d, JZ_LV_ARRAY_SIZE(ui_face_setting_style_d));

    /* Create the top bar */
    lv_obj_t *top_bar = lv_obj_create(popup);
    lv_obj_clear_flag(top_bar, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_flex_align(top_bar, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    jz_lv_apply_style_by_name(top_bar, "TOP_BAR", ui_face_setting_style_d, JZ_LV_ARRAY_SIZE(ui_face_setting_style_d));

    /* Create the back button */
    lv_obj_t *back_btn = lv_btn_create(top_bar);
    lv_obj_add_flag(back_btn, LV_OBJ_FLAG_FLEX_IN_NEW_TRACK);
    lv_obj_set_style_pad_left(back_btn, 10, 0);
    jz_lv_apply_style_by_name(back_btn, "BTN", ui_face_setting_style_d, JZ_LV_ARRAY_SIZE(ui_face_setting_style_d));

    /* Back button icon */
    lv_obj_t *back_icon = lv_label_create(back_btn);
    lv_label_set_text(back_icon, LV_SYMBOL_LEFT);
    lv_obj_set_style_text_color(back_icon, lv_color_hex(0xFFFFFF), 0);
    lv_obj_center(back_icon);

    /* Add the click event */
    lv_obj_add_event_cb(back_btn, back_btn_click_handler, LV_EVENT_CLICKED, popup);

    /* Create the title */
    lv_obj_t *title_label = lv_label_create(top_bar);
    lv_label_set_text(title_label, UI_FACE_SETTING_TITLE);
    lv_obj_set_flex_grow(title_label, 1);
    jz_lv_apply_style_by_name(title_label, "TITLE", ui_face_setting_style_d, JZ_LV_ARRAY_SIZE(ui_face_setting_style_d));

    /* Slider content area */
    lv_obj_t *slider_cont = lv_menu_section_create(popup);
    lv_obj_set_size(slider_cont, LV_PCT(100), 0);
    lv_obj_set_flex_grow(slider_cont, 1);
    lv_obj_set_scroll_dir(slider_cont, LV_DIR_VER);
    lv_obj_set_scrollbar_mode(slider_cont, LV_SCROLLBAR_MODE_AUTO);

    create_setting_switch_row(slider_cont, UI_SETTING_FILLLIGHT, filllight_switch_event_cb,
                              &filllight_switch);
    if (g_face_rec_param->fill_light != 0) {
        lv_obj_add_state(filllight_switch, LV_STATE_CHECKED);
    }

    lv_obj_t *ir_filllight_row = create_setting_switch_row(slider_cont, UI_SETTING_IR_FILLLIGHT,
                                                           ir_filllight_switch_event_cb,
                                                           &ir_filllight_switch);
    if (g_face_rec_param->ir_fill_light != 0) {
        lv_obj_add_state(ir_filllight_switch, LV_STATE_CHECKED);
    }
#ifndef CONFIG_SOC_SERIES_G32S10
    lv_obj_add_flag(ir_filllight_row, LV_OBJ_FLAG_HIDDEN);
#endif
    /* The IR fill light only exists in IR mode; off mode opens no IR camera at all. */
    if (g_face_rec_param->liveness_mode != IM_FACE_LIVENESS_MODE_IR) {
        lv_obj_add_flag(ir_filllight_row, LV_OBJ_FLAG_HIDDEN);
    }

    /* Off mode never scores liveness, so its threshold slider has nothing to configure. */
    if (g_face_rec_param->liveness_mode != IM_FACE_LIVENESS_MODE_OFF) {
        const char *live_label = (g_face_rec_param->liveness_mode == IM_FACE_LIVENESS_MODE_RGB) ?
            UI_FACE_LIVE_RGB : UI_FACE_LIVE_IR;
        int live_th = (g_face_rec_param->liveness_mode == IM_FACE_LIVENESS_MODE_RGB) ?
            g_face_rec_param->rgb_alive_th : g_face_rec_param->ir_alive_th;

        alive_th_slider = jz_lv_menu_slider_create(slider_cont, NULL, live_label, 0, 100, live_th,
                                                   face_slider_event_cb, (void *)LV_FACE_RANGE_TYPE_1);
        lv_obj_t *alive_container = lv_obj_get_parent(alive_th_slider);
        lv_obj_set_width(alive_container, LV_PCT(FACE_SETTING_SLIDER_WIDTH_PCT));
    }

    compare_th_slider = jz_lv_menu_slider_create(slider_cont, NULL, UI_FACE_COMPARE, 0, 100, g_face_rec_param->compare_th,
                                                 face_slider_event_cb, (void *)LV_FACE_RANGE_TYPE_2);
    lv_obj_t *compare_container = lv_obj_get_parent(compare_th_slider);
    lv_obj_set_width(compare_container, LV_PCT(FACE_SETTING_SLIDER_WIDTH_PCT));

    det_conf_slider = jz_lv_menu_slider_create(slider_cont, NULL, UI_FACE_PEOPLE, 0, 100, g_face_rec_param->det_conf,
                                               face_slider_event_cb, (void *)LV_FACE_RANGE_TYPE_3);
    lv_obj_t *det_container = lv_obj_get_parent(det_conf_slider);
    lv_obj_set_width(det_container, LV_PCT(FACE_SETTING_SLIDER_WIDTH_PCT));

    create_rec_sound_switch_row(slider_cont);
    /* The IR/RGB display source switch only makes sense when the IR camera is open. */
    if (g_face_rec_param->liveness_mode == IM_FACE_LIVENESS_MODE_IR) {
        create_display_source_switch_row(slider_cont);
    }
    /* Off mode has no liveness at all, so the IR/RGB model switch has nothing to choose. */
    if (g_face_rec_param->liveness_mode != IM_FACE_LIVENESS_MODE_OFF) {
        create_liveness_mode_switch_row(slider_cont);
    }
    if (ae_ready) {
        create_face_ae_rows(slider_cont);
    } else {
        /* AE instances are not ready: hold the AE area with a loading hint until they publish. */
        ae_loading_label = lv_label_create(slider_cont);
        lv_label_set_text(ae_loading_label, UI_FACE_LOADING);
        lv_obj_set_style_text_font(ae_loading_label, &jz_ui_font_16, LV_PART_MAIN);
        lv_obj_set_style_text_color(ae_loading_label, lv_color_hex(0x58757C), LV_PART_MAIN);
        lv_obj_set_style_pad_left(ae_loading_label, 16, LV_PART_MAIN);
        ae_ready_timer = lv_timer_create(ae_ready_timer_cb, 100, slider_cont);
    }
    create_face_setting_footer(popup);

    return popup;
}
