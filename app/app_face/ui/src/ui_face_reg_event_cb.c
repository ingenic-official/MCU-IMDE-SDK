#include "ui_face_reg.h"
#include "ui_video.h"
#include "ui_face_style.h"
#include "jz_lvgl_widget.h"
#include "face_app.h"
#include "face_reg_core.h"
#include "face_reg_camera.h"
#include "face_reg_batch_local.h"
#include "face_feat_db.h"
#include <unistd.h>
#include "im_log.h"
#include "os/thread.h"
#include "face_types.h"

#define UI_CONT_COLOR 0xF3F9FA
#define UI_RESULT_COLOR 0xcccccc
#define UI_FACE_PAGE_COLOR 0xDDEFF3
#define UI_FACE_TEXT_COLOR 0x333333
#define UI_FACE_BLUE 0x3B82F6
#define UI_FACE_BLUE_PRESSED 0x2563EB
#define UI_FACE_DANGER_COLOR 0xB52C37
#define UI_FACE_DANGER_TINT 0xFFF4F4
#define UI_BATCH_REG_START_BG UI_FACE_DANGER_COLOR
#define UI_BATCH_REG_STOP_BG UI_FACE_BLUE

#define UI_FACE_FRAME_W (UI_LCD_WIDTH - UI_LCD_WIDTH/7)
#define UI_FACE_FRAME_H (UI_VIDEO_HEIGHT - UI_STATUS_BAR_HEIGHT - UI_VIDEO_HEIGHT/8)
#define UI_FACE_FRAME_Y_POS (UI_STATUS_BAR_HEIGHT + UI_VIDEO_HEIGHT/16 + 10)

jz_lv_style_t ui_setting_face_reg_style_d[] = {
    {"FACE_FRAME",
     {{JZ_LV_STYLE_SET_SIZE, {.width = UI_FACE_FRAME_W, .height = UI_FACE_FRAME_H}},
      {JZ_LV_STYLE_BG_OPA, {.opa = LV_OPA_TRANSP, .part = LV_PART_MAIN}},
      {JZ_LV_STYLE_ALIGN, {.align.align = LV_ALIGN_TOP_MID, .align.x_ofs = 0, .align.y_ofs = UI_FACE_FRAME_Y_POS}}},
     3},
    {"COUNTDOWN_LABEL",
     {{JZ_LV_STYLE_TEXT_FONT, {.font = &lv_font_montserrat_48, .part = LV_PART_MAIN}},
      {JZ_LV_STYLE_TEXT_COLOR, {.color = 0xFF0000, .part = LV_PART_MAIN}},
      {JZ_LV_STYLE_ALIGN, {.align.align = LV_ALIGN_CENTER, .align.x_ofs = 0, .align.y_ofs = 20}}},
     3},

    {"PROMPT_LABEL",
     {
         {JZ_LV_STYLE_TEXT_FONT, {.font = &jz_ui_font_16, .part = LV_PART_MAIN}},
         {JZ_LV_STYLE_TEXT_COLOR, {.color = 0xFFFF00, .part = LV_PART_MAIN}},
     },
     2},
    {"DIALOG",
     {{JZ_LV_STYLE_WIDTH_PCT, {.num = 90}},
      {JZ_LV_STYLE_HEIGHT_AUTO, {}},
      {JZ_LV_STYLE_BG_COLOR, {.color = 0xFFFFFF, .part = LV_PART_MAIN}},
      {JZ_LV_STYLE_PAD_ALL, {.num = 20, .part = LV_PART_MAIN}},
      {JZ_LV_STYLE_PAD_ROW, {.num = 20, .part = LV_PART_MAIN}},
      {JZ_LV_STYLE_BORDER_WIDTH, {.num = 1, .part = LV_PART_MAIN}},
      {JZ_LV_STYLE_BORDER_COLOR, {.color = UI_RESULT_COLOR, .part = LV_PART_MAIN}},
      {JZ_LV_STYLE_RADIUS, {.num = 8, .part = LV_PART_MAIN}},
      {JZ_LV_STYLE_TEXT_COLOR, {.color = UI_FACE_TEXT_COLOR, .part = LV_PART_MAIN}},
      {JZ_LV_STYLE_ALIGN, {.align.align = LV_ALIGN_CENTER, .align.x_ofs = 0, .align.y_ofs = 0}}},
     10},
    {"TABVIEW",
     {{JZ_LV_STYLE_WIDTH_PCT, {.num = 100}},
      {JZ_LV_STYLE_HEIGHT_PCT, {.num = 100}},
      {JZ_LV_STYLE_TEXT_FONT, {.font = &jz_ui_font_16, .part = LV_PART_MAIN}},
      {JZ_LV_STYLE_ALIGN, {.align.align = LV_ALIGN_CENTER, .align.x_ofs = 0, .align.y_ofs = 0}},
      {JZ_LV_STYLE_BG_COLOR, {.color = UI_FACE_PAGE_COLOR, .part = LV_PART_MAIN}},
      {JZ_LV_STYLE_BG_OPA, {.opa = LV_OPA_COVER, .part = LV_PART_MAIN}},
      {JZ_LV_STYLE_TEXT_COLOR, {.color = UI_FACE_TEXT_COLOR, .part = LV_PART_MAIN}},
      {JZ_LV_STYLE_BORDER_WIDTH, {.num = 0, .part = LV_PART_MAIN}},
      {JZ_LV_STYLE_RADIUS, {.num = 0, .part = LV_PART_MAIN}},
      {JZ_LV_STYLE_PAD_ALL, {.num = 0, .part = LV_PART_MAIN}}},
     10},

    {"TEXTAREA",
     {
         {JZ_LV_STYLE_WIDTH_PCT, {.num = 100}},
         {JZ_LV_STYLE_HEIGHT_NUM, {.num = 48}},
         {JZ_LV_STYLE_TEXT_FONT, {.font = &jz_ui_font_16, .part = LV_PART_MAIN}},
         {JZ_LV_STYLE_TEXT_COLOR, {.color = UI_FACE_TEXT_COLOR, .part = LV_PART_MAIN}},
         {JZ_LV_STYLE_PAD_VER, {.num = 12, .part = LV_PART_MAIN}},
         {JZ_LV_STYLE_PAD_HOR, {.num = 12, .part = LV_PART_MAIN}},
         {JZ_LV_STYLE_BG_COLOR, {.color = 0xFFFFFF, .part = LV_PART_MAIN}},
         {JZ_LV_STYLE_BORDER_WIDTH, {.num = 1, .part = LV_PART_MAIN}},
         {JZ_LV_STYLE_BORDER_COLOR, {.color = UI_RESULT_COLOR, .part = LV_PART_MAIN}},
         {JZ_LV_STYLE_RADIUS, {.num = 8, .part = LV_PART_MAIN}},
     },
     10},

    {"DROPDOWN",
     {
         {JZ_LV_STYLE_WIDTH_PCT, {.num = 100}},
         {JZ_LV_STYLE_HEIGHT_NUM, {.num = 48}},
         {JZ_LV_STYLE_TEXT_FONT, {.font = &jz_ui_font_16, .part = LV_PART_MAIN}},
         {JZ_LV_STYLE_TEXT_FONT, {.font = &lv_font_montserrat_14, .part = LV_PART_INDICATOR}},
         {JZ_LV_STYLE_TEXT_COLOR, {.color = UI_FACE_TEXT_COLOR, .part = LV_PART_MAIN}},
         {JZ_LV_STYLE_PAD_VER, {.num = 12, .part = LV_PART_MAIN}},
         {JZ_LV_STYLE_PAD_HOR, {.num = 12, .part = LV_PART_MAIN}},
         {JZ_LV_STYLE_BG_COLOR, {.color = 0xFFFFFF, .part = LV_PART_MAIN}},
         {JZ_LV_STYLE_BORDER_WIDTH, {.num = 1, .part = LV_PART_MAIN}},
         {JZ_LV_STYLE_BORDER_COLOR, {.color = UI_RESULT_COLOR, .part = LV_PART_MAIN}},
         {JZ_LV_STYLE_RADIUS, {.num = 8, .part = LV_PART_MAIN}},
     },
     11},
    {"BTN_CONT",
     {
         {JZ_LV_STYLE_WIDTH_PCT, {.num = 100}},
         {JZ_LV_STYLE_HEIGHT_NUM, {.num = LV_SIZE_CONTENT}},
         {JZ_LV_STYLE_BG_OPA, {.opa = LV_OPA_TRANSP, .part = LV_PART_MAIN}},
         {JZ_LV_STYLE_BORDER_WIDTH, {.num = 0, .part = LV_PART_MAIN}},
         {JZ_LV_STYLE_PAD_ALL, {.num = 0, .part = LV_PART_MAIN}},
         {JZ_LV_STYLE_PAD_TOP, {.num = 4, .part = LV_PART_MAIN}},
         {JZ_LV_STYLE_PAD_GAP, {.num = 12, .part = LV_PART_MAIN}},
     },
     7},
    {"RESULT_CONTENT",
     {
         {JZ_LV_STYLE_WIDTH_PCT, {.num = 100}},
         {JZ_LV_STYLE_HEIGHT_AUTO, {}},
         {JZ_LV_STYLE_BG_COLOR, {.color = 0xFFFFFF, .part = LV_PART_MAIN}},
         {JZ_LV_STYLE_BORDER_WIDTH, {.num = 1, .part = LV_PART_MAIN}},
         {JZ_LV_STYLE_BORDER_COLOR, {.color = UI_RESULT_COLOR, .part = LV_PART_MAIN}},
         {JZ_LV_STYLE_PAD_ALL, {.num = 16, .part = LV_PART_MAIN}},
         {JZ_LV_STYLE_PAD_ROW, {.num = 12, .part = LV_PART_MAIN}},
         {JZ_LV_STYLE_RADIUS, {.num = 8, .part = LV_PART_MAIN}},
     },
     8},
    {"RESULT_CONT",
     {
         {JZ_LV_STYLE_WIDTH_PCT, {.num = 100}},
         {JZ_LV_STYLE_HEIGHT_AUTO, {}},
         {JZ_LV_STYLE_BG_OPA, {.opa = LV_OPA_TRANSP, .part = LV_PART_MAIN}},
         {JZ_LV_STYLE_PAD_ALL, {.num = 0, .part = LV_PART_MAIN}},
         {JZ_LV_STYLE_PAD_ROW, {.num = 12, .part = LV_PART_MAIN}},
         {JZ_LV_STYLE_BORDER_WIDTH, {.num = 0, .part = LV_PART_MAIN}},
     },
     6},
    {"SEARCH_CONT",
     {
         {JZ_LV_STYLE_WIDTH_PCT, {.num = 100}},
         {JZ_LV_STYLE_HEIGHT_AUTO, {}},
         {JZ_LV_STYLE_BG_COLOR, {.color = UI_CONT_COLOR, .part = LV_PART_MAIN}},
         {JZ_LV_STYLE_BG_OPA, {.opa = LV_OPA_COVER, .part = LV_PART_MAIN}},
         {JZ_LV_STYLE_PAD_ALL, {.num = 20, .part = LV_PART_MAIN}},
         {JZ_LV_STYLE_PAD_ROW, {.num = 20, .part = LV_PART_MAIN}},
         {JZ_LV_STYLE_BORDER_WIDTH, {.num = 1, .part = LV_PART_MAIN}},
         {JZ_LV_STYLE_BORDER_COLOR, {.color = UI_RESULT_COLOR, .part = LV_PART_MAIN}},
         {JZ_LV_STYLE_RADIUS, {.num = 8, .part = LV_PART_MAIN}},
     },
     9},

    {"LABEL_FORMAT",
     {
         {JZ_LV_STYLE_TEXT_FONT, {.font = &jz_ui_font_16, .part = LV_PART_MAIN}},
         {JZ_LV_STYLE_TEXT_COLOR, {.color = UI_FACE_TEXT_COLOR, .part = LV_PART_MAIN}},
     },
     2},
    {"FIND_INPUT",
     {
         {JZ_LV_STYLE_WIDTH_PCT, {.num = 100}},
         {JZ_LV_STYLE_HEIGHT_AUTO, {}},
         {JZ_LV_STYLE_FLEX_FLOW, {.flex_flow = LV_FLEX_FLOW_ROW_WRAP}},
         {JZ_LV_STYLE_BG_OPA, {.opa = LV_OPA_TRANSP, .part = LV_PART_MAIN}},
         {JZ_LV_STYLE_BORDER_WIDTH, {.num = 0, .part = LV_PART_MAIN}},
         {JZ_LV_STYLE_PAD_ALL, {.num = 0, .part = LV_PART_MAIN}},
         {JZ_LV_STYLE_PAD_GAP, {.num = 8, .part = LV_PART_MAIN}},
     },
     7},
    {"REG_INPUT",
     {
         {JZ_LV_STYLE_WIDTH_PCT, {.num = 100}},
         {JZ_LV_STYLE_HEIGHT_AUTO, {}},
         {JZ_LV_STYLE_FLEX_FLOW, {.flex_flow = LV_FLEX_FLOW_COLUMN}},
         {JZ_LV_STYLE_BG_OPA, {.opa = LV_OPA_TRANSP, .part = LV_PART_MAIN}},
         {JZ_LV_STYLE_BORDER_WIDTH, {.num = 0, .part = LV_PART_MAIN}},
         {JZ_LV_STYLE_PAD_ALL, {.num = 0, .part = LV_PART_MAIN}},
         {JZ_LV_STYLE_PAD_ROW, {.num = 8, .part = LV_PART_MAIN}},
     },
     7},
    {"INPUT_LABEL",
     {
         {JZ_LV_STYLE_WIDTH_PCT, {.num = 100}},
         {JZ_LV_STYLE_TEXT_FONT, {.font = &jz_ui_font_16, .part = LV_PART_MAIN}},
         {JZ_LV_STYLE_TEXT_COLOR, {.color = UI_FACE_TEXT_COLOR, .part = LV_PART_MAIN}},
         {JZ_LV_STYLE_PAD_TOP, {.num = 0, .part = LV_PART_MAIN}},
     },
     4},
    {"SEARCH_INPUT_CONT",
     {
         {JZ_LV_STYLE_ADD_FLAG, {.flag = LV_OBJ_FLAG_FLEX_IN_NEW_TRACK}},
         {JZ_LV_STYLE_WIDTH_NUM, {.num = 0}},
         {JZ_LV_STYLE_HEIGHT_NUM, {.num = 48}},
         {JZ_LV_STYLE_FLEX_GROW, {.num = 1}},
         {JZ_LV_STYLE_TEXT_FONT, {.font = &jz_ui_font_16, .part = LV_PART_MAIN}},
         {JZ_LV_STYLE_TEXT_COLOR, {.color = UI_FACE_TEXT_COLOR, .part = LV_PART_MAIN}},
         {JZ_LV_STYLE_PAD_VER, {.num = 12, .part = LV_PART_MAIN}},
         {JZ_LV_STYLE_PAD_HOR, {.num = 12, .part = LV_PART_MAIN}},
         {JZ_LV_STYLE_BG_COLOR, {.color = 0xFFFFFF, .part = LV_PART_MAIN}},
         {JZ_LV_STYLE_BORDER_WIDTH, {.num = 1, .part = LV_PART_MAIN}},
         {JZ_LV_STYLE_BORDER_COLOR, {.color = UI_RESULT_COLOR, .part = LV_PART_MAIN}},
         {JZ_LV_STYLE_RADIUS, {.num = 8, .part = LV_PART_MAIN}},
     },
     12},
    {"BTN",
     {
         {JZ_LV_STYLE_WIDTH_NUM, {.num = 80}},
         {JZ_LV_STYLE_HEIGHT_NUM, {.num = 48}},
         {JZ_LV_STYLE_PAD_VER, {.num = 0, .part = LV_PART_MAIN}},
         {JZ_LV_STYLE_PAD_HOR, {.num = 12, .part = LV_PART_MAIN}},
         {JZ_LV_STYLE_BG_COLOR, {.color = 0xFFFFFF, .part = LV_PART_MAIN}},
         {JZ_LV_STYLE_BG_COLOR, {.color = UI_CONT_COLOR, .part = LV_PART_MAIN | LV_STATE_PRESSED}},
         {JZ_LV_STYLE_BG_OPA, {.opa = LV_OPA_COVER, .part = LV_PART_MAIN}},
         {JZ_LV_STYLE_BORDER_WIDTH, {.num = 1, .part = LV_PART_MAIN}},
         {JZ_LV_STYLE_BORDER_COLOR, {.color = UI_RESULT_COLOR, .part = LV_PART_MAIN}},
         {JZ_LV_STYLE_TEXT_COLOR, {.color = UI_FACE_TEXT_COLOR, .part = LV_PART_MAIN}},
         {JZ_LV_STYLE_RADIUS, {.num = 8, .part = LV_PART_MAIN}},
         {JZ_LV_STYLE_SHADOW_WIDTH, {.num = 0, .part = LV_PART_MAIN}},
     },
     12},
    {"BTN_LABEL",
     {{JZ_LV_STYLE_TEXT_FONT, {.font = &jz_ui_font_16, .part = LV_PART_MAIN}},
      {JZ_LV_STYLE_ALIGN, {.align.align = LV_ALIGN_CENTER, .align.x_ofs = 0, .align.y_ofs = 0}}},
     2},
    {"RES_CONT",
     {{JZ_LV_STYLE_FLEX_FLOW, {.flex_flow = LV_FLEX_FLOW_COLUMN}},
      {JZ_LV_STYLE_WIDTH_PCT, {.num = 100}},
      {JZ_LV_STYLE_HEIGHT_AUTO, {}},
      {JZ_LV_STYLE_BG_COLOR, {.color = UI_CONT_COLOR, .part = LV_PART_MAIN}},
      {JZ_LV_STYLE_BG_OPA, {.opa = LV_OPA_COVER, .part = LV_PART_MAIN}},
      {JZ_LV_STYLE_PAD_ALL, {.num = 20, .part = LV_PART_MAIN}},
      {JZ_LV_STYLE_PAD_ROW, {.num = 20, .part = LV_PART_MAIN}},
      {JZ_LV_STYLE_BORDER_WIDTH, {.num = 1, .part = LV_PART_MAIN}},
      {JZ_LV_STYLE_BORDER_COLOR, {.color = UI_RESULT_COLOR, .part = LV_PART_MAIN}},
      {JZ_LV_STYLE_RADIUS, {.num = 8, .part = LV_PART_MAIN}}},
     10}};

typedef enum {
    FACE_DETECT_SUCCESS,
    FACE_DETECT_FAILED,
    FACE_DETECT_IN_PROGRESS
} face_detect_result_t;

static void test_id_persistence(char *name, int group, uint16_t *feature);
static void create_face_detect_ui(void);
static void clean_face_detect_ui(void);
static lv_obj_t *create_register_fail_dialog(void);
static void set_face_primary_button(lv_obj_t *button);
static void set_face_danger_button(lv_obj_t *button);
static void face_reg_popup_delete_cb(lv_event_t *e);
static lv_obj_t *create_face_reg_popup(const char *title, const jz_popup_item_t *items,
                                     uint32_t item_count, bool destructive);

extern lv_font_t jz_ui_font_16;
extern lv_font_t jz_ui_font_20;

static lv_obj_t *countdown_label = NULL;     // Countdown

#define COUNTDOWN_SECONDS 3
#define FACE_REG_TIME_OUT 120
static unsigned int countdown_seconds = COUNTDOWN_SECONDS;   // Countdown
static unsigned int face_reg_time_out = FACE_REG_TIME_OUT; // Face recognition timeout
static lv_timer_t *face_reg_timer = NULL;
static lv_timer_t *face_reg_three = NULL;
static lv_obj_t *prompt_label = NULL;  // Hint label
static lv_obj_t *face_frame = NULL;    // Centre box
static lv_obj_t *prompt_label0 = NULL; // Hint label

static lv_obj_t *kb = NULL;
static lv_obj_t *face_reg_popup_mask = NULL;

typedef struct {
    char name[50];
    int group_id;
    uint16_t feature[IM_FEATURE_DIM];
} face_data_t;
static face_data_t face_data; // Face data

typedef struct {
    lv_obj_t *dialog;
    lv_obj_t *result_content;
    lv_obj_t *name_input;
    lv_obj_t *group_dropdown;
    uint32_t feature_id;
} modify_data_t; // Modification data

void kill_face_reg_timer(void)
{
    if (face_reg_timer) {
        lv_timer_del(face_reg_timer);
        face_reg_timer = NULL;
    }
    if (face_reg_three) {
        lv_timer_del(face_reg_three);
        face_reg_three = NULL;
    }
    clean_face_detect_ui();
    if (face_reg_popup_mask) {
        lv_obj_del(face_reg_popup_mask);
    }
}

// Reserved
#if 0
/**************** Keyboard operations *****************/
static void obj_hide(lv_obj_t *obj)
{
    if (obj && lv_obj_is_valid(obj)) {
        lv_obj_add_flag(obj, LV_OBJ_FLAG_HIDDEN);
    }
}

// Delete the keyboard
static void ta_event_cb(lv_event_t *e);
static void delete_kb(void)
{
   // Step 1: unlink the IME from the keyboard (important, must be done first)
   if (ime_pinyin && lv_obj_is_valid(ime_pinyin)) {
       lv_ime_pinyin_set_keyboard(ime_pinyin, kb); // unlink the keyboard from the IME
   }

   // Step 2: unlink the keyboard from the text area
   if (kb && lv_obj_is_valid(kb)) {
       lv_keyboard_set_textarea(kb, NULL); // unlink the text area from the keyboard
   }

   // Step 3: remove the event callbacks (avoid events firing during destruction)
   if (ime_pinyin && lv_obj_is_valid(ime_pinyin)) {
       //lv_obj_remove_all_event_cbs(ime_pinyin); // remove all IME callbacks
       lv_obj_remove_event_cb(ime_pinyin, ta_event_cb); // remove the IME callback
   }

   if (kb && lv_obj_is_valid(kb)) {
       //lv_obj_remove_all_event_cbs(kb); // remove all keyboard callbacks
       lv_obj_remove_event_cb(kb, ta_event_cb); // remove the keyboard callback
   }

    if (kb) {
        obj_hide(kb);
        //lv_obj_del(kb);
        //kb = NULL;
    }
    if (ime_pinyin) {
        obj_hide(ime_pinyin);
        //lv_obj_del(ime_pinyin);
        //ime_pinyin = NULL;
    }
}
#endif

static void delete_kb(void)
{
    /* Shared teardown: the keyboard owns the pinyin IME binding. */
    jz_lv_keyboard_destroy(kb);
    kb = NULL;
}

// Keyboard closed callback
static void kb_event_cb(lv_event_t *e)
{
    lv_event_code_t code = lv_event_get_code(e);

    if (code == LV_EVENT_READY || code == LV_EVENT_CANCEL) {
        delete_kb();
    }
}

// Create the virtual keyboard
static void ta_event_cb(lv_event_t *e)
{
    lv_obj_t *ta = lv_event_get_target(e);

    /* The page owns the keyboard: if it was destroyed with the keyboard open the
     * handle goes stale, so drop it instead of reusing a deleted object. */
    if (kb != NULL && !lv_obj_is_valid(kb)) {
        kb = NULL;
    }

    if (kb == NULL) {
        /* Shared keyboard: the pinyin IME, its candidate panel, the CJK font, the
         * product dictionary and the one product-wide keyboard size live in
         * common/ui. */
        kb = jz_lv_keyboard_create(ta);
        if (kb == NULL) {
            IM_LOGE("create keyboard failed");
            return;
        }
        lv_obj_add_event_cb(kb, kb_event_cb, LV_EVENT_ALL, NULL);
    } else if (kb) {
        lv_keyboard_set_textarea(kb, ta);
    }
}

/**************** Face registration dialog operations *****************/

// Clean up the face recognition UI
static void clean_face_detect_ui(void)
{
    if (prompt_label) {
        lv_obj_del(prompt_label);
        prompt_label = NULL;
    }
    if (prompt_label0) {
        lv_obj_del(prompt_label0);
        prompt_label0 = NULL;
    }
    if (face_frame) {
        lv_obj_del(face_frame);
        face_frame = NULL;
    }
    if (countdown_label) {
        lv_obj_del(countdown_label);
        countdown_label = NULL;
    }
}

// Confirm
static void confirm_event_handler(lv_event_t *e)
{
    LV_UNUSED(e);
    clean_face_detect_ui();
    if (face_reg_popup_mask) {
        lv_obj_del(face_reg_popup_mask);
    }
    test_id_persistence(face_data.name, face_data.group_id, face_data.feature);
    im_face_reg_camera_cancel();
    im_face_app_set_mode(IM_FACE_REC_MODE);
}

// Cancel (dialog reused)
static void cancel_event_handler(lv_event_t *e)
{
    LV_UNUSED(e);
    delete_kb();
    clean_face_detect_ui();
    im_face_reg_camera_cancel();
    im_face_app_set_mode(IM_FACE_REC_MODE);
}

// Retry
static void retry_event_handler(lv_event_t *e)
{
    LV_UNUSED(e);
    clean_face_detect_ui();
    if (face_reg_popup_mask) {
        lv_obj_del(face_reg_popup_mask);
    }

    im_face_reg_camera_begin();
    // Create the face detection UI
    create_face_detect_ui();
}

// Create the registration success dialog
static lv_obj_t *create_register_success_dialog(void)
{
    jz_popup_item_t success_popup_items_local[] = {
        JZ_POPUP_BUTTON(NULL, UI_FACE_BUTTON_CANCEL, cancel_event_handler, NULL),
        JZ_POPUP_BUTTON_ASYNC(NULL, UI_FACE_BUTTON_OK, confirm_event_handler, NULL),
    };

    return create_face_reg_popup(UI_FACE_REG_PROMPT_SUCCESS, success_popup_items_local,
                                 JZ_LV_ARRAY_SIZE(success_popup_items_local), false);
}

// Create the registration failure dialog
static lv_obj_t *create_register_fail_dialog(void)
{
    jz_popup_item_t fail_popup_items_local[] = {
        JZ_POPUP_BUTTON(NULL, UI_FACE_BUTTON_CANCEL, cancel_event_handler, NULL),
        JZ_POPUP_BUTTON_ASYNC(NULL, UI_FACE_REG_BTN_RETRY, retry_event_handler, NULL),
    };

    return create_face_reg_popup(UI_FACE_REG_PROMPT_FAILED, fail_popup_items_local,
                                 JZ_LV_ARRAY_SIZE(fail_popup_items_local), false);
}

/* Duplicate registration dialog: shows "name + this face already exists" */
void ui_face_show_reg_registed_dialog(const char *name)
{
    jz_popup_item_t fail_popup_items_local[] = {
        JZ_POPUP_BUTTON(NULL, UI_FACE_BUTTON_CANCEL, cancel_event_handler, NULL),
        JZ_POPUP_BUTTON_ASYNC(NULL, UI_FACE_REG_BTN_RETRY, retry_event_handler, NULL),
    };

    char title[64] = {0};
    if (name && name[0]) {
        snprintf(title, sizeof(title), "%s:%s", UI_FACE_BATCH_REG_ERR_REGISTED, name);
    } else {
        snprintf(title, sizeof(title), "%s:", UI_FACE_BATCH_REG_ERR_REGISTED);
    }

    create_face_reg_popup(title, fail_popup_items_local,
                          JZ_LV_ARRAY_SIZE(fail_popup_items_local), false);
}

// Callback handling once face recognition completes
static void face_detect_complete(face_detect_result_t result)
{
    if (!prompt_label)
        return;
    switch (result) {
    case FACE_DETECT_SUCCESS:
        // recognised: show the text in green
        lv_label_set_text(prompt_label, UI_FACE_REG_PROMPT_SUCCESS);
        lv_obj_set_style_text_color(prompt_label, lv_color_hex(0x00FF00), 0);
        os_msleep(1000);
        create_register_success_dialog();
        break;

    case FACE_DETECT_FAILED:
        // not recognised: show the text in red
        lv_label_set_text(prompt_label, UI_FACE_REG_PROMPT_FAILED);
        lv_obj_set_style_text_color(prompt_label, lv_color_hex(0xFF0000), 0);
        os_msleep(1000);
        create_register_fail_dialog();
        break;

    default:
        break;
    }
}

// Timer callback: run face recognition
void face_reg_success_cb(im_face_message_t face_msg)
{
    lv_timer_del(face_reg_timer);
    face_reg_timer = NULL;
    memcpy(face_data.feature, face_msg.feat, sizeof(face_msg.feat));
    face_detect_complete(FACE_DETECT_SUCCESS);
}

static void process_face_timer_cb(lv_timer_t *timer)
{
    face_reg_time_out--;

    if (face_reg_time_out == 0) {
        lv_timer_del(timer);
        face_reg_timer = NULL;
        im_face_app_set_mode(IM_FACE_IDLE_MODE);
        face_detect_complete(FACE_DETECT_FAILED);
    }
}

// Countdown timer callback
static void countdown_cb(lv_timer_t *timer)
{
    countdown_seconds--;

    if (countdown_seconds + 1 > 0) {
        // Update the countdown label
        char text[10];
        sprintf(text, "%d", countdown_seconds);
        lv_label_set_text(countdown_label, text);
    } else {
        // Countdown finished, hide the countdown label
        lv_obj_del(countdown_label);
        countdown_label = NULL;
        lv_timer_del(timer);
        face_reg_three = NULL;
        lv_label_set_text(prompt_label, UI_FACE_REG_PROMPT_DOING);
        face_reg_time_out = FACE_REG_TIME_OUT;
        face_reg_timer = lv_timer_create(process_face_timer_cb, 1000, NULL);
        IM_LOGI("start face reg timer, time out:%d seconds\n", FACE_REG_TIME_OUT);
        im_face_app_set_mode(IM_FACE_CAMERA_REG_MODE);
    }
}

// Create the face detection UI
static void create_face_detect_ui(void)
{
    // Create the centre box
    face_frame = lv_obj_create(lv_scr_act());
    lv_obj_set_style_border_color(face_frame, lv_color_hex(0xFFFFFF), 0); // white border
    jz_lv_apply_style_by_name(face_frame, "FACE_FRAME", ui_setting_face_reg_style_d, JZ_LV_ARRAY_SIZE(ui_setting_face_reg_style_d));

    // Create the countdown label (in the middle of the screen)
    countdown_label = lv_label_create(lv_scr_act());
    lv_label_set_text(countdown_label, "3");
    jz_lv_apply_style_by_name(countdown_label, "COUNTDOWN_LABEL", ui_setting_face_reg_style_d, JZ_LV_ARRAY_SIZE(ui_setting_face_reg_style_d));

    // Create the hint label
    prompt_label0 = lv_label_create(lv_scr_act());
    lv_label_set_text(prompt_label0, UI_FACE_REG_PROMPT);
    lv_obj_align_to(prompt_label0, face_frame, LV_ALIGN_OUT_BOTTOM_MID, -40, 0);
    jz_lv_apply_style_by_name(prompt_label0, "PROMPT_LABEL", ui_setting_face_reg_style_d, JZ_LV_ARRAY_SIZE(ui_setting_face_reg_style_d));

    // Create the hint label
    prompt_label = lv_label_create(lv_scr_act());
    lv_label_set_text(prompt_label, "");
    lv_obj_align_to(prompt_label, face_frame, LV_ALIGN_OUT_TOP_MID, -40, -5);
    jz_lv_apply_style_by_name(prompt_label, "PROMPT_LABEL", ui_setting_face_reg_style_d, JZ_LV_ARRAY_SIZE(ui_setting_face_reg_style_d));

    // Start the countdown timer, fires once per second
    countdown_seconds = COUNTDOWN_SECONDS;
    face_reg_three = lv_timer_create(countdown_cb, 1000, NULL);
}

/**************** Main page event callbacks *****************/
// Store face features
static void test_id_persistence(char *name, int group, uint16_t *feature)
{
    im_feature_data saved = {0};
    im_feature_data duplicate = {0};
    int ret = im_face_reg_commit_feature(name, group, feature, &saved, &duplicate);
    if (ret < 0) {
        IM_LOGE("commit feature failed, ret:%d name:%s\n", ret, name ? name : "null");
    }
}

// Search by ID
static bool ui_face_reg_id_search(int id, im_feature_data *out)
{
    if (!out || im_face_feat_db_find_by_id(id, out) < 0 || !out->header.valid) {
        if (out) {
            memset(out, 0, sizeof(*out));
        }
        return false;
    }

    return true;
}

// Search by name
static im_feature_data ui_face_reg_name_search(const char *name)
{
    im_feature_data result = {0};
    if (im_face_feat_db_find_by_name(name, &result) < 0 || !result.header.valid) {
        result.header.id = 0;
    }
    return result;
}

// Update the result display
static void update_result_display(lv_obj_t *result_content, im_feature_data *info)
{
    printf("update_result_display\n");
    // Clear the current content of the container
    if (result_content)
        lv_obj_clean(result_content);
    if (info == NULL) {
        return;
    }
    if (info->header.id <= 0) {
        lv_obj_t *not_found = lv_label_create(result_content);
        lv_label_set_text(not_found, UI_FACE_RESULT_NOT_FOUND);
        lv_obj_set_style_text_font(not_found, &jz_ui_font_16, 0);
        return;
    }

    // Show the ID
    lv_obj_t *id_label = lv_label_create(result_content);
    lv_obj_set_width(id_label, lv_pct(100));
    char id_text[20];
    sprintf(id_text, "%s %ld", UI_FACE_SEARCH_ID, info->header.id);
    lv_label_set_text(id_label, id_text);
    jz_lv_apply_style_by_name(id_label, "BTN_LABEL", ui_setting_face_reg_style_d, JZ_LV_ARRAY_SIZE(ui_setting_face_reg_style_d));

    // Show the name
    lv_obj_t *name_label = lv_label_create(result_content);
    lv_obj_set_width(name_label, lv_pct(100));
    char name_text[60];
    sprintf(name_text, "%s %s", UI_FACE_REG_NAME, info->header.name);
    lv_label_set_text(name_label, name_text);
    jz_lv_apply_style_by_name(name_label, "BTN_LABEL", ui_setting_face_reg_style_d, JZ_LV_ARRAY_SIZE(ui_setting_face_reg_style_d));

    // Show the group
    lv_obj_t *group_label = lv_label_create(result_content);
    lv_obj_set_width(group_label, lv_pct(100));
    char group_text[30];
    sprintf(group_text, "%s %s", UI_FACE_REG_GROUP, info->header.group_id ? UI_FACE_REG_BLACK : UI_FACE_REG_WHITE);
    lv_label_set_text(group_label, group_text);
    jz_lv_apply_style_by_name(group_label, "BTN_LABEL", ui_setting_face_reg_style_d, JZ_LV_ARRAY_SIZE(ui_setting_face_reg_style_d));
}

// Registration confirm button callback
static void confirm_btn_click_cb(lv_event_t *e)
{
    // Read the text area content
    lv_obj_t *textarea = lv_event_get_user_data(e); // the text area is passed through user data
    const char *input_name = lv_textarea_get_text(textarea);

    // Validate the input (non-empty)
    if (strlen(input_name) == 0) {
        lv_textarea_set_placeholder_text(textarea, UI_FACE_REG_NAME_EMPTY_HINT);
        return;
    }

    lv_obj_t *name_row = lv_obj_get_parent(textarea); // name input row container
    lv_obj_t *reg_cont = lv_obj_get_parent(name_row); // registration page root container
    lv_obj_t *group_row = lv_obj_get_child(reg_cont, 2); // group input row (3rd child: title 0 -> name 1 -> group 2)
    lv_obj_t *group_dropdown = lv_obj_get_child(group_row, 1); // group dropdown (label 0 -> dropdown 1)
    uint32_t selected_group = 0;
    selected_group = lv_dropdown_get_selected(group_dropdown);
    face_data.group_id = selected_group;
    strncpy(face_data.name, input_name, IM_MAX_NAME_LENGTH - 1);
    // Clear the name input (ready for the next registration)
    lv_textarea_set_text(textarea, "");

    if (im_face_reg_camera_begin() < 0) {
        IM_LOGW("live registration busy\n");
        return;
    }

    lv_obj_t *reg_tab = lv_obj_get_parent(reg_cont);
    lv_obj_t *tabview = lv_obj_get_parent(lv_obj_get_parent(reg_tab));
    lv_obj_t *reg_page = lv_obj_get_parent(tabview);

    delete_kb();
    /* Live capture replaces the whole registration page, including its header. */
    lv_obj_del(reg_page);

    // Create the face detection UI
    create_face_detect_ui();
}

// Search-by-name button callback
static void search_btn_click_cb(lv_event_t *e)
{
    // 1. Get the user data (search input)
    lv_obj_t *search_input = lv_event_get_user_data(e);
    const char *name = lv_textarea_get_text(search_input);

    // 2. Check the input
    if (name == NULL || strlen(name) == 0) {
        return;
    }

    // 4. Locate the result container and update it
    lv_obj_t *search_row = lv_obj_get_parent(search_input);      // search input row container
    lv_obj_t *search_cont = lv_obj_get_parent(search_row);       // search page root container
    lv_obj_t *result_cont = lv_obj_get_child(search_cont, 2);    // 3rd child: result title + content
    lv_obj_t *result_content = lv_obj_get_child(result_cont, 1); // result content container (2nd child)

    im_feature_data result = ui_face_reg_name_search(name);
    // Search and update the result
    update_result_display(result_content, &result);

    delete_kb();
}

// Search-by-ID button callback
static void id_search_btn_click_cb(lv_event_t *e)
{
    // Get the ID input and its content
    lv_obj_t *id_input = lv_event_get_user_data(e);
    const char *id_str = lv_textarea_get_text(id_input);

    // 4. Locate the result container and update it
    lv_obj_t *search_row = lv_obj_get_parent(id_input);          // search input row container
    lv_obj_t *search_cont = lv_obj_get_parent(search_row);       // search page root container
    lv_obj_t *result_cont = lv_obj_get_child(search_cont, 2);    // 3rd child: result title + content
    lv_obj_t *result_content = lv_obj_get_child(result_cont, 1); // result content container (2nd child)

    // Validate the input
    if (id_str == NULL || strlen(id_str) == 0) {
        update_result_display(result_content, NULL); // call the existing result update function
        return;
    }

    // Convert the ID string to an integer
    int target_id = atoi(id_str);
    if (target_id <= 0) { // IDs are positive auto-increment values, reject 0 and negatives
        return;
    }

    im_feature_data result = {0};
    ui_face_reg_id_search(target_id, &result);
    // Search and update the result
    update_result_display(result_content, &result);

    delete_kb();
}

// Modify dialog confirm button callback
static void modify_confirm_cb(lv_event_t *e)
{
    modify_data_t *modify_data = lv_event_get_user_data(e);
    if (!modify_data)
        return;
    // Read the name input
    const char *new_name = lv_textarea_get_text(modify_data->name_input);

    // Get the selected dropdown index (0: whitelist, 1: blacklist)
    uint32_t group_index = lv_dropdown_get_selected(modify_data->group_dropdown);
    im_feature_data updated = {0};

    im_face_feat_db_update_header(modify_data->feature_id, new_name, group_index);
    ui_face_reg_id_search(modify_data->feature_id, &updated);

    delete_kb();
    lv_obj_del(modify_data->dialog);
    update_result_display(modify_data->result_content, &updated);
    lv_mem_free(modify_data);
}

// Modify dialog cancel button callback
static void modify_cancel_cb(lv_event_t *e)
{
    modify_data_t *modify_data = lv_event_get_user_data(e);
    delete_kb();
    if (modify_data) {
        lv_obj_del(modify_data->dialog); // close the dialog
        lv_mem_free(modify_data);        // free the memory
    }
}

// Modify button callback: create the modify dialog
static void modify_btn_click_cb(lv_event_t *e)
{
    // 1. Get the result container and the currently shown ID
    lv_obj_t *result_content = lv_event_get_user_data(e);
    lv_obj_t *id_label = lv_obj_get_child(result_content, 0); // ID label (1st child of the result container)
    if (id_label == NULL)
        return;
    // 2. Parse the ID and look up the record
    const char *id_text = lv_label_get_text(id_label);
    int id;
    if (sscanf(id_text, "ID: %d", &id) != 1)
        return; // parse the ID from the label text

    im_feature_data result = {0};
    if (!ui_face_reg_id_search(id, &result)) {
        return;
    }

    // 3. Create the modify dialog
    lv_obj_t *dialog = lv_obj_create(lv_scr_act());
    lv_obj_set_flex_flow(dialog, LV_FLEX_FLOW_COLUMN);
    jz_lv_apply_style_by_name(dialog, "DIALOG", ui_setting_face_reg_style_d, JZ_LV_ARRAY_SIZE(ui_setting_face_reg_style_d));
    lv_obj_set_style_max_width(dialog, 360, LV_PART_MAIN);
    /* The keyboard covers the lower part of the screen, so park this dialog below
     * the status bar; its dropdown list then opens clear of the keyboard too. */
    lv_obj_align(dialog, LV_ALIGN_TOP_MID, 0, UI_STATUS_BAR_HEIGHT + 10);

    // 4. Dialog title
    lv_obj_t *title = lv_label_create(dialog);
    lv_label_set_text(title, UI_FACE_MODIFY_POPUP_TITLE);
    lv_obj_set_style_text_font(title, &jz_ui_font_16, 0);
    jz_lv_apply_style_by_name(title, "LABEL_FORMAT", ui_setting_face_reg_style_d, JZ_LV_ARRAY_SIZE(ui_setting_face_reg_style_d));

    // 5. Name input row (label + text area)
    lv_obj_t *name_row = lv_obj_create(dialog);
    lv_obj_set_flex_flow(name_row, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(name_row, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_column(name_row, 10, 0);        // spacing between label and text area
    lv_obj_clear_flag(name_row, LV_OBJ_FLAG_SCROLLABLE); // disable scrolling
    jz_lv_apply_style_by_name(name_row, "REG_INPUT", ui_setting_face_reg_style_d, JZ_LV_ARRAY_SIZE(ui_setting_face_reg_style_d));

    // Name label
    lv_obj_t *name_label = lv_label_create(name_row);
    lv_label_set_text(name_label, UI_FACE_REG_NAME);
    jz_lv_apply_style_by_name(name_label, "INPUT_LABEL", ui_setting_face_reg_style_d, JZ_LV_ARRAY_SIZE(ui_setting_face_reg_style_d));

    // Name input (shows the current name by default)
    lv_obj_t *name_input = lv_textarea_create(name_row);
    lv_textarea_set_text(name_input, result.header.name);
    jz_lv_apply_style_by_name(name_input, "TEXTAREA", ui_setting_face_reg_style_d, JZ_LV_ARRAY_SIZE(ui_setting_face_reg_style_d));
    lv_obj_add_event_cb(name_input, ta_event_cb, LV_EVENT_CLICKED, NULL);

    // 6. Group input row (label + dropdown)
    lv_obj_t *group_row = lv_obj_create(dialog);
    lv_obj_set_flex_flow(group_row, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(group_row, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_border_width(group_row, 0, 0);
    lv_obj_set_style_pad_column(group_row, 10, 0);        // spacing between label and dropdown
    lv_obj_clear_flag(group_row, LV_OBJ_FLAG_SCROLLABLE); // disable scrolling
    jz_lv_apply_style_by_name(group_row, "REG_INPUT", ui_setting_face_reg_style_d, JZ_LV_ARRAY_SIZE(ui_setting_face_reg_style_d));

    // Group label
    lv_obj_t *group_label = lv_label_create(group_row);
    lv_label_set_text(group_label, UI_FACE_REG_GROUP);
    jz_lv_apply_style_by_name(group_label, "INPUT_LABEL", ui_setting_face_reg_style_d, JZ_LV_ARRAY_SIZE(ui_setting_face_reg_style_d));

    /* Create the dropdown */
    lv_obj_t *dropdown = lv_dropdown_create(group_row);
    jz_lv_apply_style_by_name(dropdown, "DROPDOWN", ui_setting_face_reg_style_d, JZ_LV_ARRAY_SIZE(ui_setting_face_reg_style_d));
    lv_obj_t *dropdown_list = lv_dropdown_get_list(dropdown);
    lv_obj_set_style_text_font(dropdown_list, &jz_ui_font_16, LV_PART_MAIN);
    /* Set the dropdown options */
    const char *options = UI_FACE_REG_GROUP_DROPDOWN_HINT;
    lv_dropdown_set_options(dropdown, options);
    // Select the current group by default
    lv_dropdown_set_selected(dropdown, result.header.group_id ? 1 : 0);
    lv_obj_set_style_text_font(dropdown, &jz_ui_font_16, 0);

    // 7. Button container (confirm and cancel buttons)
    lv_obj_t *btn_container = lv_obj_create(dialog);
    lv_obj_set_flex_flow(btn_container, LV_FLEX_FLOW_ROW);
    jz_lv_apply_style_by_name(btn_container, "BTN_CONT", ui_setting_face_reg_style_d, JZ_LV_ARRAY_SIZE(ui_setting_face_reg_style_d));

    // Confirm button
    lv_obj_t *confirm_btn = lv_btn_create(btn_container);
    jz_lv_apply_style_by_name(confirm_btn, "BTN", ui_setting_face_reg_style_d, JZ_LV_ARRAY_SIZE(ui_setting_face_reg_style_d));
    lv_obj_set_width(confirm_btn, 0);
    lv_obj_set_flex_grow(confirm_btn, 1);
    set_face_primary_button(confirm_btn);

    lv_obj_t *confirm_label = lv_label_create(confirm_btn);
    lv_label_set_text(confirm_label, UI_FACE_SEARCH_BTN_MODIFY);
    jz_lv_apply_style_by_name(confirm_label, "BTN_LABEL", ui_setting_face_reg_style_d, JZ_LV_ARRAY_SIZE(ui_setting_face_reg_style_d));

    // Cancel button
    lv_obj_t *cancel_btn = lv_btn_create(btn_container);
    jz_lv_apply_style_by_name(cancel_btn, "BTN", ui_setting_face_reg_style_d, JZ_LV_ARRAY_SIZE(ui_setting_face_reg_style_d));
    lv_obj_set_width(cancel_btn, 0);
    lv_obj_set_flex_grow(cancel_btn, 1);

    lv_obj_t *cancel_label = lv_label_create(cancel_btn);
    lv_label_set_text(cancel_label, UI_FACE_SEARCH_BTN_CANCEL);
    jz_lv_apply_style_by_name(cancel_label, "BTN_LABEL", ui_setting_face_reg_style_d, JZ_LV_ARRAY_SIZE(ui_setting_face_reg_style_d));

    modify_data_t *modify_data = lv_mem_alloc(sizeof(modify_data_t));
    modify_data->dialog = dialog;
    modify_data->result_content = result_content;
    modify_data->name_input = name_input;
    modify_data->group_dropdown = dropdown;
    modify_data->feature_id = result.header.id;

    // Bind the confirm button callback
    lv_obj_add_event_cb(confirm_btn, modify_confirm_cb, LV_EVENT_CLICKED, modify_data);

    // Bind the cancel button callback
    lv_obj_add_event_cb(cancel_btn, modify_cancel_cb, LV_EVENT_CLICKED, modify_data);
}

// Delete confirm callback
// Temporary hack, to be reworked
static int del_id;

static void delete_confirm_cb(lv_event_t *e)
{
    jz_popup_btn_ext_t *button = lv_event_get_user_data(e);
    lv_obj_t *result_content = button->user_data;
    int ret = im_face_feat_db_delete(del_id);

    if (ret != 0) {
        lv_obj_t *dialog = lv_obj_get_parent(lv_obj_get_parent(lv_event_get_target(e)));
        lv_label_set_text(lv_obj_get_child(dialog, 0), UI_FACE_DELETE_FAILED);
        IM_LOGE("delete face failed id=%d ret=%d\n", del_id, ret);
        return;
    }

    /* Clear the query fields and result only after the stored record is deleted. */
    lv_obj_t *search_cont = lv_obj_get_parent(lv_obj_get_parent(result_content));
    lv_obj_t *search_tab = lv_obj_get_parent(search_cont);
    lv_obj_t *name_row = lv_obj_get_child(search_cont, 0);
    lv_obj_t *id_row = lv_obj_get_child(search_cont, 1);
    delete_kb();
    lv_textarea_set_text(lv_obj_get_child(name_row, 1), "");
    lv_textarea_set_text(lv_obj_get_child(id_row, 1), "");
    update_result_display(result_content, NULL);

    if (face_reg_popup_mask) {
        lv_obj_del(face_reg_popup_mask);
    }

    /* The page owns the toast; LVGL cancels delayed deletion if the page closes first. */
    lv_obj_t *toast = lv_label_create(search_tab);
    lv_label_set_text_static(toast, UI_FACE_DELETE_SUCCESS);
    lv_obj_add_flag(toast, LV_OBJ_FLAG_FLOATING);
    lv_obj_set_style_text_font(toast, &jz_ui_font_16, 0);
    lv_obj_set_style_text_color(toast, lv_color_white(), 0);
    lv_obj_set_style_bg_color(toast, lv_color_hex(UI_FACE_TEXT_COLOR), 0);
    lv_obj_set_style_bg_opa(toast, LV_OPA_COVER, 0);
    lv_obj_set_style_pad_all(toast, 12, 0);
    lv_obj_set_style_radius(toast, 8, 0);
    lv_obj_align(toast, LV_ALIGN_BOTTOM_MID, 0, -20);
    lv_obj_del_delayed(toast, 2000);

    printf("删除ID:%d\n", del_id);
}

// Delete cancel callback
static void delete_cancel_cb(lv_event_t *e)
{
    LV_UNUSED(e);
    delete_kb();
    clean_face_detect_ui();
}

// Delete button callback: create the delete confirmation dialog
static void delete_btn_click_cb(lv_event_t *e)
{
    // 1. Get the result container and the currently shown ID
    lv_obj_t *result_content = lv_event_get_user_data(e);
    lv_obj_t *id_label = lv_obj_get_child(result_content, 0); // ID label
    if (id_label == NULL)
        return;

    // 2. Parse the ID
    const char *id_text = lv_label_get_text(id_label);
    if (sscanf(id_text, "ID: %d", &del_id) != 1)
        return;
    IM_LOGI("delete_btn_click_cb id:%d \n", del_id);
    jz_popup_item_t delete_popup_items_local[] = {
        JZ_POPUP_BUTTON(NULL, UI_FACE_BUTTON_CANCEL, delete_cancel_cb, NULL),
        JZ_POPUP_BUTTON_ASYNC(NULL, UI_FACE_BUTTON_OK, delete_confirm_cb, result_content),
    };

    create_face_reg_popup(UI_FACE_DELETE_POPUP_TITLE, delete_popup_items_local,
                          JZ_LV_ARRAY_SIZE(delete_popup_items_local), true);
}

// Clear face database confirm callback
static void clear_confirm_cb(lv_event_t *e)
{
    LV_UNUSED(e);
    if (face_reg_popup_mask) {
        lv_obj_del(face_reg_popup_mask);
    }

    /* Call the clear-face-database function */
    int ret = im_face_feat_db_clear_all();
    if (ret != 0) {
        IM_LOGE("[CLEAR] Failed to clear face database\n");
        return;
    }

    /* Update the result display */
    ui_face_batch_reg_update_result_text(UI_FACE_BATCH_REG_CLEAR_SUCCESS);
}

// Clear button callback
void batch_clear_face_db_btn_click_cb(lv_event_t *e)
{
    LV_UNUSED(e);

    /* Batch registration is running, clearing is not allowed */
    if (ui_face_batch_reg_is_running()) {
        IM_LOGI("[CLEAR] Batch registration in progress, cannot clear database\n");
        return;
    }

    jz_popup_item_t clear_popup_items_local[] = {
        JZ_POPUP_BUTTON(NULL, UI_FACE_BUTTON_CANCEL, NULL, NULL),
        JZ_POPUP_BUTTON_ASYNC(NULL, UI_FACE_BUTTON_OK, clear_confirm_cb, NULL),
    };

    create_face_reg_popup(UI_FACE_CLEAR_POPUP_TITLE, clear_popup_items_local,
                          JZ_LV_ARRAY_SIZE(clear_popup_items_local), true);
}

/** Return to face preview after closing the registration page and its keyboard. */
static void face_reg_back_cb(lv_event_t *e)
{
    /* Batch registration is running, exit is blocked */
    if (ui_face_batch_reg_is_running()) {
        IM_LOGI("[REG] Batch registration in progress, cannot exit\n");
        return;
    }

    lv_obj_t *cont = lv_event_get_user_data(e);
    delete_kb();
    lv_obj_del(cont);

    im_face_reg_camera_cancel();
    im_face_app_set_mode(IM_FACE_REC_MODE);
}

/* ==================== Local appearance helpers ==================== */

/* Primary actions share the company blue and retain a visible pressed state. */
static void set_face_primary_button(lv_obj_t *button)
{
    lv_obj_set_style_bg_color(button, lv_color_hex(UI_FACE_BLUE), LV_PART_MAIN);
    lv_obj_set_style_bg_color(button, lv_color_hex(UI_FACE_BLUE_PRESSED), LV_PART_MAIN | LV_STATE_PRESSED);
    lv_obj_set_style_border_color(button, lv_color_hex(UI_FACE_BLUE), LV_PART_MAIN);
    lv_obj_set_style_text_color(button, lv_color_white(), LV_PART_MAIN);
}

/* An outlined warning color identifies actions that open a confirmation dialog. */
static void set_face_danger_button(lv_obj_t *button)
{
    lv_obj_set_style_bg_color(button, lv_color_hex(UI_FACE_DANGER_TINT), LV_PART_MAIN);
    lv_obj_set_style_bg_color(button, lv_color_hex(UI_FACE_DANGER_TINT), LV_PART_MAIN | LV_STATE_PRESSED);
    lv_obj_set_style_border_color(button, lv_color_hex(UI_FACE_DANGER_COLOR), LV_PART_MAIN);
    lv_obj_set_style_text_color(button, lv_color_hex(UI_FACE_DANGER_COLOR), LV_PART_MAIN);
}

/** Clear the application-owned modal reference when the popup tree is deleted. */
static void face_reg_popup_delete_cb(lv_event_t *e)
{
    LV_UNUSED(e);
    face_reg_popup_mask = NULL;
}

/**
 * Create a modal using the shared popup controls and application-owned colors.
 * @param title Dialog title copied by the shared popup.
 * @param items Existing popup callbacks; asynchronous actions close the mask themselves.
 * @param item_count Number of popup items.
 * @param destructive Whether the final action deletes stored records.
 * @return Popup panel, or NULL when another face popup is already open.
 */
static lv_obj_t *create_face_reg_popup(const char *title, const jz_popup_item_t *items,
                                     uint32_t item_count, bool destructive)
{
    if (face_reg_popup_mask) {
        return NULL;
    }

    /* The mask owns the dialog and consumes touches outside its controls. */
    face_reg_popup_mask = lv_obj_create(lv_layer_top());
    lv_obj_remove_style_all(face_reg_popup_mask);
    lv_obj_set_size(face_reg_popup_mask, LV_HOR_RES, LV_VER_RES);
    lv_obj_set_style_bg_color(face_reg_popup_mask, lv_color_black(), LV_PART_MAIN);
    lv_obj_set_style_bg_opa(face_reg_popup_mask, LV_OPA_60, LV_PART_MAIN);
    lv_obj_clear_flag(face_reg_popup_mask, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_flag(face_reg_popup_mask, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(face_reg_popup_mask, face_reg_popup_delete_cb, LV_EVENT_DELETE, NULL);

    lv_obj_t *popup = jz_lv_popup_create(face_reg_popup_mask, title, items, item_count);
    if (!popup) {
        lv_obj_del(face_reg_popup_mask);
        return NULL;
    }
    jz_lv_apply_style_by_name(popup, "DIALOG", ui_setting_face_reg_style_d,
                              JZ_LV_ARRAY_SIZE(ui_setting_face_reg_style_d));
    lv_obj_set_style_max_width(popup, 360, LV_PART_MAIN);
    lv_obj_t *heading = lv_obj_get_child(popup, 0);
    lv_obj_set_width(heading, lv_pct(100));
    lv_obj_set_style_text_font(heading, &jz_ui_font_16, LV_PART_MAIN);
    lv_label_set_long_mode(heading, LV_LABEL_LONG_WRAP);

    lv_obj_t *buttons = lv_obj_get_child(popup, -1);
    jz_lv_apply_style_by_name(buttons, "BTN_CONT", ui_setting_face_reg_style_d,
                              JZ_LV_ARRAY_SIZE(ui_setting_face_reg_style_d));
    uint32_t button_count = lv_obj_get_child_cnt(buttons);
    for (uint32_t i = 0; i < button_count; ++i) {
        lv_obj_t *button = lv_obj_get_child(buttons, i);
        jz_lv_apply_style_by_name(button, "BTN", ui_setting_face_reg_style_d,
                                  JZ_LV_ARRAY_SIZE(ui_setting_face_reg_style_d));
        lv_obj_set_width(button, 0);
        lv_obj_set_flex_grow(button, 1);
        if (i + 1 == button_count) {
            set_face_primary_button(button);
            if (destructive) {
                lv_obj_set_style_bg_color(button, lv_color_hex(UI_FACE_DANGER_COLOR), LV_PART_MAIN);
                lv_obj_set_style_bg_color(button, lv_color_hex(UI_FACE_DANGER_COLOR), LV_PART_MAIN | LV_STATE_PRESSED);
                lv_obj_set_style_border_color(button, lv_color_hex(UI_FACE_DANGER_COLOR), LV_PART_MAIN);
            }
        }
    }
    return popup;
}
