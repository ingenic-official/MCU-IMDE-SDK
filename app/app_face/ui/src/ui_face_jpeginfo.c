#include <stdint.h>
#include <stdbool.h>
#include <stdlib.h>
#include <stdio.h>
#include <string.h>
#include "im_config.h"
#include "im_log.h"
#include "im_time_service.h"
#include "lv_port_lvgl_mutex.h"

#include "lvgl.h"
#include "jz_lvgl_widget.h"
#include "jz_lvgl_style.h"

#include "ui_language_face.h"
#include "ui_common.h"
#include "ui_config.h"
#include "hmi_service.h"
#include "face_display.h"
#include "face_jpeginfo.h"
#include "im_face_cfg.h"
#include "ui_face_jpeginfo.h"

#define UI_FACE_JPEGINFO_SNAP_PATH_OPTIONS \
    UI_FACE_JPEGINFO_SNAP_PATH_FLASH "\n"  \
    UI_FACE_JPEGINFO_SNAP_PATH_SD_CARD

#define UI_FACE_JPEGINFO_SNAP_TYPE_OPTIONS "JPEG\nNV12\nBOTH"

#define UI_FACE_JPEGINFO_SEARCH_PATH_OPTIONS \
    UI_FACE_JPEGINFO_SNAP_PATH_FLASH "\n"     \
    UI_FACE_JPEGINFO_SNAP_PATH_SD_CARD
#define UI_FACE_JPEGINFO_SEARCH_TYPE_OPTIONS   UI_FACE_JPEGINFO_SEARCH_TYPE_ALL "\nJPEG\nNV12"
#define UI_FACE_JPEGINFO_SEARCH_TYPE_ALL_IDX   0
#define UI_FACE_JPEGINFO_FAIL_TOAST_MS         2000U
#define UI_FACE_JPEGINFO_YEAR_MIN              1900
#define UI_FACE_JPEGINFO_YEAR_MAX              2099

/* Chinese font declaration */
extern lv_font_t jz_ui_font_16;

/* Global object variables */
static void show_snap_toast(const char *text);

static lv_obj_t *keyboard = NULL;
static lv_obj_t *search_container = NULL;
static lv_obj_t *search_path_dropdown = NULL;
static lv_obj_t *search_pic_type_dropdown = NULL;
static lv_obj_t *search_result_label = NULL;
static lv_obj_t *start_time_ta = NULL;
static lv_obj_t *end_time_ta = NULL;

static lv_obj_t *snap_path_dropdown = NULL;
static lv_obj_t *pic_type_dropdown = NULL;
static lv_obj_t *face_jpeginfo_count_section = NULL;
static lv_obj_t *snap_btn = NULL;
static lv_obj_t *snap_fail_toast = NULL;
static lv_timer_t *snap_fail_timer = NULL;
static lv_obj_t *delete_dialog_overlay = NULL;

/* The page uses the persistent config pointer directly, like the multi-object capture page. */
static im_face_jpeginfo_config_t *face_jpeginfo_config = NULL;
static bool is_save = false;

typedef struct {
    int year;
    int month;
    int day;
    int hour;
} search_time_range_t;

typedef struct {
    lv_obj_t *overlay;
    lv_obj_t *ta;
    lv_obj_t *calendar;
    lv_obj_t *year_dropdown;
    lv_obj_t *month_dropdown;
    lv_calendar_date_t date;
    uint16_t hour;
} search_time_picker_t;

/* Start and end time fields share one modal and its selected date storage. */
static search_time_picker_t time_picker;

// clang-format off
jz_lv_style_t ui_face_jpeginfo_snap_style_d[] = {
    {
        "MAIN_CONTAINER",
        {
            {JZ_LV_STYLE_SET_SIZE, {.width = UI_LCD_WIDTH, .height = UI_LCD_HEIGHT}},
            {JZ_LV_STYLE_FLEX_FLOW, {.flex_flow = LV_FLEX_FLOW_COLUMN}},
            {JZ_LV_STYLE_BG_COLOR, {.color = UI_FACE_JPEGINFO_SNAP_BG_COLOR, .part = LV_PART_MAIN}},
            {JZ_LV_STYLE_PAD_ALL, {.num = 0, .part = LV_PART_MAIN}},
            {JZ_LV_STYLE_BORDER_WIDTH, {.num = 0, .part = LV_PART_MAIN}},
            {JZ_LV_STYLE_RADIUS, {.num = 0, .part = LV_PART_MAIN}},
            {JZ_LV_STYLE_SCROLLBAR_DIR, {.dir = LV_DIR_NONE}}
        },
        7
    },
    {
        "TOP_BAR",
        {
            {JZ_LV_STYLE_SET_SIZE, {.width = UI_LCD_WIDTH, .height = 50}},
            {JZ_LV_STYLE_PAD_ALL, {.num = 5, .part = LV_PART_MAIN}},
            {JZ_LV_STYLE_BG_COLOR, {.color = UI_FACE_JPEGINFO_SNAP_TOP_BAR, .part = LV_PART_MAIN}},
            {JZ_LV_STYLE_FLEX_FLOW, {.flex_flow = LV_FLEX_FLOW_ROW}},
            {JZ_LV_STYLE_BORDER_WIDTH, {.num = 0, .part = LV_PART_MAIN}},
            {JZ_LV_STYLE_RADIUS, {.num = 0, .part = LV_PART_MAIN}}
        },
        6
    },
    {
        "TOP_BAR_BTN",
        {
            {JZ_LV_STYLE_SET_SIZE, {.width = 40, .height = 40}},
            /* Same blue as the home page icons so the back button matches them. */
            {JZ_LV_STYLE_BG_COLOR, {.color = 0x139DE5, .part = LV_PART_MAIN}},
            {JZ_LV_STYLE_RADIUS, {.num = 5, .part = LV_PART_MAIN}},
            {JZ_LV_STYLE_PAD_ALL, {.num = 0, .part = LV_PART_MAIN}},
            {JZ_LV_STYLE_SHADOW_WIDTH, {.num = 0, .part = LV_PART_MAIN}}
        },
        5
    },
    {
        "TOP_BAR_ICON",
        {
            {JZ_LV_STYLE_SET_TEXT, {.text = LV_SYMBOL_LEFT}},
            {JZ_LV_STYLE_TEXT_COLOR, {.color = 0xFFFFFF, .part = LV_PART_MAIN}}
        },
        2
    },
    {
        "TOP_BAR_TITLE",
        {
            {JZ_LV_STYLE_SET_TEXT, {.text = UI_FACE_JPEGINFO_SNAP_TITLE}},
            {JZ_LV_STYLE_TEXT_FONT, {.font = &jz_ui_font_16, .part = LV_PART_MAIN}},
            {JZ_LV_STYLE_TEXT_COLOR, {.color = 0xFFFFFF, .part = LV_PART_MAIN}},
            {JZ_LV_STYLE_ADD_FLAG, {.flag = LV_OBJ_FLAG_IGNORE_LAYOUT}},
            {JZ_LV_STYLE_ALIGN, {.align = {.align = LV_ALIGN_CENTER,.x_ofs = 0,.y_ofs = 0}}}
        },
        5
    },
    {
        "TABVIEW",
        {
            {JZ_LV_STYLE_SET_SIZE, {.width = UI_LCD_WIDTH, .height = 0}},
            {JZ_LV_STYLE_ALIGN, {.align = {.align = LV_ALIGN_CENTER,.x_ofs = 0,.y_ofs = 0}}},
            {JZ_LV_STYLE_BG_COLOR, {.color = UI_FACE_JPEGINFO_SNAP_BG_COLOR, .part = LV_PART_MAIN}},
            {JZ_LV_STYLE_RADIUS, {.num = 0, .part = LV_PART_MAIN}},
            {JZ_LV_STYLE_TEXT_FONT, {.font = &jz_ui_font_16, .part = LV_PART_MAIN}},
            {JZ_LV_STYLE_PAD_ALL, {.num = 0, .part = LV_PART_MAIN}},
            {JZ_LV_STYLE_FLEX_GROW, {.num = 1}}
        },
        7
    },
    {
        "SNAP_TAB",
        {
            {JZ_LV_STYLE_FLEX_FLOW, {.flex_flow = LV_FLEX_FLOW_COLUMN}},
            {JZ_LV_STYLE_PAD_VER, {.num = 24, .part = LV_PART_MAIN}},
            {JZ_LV_STYLE_PAD_HOR, {.num = 20, .part = LV_PART_MAIN}},
            {JZ_LV_STYLE_BG_COLOR, {.color = UI_FACE_JPEGINFO_SNAP_BG_COLOR, .part = LV_PART_MAIN}},
            {JZ_LV_STYLE_BORDER_WIDTH, {.num = 0, .part = LV_PART_MAIN}}
        },
        5
    },
    {
        "COUNT_SECTION",
        {
            {JZ_LV_STYLE_FLEX_FLOW, {.flex_flow = LV_FLEX_FLOW_ROW}},
            {JZ_LV_STYLE_SET_SIZE, {.width = LV_PCT(100), .height = 48}},
            {JZ_LV_STYLE_BG_OPA, {.opa = LV_OPA_TRANSP, .part = LV_PART_MAIN}},
            {JZ_LV_STYLE_BORDER_WIDTH, {.num = 0, .part = LV_PART_MAIN}},
            {JZ_LV_STYLE_PAD_ALL, {.num = 0, .part = LV_PART_MAIN}}
        },
        5
    },
    {
        "COUNT_LABEL",
        {
            {JZ_LV_STYLE_SET_TEXT, {.text = UI_FACE_JPEGINFO_SNAP_COUNT}},
            {JZ_LV_STYLE_TEXT_FONT, {.font = &jz_ui_font_16, .part = LV_PART_MAIN}},
            {JZ_LV_STYLE_FLEX_GROW, {.num = 1}},
            {JZ_LV_STYLE_TEXT_COLOR, {.color = 0x333333, .part = LV_PART_MAIN}}
        },
        4
    },
    {
        "COUNT_INPUT",
        {
            {JZ_LV_STYLE_SET_SIZE, {.width = LV_PCT(65), .height = 48}},
            {JZ_LV_STYLE_TEXT_FONT, {.font = &jz_ui_font_16, .part = LV_PART_MAIN}},
            {JZ_LV_STYLE_BG_COLOR, {.color = 0xFFFFFF, .part = LV_PART_MAIN}},
            {JZ_LV_STYLE_BORDER_WIDTH, {.num = 1, .part = LV_PART_MAIN}},
            {JZ_LV_STYLE_BORDER_COLOR, {.color = 0xCCCCCC, .part = LV_PART_MAIN}},
            {JZ_LV_STYLE_RADIUS, {.num = 8, .part = LV_PART_MAIN}},
            {JZ_LV_STYLE_PAD_ALL, {.num = 12, .part = LV_PART_MAIN}},
            {JZ_LV_STYLE_TEXT_ALIGN, {.align = {LV_TEXT_ALIGN_LEFT}, .part = LV_PART_MAIN}},
            {JZ_LV_STYLE_TEXT_COLOR, {.color = 0x333333, .part = LV_PART_MAIN}}
        },
        9
    },
    {
        "CONTROL_BTN_ROW",
        {
            {JZ_LV_STYLE_FLEX_FLOW, {.flex_flow = LV_FLEX_FLOW_ROW}},
            {JZ_LV_STYLE_SET_SIZE, {.width = LV_PCT(100), .height = LV_SIZE_CONTENT}},
            {JZ_LV_STYLE_BG_OPA, {.opa = LV_OPA_TRANSP, .part = LV_PART_MAIN}},
            {JZ_LV_STYLE_BORDER_WIDTH, {.num = 0, .part = LV_PART_MAIN}},
            {JZ_LV_STYLE_PAD_ALL, {.num = 0, .part = LV_PART_MAIN}},
            {JZ_LV_STYLE_PAD_TOP, {.num = 4, .part = LV_PART_MAIN}},
            {JZ_LV_STYLE_PAD_GAP, {.num = 12, .part = LV_PART_MAIN}}
        },
        7
    },
    {
        "SNAP_BTN",
        {
            {JZ_LV_STYLE_SET_SIZE, {.width = LV_PCT(48), .height = 48}},
            {JZ_LV_STYLE_BG_COLOR, {.color = UI_FACE_JPEGINFO_SNAP_BTN_BG, .part = LV_PART_MAIN}},
            {JZ_LV_STYLE_RADIUS, {.num = 8, .part = LV_PART_MAIN}},
            {JZ_LV_STYLE_PAD_ALL, {.num = 0, .part = LV_PART_MAIN}},
            {JZ_LV_STYLE_SHADOW_WIDTH, {.num = 0, .part = LV_PART_MAIN}}
        },
        5
    },
    {
        "SNAP_CFG_LABEL",
        {
            {JZ_LV_STYLE_SET_TEXT, {.text = UI_FACE_JPEGINFO_SNAP_CFG_BTN}},
            {JZ_LV_STYLE_TEXT_FONT, {.font = &jz_ui_font_16, .part = LV_PART_MAIN}},
            {JZ_LV_STYLE_TEXT_COLOR, {.color = 0x333333, .part = LV_PART_MAIN}}
        },
        3
    },
    {
        "SNAP_START_LABEL",
        {
            {JZ_LV_STYLE_SET_TEXT, {.text = UI_FACE_JPEGINFO_SNAP_START_BTN}},
            {JZ_LV_STYLE_TEXT_FONT, {.font = &jz_ui_font_16, .part = LV_PART_MAIN}},
            {JZ_LV_STYLE_TEXT_COLOR, {.color = 0xFFFFFF, .part = LV_PART_MAIN}}
        },
        3
    },
    {
        "DROPDOWN_ROW",
        {
            {JZ_LV_STYLE_SET_SIZE, {.width = LV_PCT(100), .height = 48}},
            {JZ_LV_STYLE_BG_OPA, {.opa = LV_OPA_TRANSP, .part = LV_PART_MAIN}},
            {JZ_LV_STYLE_BORDER_WIDTH, {.num = 0, .part = LV_PART_MAIN}},
            {JZ_LV_STYLE_PAD_ALL, {.num = 0, .part = LV_PART_MAIN}},
            {JZ_LV_STYLE_PAD_GAP, {.num = 12, .part = LV_PART_MAIN}},
            {JZ_LV_STYLE_FLEX_FLOW, {.flex_flow = LV_FLEX_FLOW_ROW}}
        },
        6
    },
    {
        "DROPDOWN_LABEL",
        {
            {JZ_LV_STYLE_TEXT_FONT, {.font = &jz_ui_font_16, .part = LV_PART_MAIN}},
            {JZ_LV_STYLE_TEXT_COLOR, {.color = 0x333333, .part = LV_PART_MAIN}},
            {JZ_LV_STYLE_FLEX_GROW, {.num = 1}}
        },
        3
    },
    {
        "DROPDOWN",
        {
            {JZ_LV_STYLE_SET_SIZE, {.width = LV_PCT(65), .height = 48}},
            {JZ_LV_STYLE_TEXT_FONT, {.font = &jz_ui_font_16, .part = LV_PART_MAIN}},
            {JZ_LV_STYLE_TEXT_FONT, {.font = &lv_font_montserrat_14, .part = LV_PART_INDICATOR}},
            {JZ_LV_STYLE_BG_COLOR, {.color = 0xFFFFFF, .part = LV_PART_MAIN}},
            {JZ_LV_STYLE_BORDER_COLOR, {.color = 0xCCCCCC, .part = LV_PART_MAIN}},
            {JZ_LV_STYLE_BORDER_WIDTH, {.num = 1, .part = LV_PART_MAIN}},
            {JZ_LV_STYLE_RADIUS, {.num = 8, .part = LV_PART_MAIN}},
            {JZ_LV_STYLE_PAD_ALL, {.num = 12, .part = LV_PART_MAIN}},
            {JZ_LV_STYLE_TEXT_COLOR, {.color = 0x333333, .part = LV_PART_MAIN}}
        },
        9
    },
};

jz_lv_style_t ui_face_jpeginfo_pic_search_style_d[] = {
    {
        "PIC_SEARCH_TAB",
        {
            {JZ_LV_STYLE_FLEX_FLOW, {.flex_flow = LV_FLEX_FLOW_COLUMN}},
            {JZ_LV_STYLE_PAD_VER, {.num = 24, .part = LV_PART_MAIN}},
            {JZ_LV_STYLE_PAD_HOR, {.num = 20, .part = LV_PART_MAIN}},
            {JZ_LV_STYLE_PAD_ROW, {.num = 20, .part = LV_PART_MAIN}},
            {JZ_LV_STYLE_BG_COLOR, {.color = UI_FACE_JPEGINFO_SNAP_BG_COLOR, .part = LV_PART_MAIN}},
            {JZ_LV_STYLE_BORDER_WIDTH, {.num = 0, .part = LV_PART_MAIN}}
        },
        6
    },
    {
        "FACE_JPEGINFO_SEARCH_CON",
        {
            {JZ_LV_STYLE_SET_SIZE, {.width = LV_PCT(100), .height = LV_SIZE_CONTENT}},
            {JZ_LV_STYLE_FLEX_FLOW, {.flex_flow = LV_FLEX_FLOW_COLUMN}},
            {JZ_LV_STYLE_PAD_ALL, {.num = 20, .part = LV_PART_MAIN}},
            {JZ_LV_STYLE_PAD_ROW, {.num = 16, .part = LV_PART_MAIN}},
            {JZ_LV_STYLE_BG_COLOR, {.color = 0xF3F9FA, .part = LV_PART_MAIN}},
            {JZ_LV_STYLE_BG_OPA, {.opa = LV_OPA_COVER, .part = LV_PART_MAIN}},
            {JZ_LV_STYLE_BORDER_WIDTH, {.num = 1, .part = LV_PART_MAIN}},
            {JZ_LV_STYLE_BORDER_COLOR, {.color = 0xCCCCCC, .part = LV_PART_MAIN}},
            {JZ_LV_STYLE_RADIUS, {.num = 8, .part = LV_PART_MAIN}}
        },
        9
    },
    {
        "SER_TIME_CONTAINER",
        {
            {JZ_LV_STYLE_SET_SIZE, {.width = LV_PCT(100), .height = 48}},
            {JZ_LV_STYLE_FLEX_FLOW, {.flex_flow = LV_FLEX_FLOW_ROW}},
            {JZ_LV_STYLE_PAD_ALL, {.num = 0, .part = LV_PART_MAIN}},
            {JZ_LV_STYLE_PAD_GAP, {.num = 12, .part = LV_PART_MAIN}},
            {JZ_LV_STYLE_BG_OPA, {.opa = LV_OPA_TRANSP, .part = LV_PART_MAIN}},
            {JZ_LV_STYLE_BORDER_WIDTH, {.num = 0, .part = LV_PART_MAIN}}
        },
        6
    },
    {
        "START_TIME_LABEL",
        {
            {JZ_LV_STYLE_FLEX_GROW, {.num = 1}},
            {JZ_LV_STYLE_SET_TEXT, {.text = UI_FACE_JPEGINFO_SEARCH_START_TIME}},
            {JZ_LV_STYLE_TEXT_ALIGN, {.align = {LV_TEXT_ALIGN_LEFT}, .part = LV_PART_MAIN}},
            {JZ_LV_STYLE_TEXT_FONT, {.font = &jz_ui_font_16, .part = LV_PART_MAIN}},
            {JZ_LV_STYLE_TEXT_COLOR, {.color = 0x333333, .part = LV_PART_MAIN}}
        },
        5
    },
    {
        "END_TIME_LABEL",
        {
            {JZ_LV_STYLE_FLEX_GROW, {.num = 1}},
            {JZ_LV_STYLE_SET_TEXT, {.text = UI_FACE_JPEGINFO_SEARCH_END_TIME}},
            {JZ_LV_STYLE_TEXT_ALIGN, {.align = {LV_TEXT_ALIGN_LEFT}, .part = LV_PART_MAIN}},
            {JZ_LV_STYLE_TEXT_FONT, {.font = &jz_ui_font_16, .part = LV_PART_MAIN}},
            {JZ_LV_STYLE_TEXT_COLOR, {.color = 0x333333, .part = LV_PART_MAIN}}
        },
        5
    },
    {
        "TIME_RANGE_TA",
        {
            {JZ_LV_STYLE_SET_SIZE, {.width = LV_PCT(65), .height = 48}},
            {JZ_LV_STYLE_TEXT_FONT, {.font = &jz_ui_font_16, .part = LV_PART_MAIN}},
            {JZ_LV_STYLE_PAD_ALL, {.num = 12, .part = LV_PART_MAIN}},
            {JZ_LV_STYLE_BG_COLOR, {.color = 0xFFFFFF, .part = LV_PART_MAIN}},
            {JZ_LV_STYLE_BORDER_COLOR, {.color = 0xCCCCCC, .part = LV_PART_MAIN}},
            {JZ_LV_STYLE_BORDER_WIDTH, {.num = 1, .part = LV_PART_MAIN}},
            {JZ_LV_STYLE_RADIUS, {.num = 8, .part = LV_PART_MAIN}},
            {JZ_LV_STYLE_TEXT_COLOR, {.color = 0x333333, .part = LV_PART_MAIN}}
        },
        8
    },
    {
        "SER_BTN_CONTAINER",
        {
            {JZ_LV_STYLE_SET_SIZE, {.width = LV_PCT(100), .height = LV_SIZE_CONTENT}},
            {JZ_LV_STYLE_FLEX_FLOW, {.flex_flow = LV_FLEX_FLOW_ROW}},
            {JZ_LV_STYLE_PAD_ALL, {.num = 0, .part = LV_PART_MAIN}},
            {JZ_LV_STYLE_PAD_TOP, {.num = 4, .part = LV_PART_MAIN}},
            {JZ_LV_STYLE_PAD_GAP, {.num = 12, .part = LV_PART_MAIN}},
            {JZ_LV_STYLE_BG_OPA, {.opa = LV_OPA_TRANSP, .part = LV_PART_MAIN}},
            {JZ_LV_STYLE_BORDER_WIDTH, {.num = 0, .part = LV_PART_MAIN}}
        },
        7
    },
    {
        "SER_BTN",
        {
            {JZ_LV_STYLE_SET_SIZE, {.width = LV_PCT(48), .height = 48}},
            {JZ_LV_STYLE_BG_COLOR, {.color = UI_FACE_JPEGINFO_SNAP_BTN_BG, .part = LV_PART_MAIN}},
            {JZ_LV_STYLE_RADIUS, {.num = 8, .part = LV_PART_MAIN}},
            {JZ_LV_STYLE_TEXT_COLOR, {.color = 0xFFFFFF, .part = LV_PART_MAIN}},
            {JZ_LV_STYLE_PAD_ALL, {.num = 0, .part = LV_PART_MAIN}},
            {JZ_LV_STYLE_SHADOW_WIDTH, {.num = 0, .part = LV_PART_MAIN}}
        },
        6
    },
    {
        "SER_LABEL",
        {
            {JZ_LV_STYLE_SET_TEXT, {.text = UI_FACE_JPEGINFO_SEARCH_BTN}},
            {JZ_LV_STYLE_TEXT_FONT, {.font = &jz_ui_font_16, .part = LV_PART_MAIN}}
        },
        2
    },
    {
        "DEL_LABEL",
        {
            {JZ_LV_STYLE_SET_TEXT, {.text = UI_FACE_JPEGINFO_DELETE_BTN}},
            {JZ_LV_STYLE_TEXT_FONT, {.font = &jz_ui_font_16, .part = LV_PART_MAIN}}
        },
        2
    },
    {
        "TIME_PICKER",
        {
            {JZ_LV_STYLE_WIDTH_NUM, {.num = UI_LCD_WIDTH - 40}},
            {JZ_LV_STYLE_HEIGHT_AUTO, {}},
            {JZ_LV_STYLE_BG_OPA, {.opa = LV_OPA_COVER, .part = LV_PART_MAIN | LV_STATE_DEFAULT}},
            {JZ_LV_STYLE_BG_COLOR, {.color = 0xffffff, .part = LV_PART_MAIN}},
            {JZ_LV_STYLE_PAD_ALL, {.num = 16, .part = LV_PART_MAIN}},
            {JZ_LV_STYLE_PAD_ROW, {.num = 10, .part = LV_PART_MAIN}},
            {JZ_LV_STYLE_BORDER_WIDTH, {.num = 1, .part = LV_PART_MAIN}},
            {JZ_LV_STYLE_BORDER_COLOR, {.color = 0xCCCCCC, .part = LV_PART_MAIN}},
            {JZ_LV_STYLE_RADIUS, {.num = 8, .part = LV_PART_MAIN}},
            {JZ_LV_STYLE_FLEX_FLOW, {.flex_flow = LV_FLEX_FLOW_COLUMN}},
            {JZ_LV_STYLE_TEXT_FONT, {.font = &jz_ui_font_16, .part = LV_PART_MAIN}},
            {JZ_LV_STYLE_ALIGN, {.align = {.align = LV_ALIGN_CENTER,.x_ofs = 0,.y_ofs = 0}}},
            {JZ_LV_STYLE_SCROLLBAR_DIR, {.dir = LV_DIR_NONE}}
        },
        13
    },
    {
        "TIME_PICKER_HEADER",
        {
            {JZ_LV_STYLE_WIDTH_PCT, {.num = 100}},
            {JZ_LV_STYLE_HEIGHT_NUM, {.num = 48}},
            {JZ_LV_STYLE_BG_OPA, {.opa = LV_OPA_TRANSP, .part = LV_PART_MAIN}},
            {JZ_LV_STYLE_PAD_ALL, {.num = 0, .part = LV_PART_MAIN}},
            {JZ_LV_STYLE_PAD_GAP, {.num = 8, .part = LV_PART_MAIN}},
            {JZ_LV_STYLE_BORDER_WIDTH, {.num = 0, .part = LV_PART_MAIN}},
            {JZ_LV_STYLE_FLEX_FLOW, {.flex_flow = LV_FLEX_FLOW_ROW}},
            {JZ_LV_STYLE_SCROLLBAR_DIR, {.dir = LV_DIR_NONE}}
        },
        8
    },
    {
        "TIME_PICKER_DROPDOWN",
        {
            {JZ_LV_STYLE_WIDTH_NUM, {.num = 0}},
            {JZ_LV_STYLE_FLEX_GROW, {.num = 1}},
            {JZ_LV_STYLE_HEIGHT_NUM, {.num = 48}},
            {JZ_LV_STYLE_PAD_VER, {.num = 12, .part = LV_PART_MAIN}},
            {JZ_LV_STYLE_PAD_HOR, {.num = 12, .part = LV_PART_MAIN}},
            {JZ_LV_STYLE_BORDER_WIDTH, {.num = 1, .part = LV_PART_MAIN}},
            {JZ_LV_STYLE_BORDER_COLOR, {.color = 0xCCCCCC, .part = LV_PART_MAIN}},
            {JZ_LV_STYLE_RADIUS, {.num = 8, .part = LV_PART_MAIN}},
            {JZ_LV_STYLE_BG_COLOR, {.color = 0xFFFFFF, .part = LV_PART_MAIN}},
            {JZ_LV_STYLE_TEXT_FONT, {.font = &jz_ui_font_16, .part = LV_PART_MAIN}},
            {JZ_LV_STYLE_TEXT_FONT, {.font = &lv_font_montserrat_14, .part = LV_PART_INDICATOR}}
        },
        11
    },
    {
        "TIME_PICKER_CALENDAR",
        {
            {JZ_LV_STYLE_WIDTH_PCT, {.num = 100}},
            {JZ_LV_STYLE_HEIGHT_NUM, {.num = 336}},
            {JZ_LV_STYLE_PAD_ALL, {.num = 0, .part = LV_PART_MAIN}},
            {JZ_LV_STYLE_BORDER_WIDTH, {.num = 0, .part = LV_PART_MAIN}},
            {JZ_LV_STYLE_BG_COLOR, {.color = 0xFFFFFF, .part = LV_PART_MAIN}}
        },
        5
    },
    {
        "TIME_PICKER_BUTTONS",
        {
            {JZ_LV_STYLE_SET_SIZE, {.width = LV_PCT(100), .height = LV_SIZE_CONTENT}},
            {JZ_LV_STYLE_FLEX_FLOW, {.flex_flow = LV_FLEX_FLOW_ROW}},
            {JZ_LV_STYLE_PAD_ALL, {.num = 0, .part = LV_PART_MAIN}},
            {JZ_LV_STYLE_BG_OPA, {.opa = LV_OPA_TRANSP, .part = LV_PART_MAIN}},
            {JZ_LV_STYLE_BORDER_WIDTH, {.num = 0, .part = LV_PART_MAIN}},
            {JZ_LV_STYLE_PAD_GAP, {.num = 12, .part = LV_PART_MAIN}}
        },
        6
    },
    {
        "TIME_PICKER_BUTTON",
        {
            {JZ_LV_STYLE_SET_SIZE, {.width = LV_PCT(48), .height = 48}},
            {JZ_LV_STYLE_BG_COLOR, {.color = UI_FACE_JPEGINFO_SNAP_BTN_BG, .part = LV_PART_MAIN}},
            {JZ_LV_STYLE_RADIUS, {.num = 8, .part = LV_PART_MAIN}},
            {JZ_LV_STYLE_TEXT_COLOR, {.color = 0xFFFFFF, .part = LV_PART_MAIN}},
            {JZ_LV_STYLE_PAD_ALL, {.num = 0, .part = LV_PART_MAIN}},
            {JZ_LV_STYLE_SHADOW_WIDTH, {.num = 0, .part = LV_PART_MAIN}}
        },
        6
    },
    {
        "FILE_LIST_SECTION",
        {
            {JZ_LV_STYLE_SET_SIZE, {.width = LV_PCT(100), .height = LV_SIZE_CONTENT}},
            {JZ_LV_STYLE_FLEX_FLOW, {.flex_flow = LV_FLEX_FLOW_COLUMN}},
            {JZ_LV_STYLE_PAD_ALL, {.num = 20, .part = LV_PART_MAIN}},
            {JZ_LV_STYLE_PAD_ROW, {.num = 12, .part = LV_PART_MAIN}},
            {JZ_LV_STYLE_BG_OPA, {.opa = LV_OPA_COVER, .part = LV_PART_MAIN}},
            {JZ_LV_STYLE_BG_COLOR, {.color = 0xF3F9FA, .part = LV_PART_MAIN}},
            {JZ_LV_STYLE_BORDER_WIDTH, {.num = 1, .part = LV_PART_MAIN}},
            {JZ_LV_STYLE_BORDER_COLOR, {.color = 0xCCCCCC, .part = LV_PART_MAIN}},
            {JZ_LV_STYLE_RADIUS, {.num = 8, .part = LV_PART_MAIN}},
        },
        9
    },
    {
        "FILE_LIST_LABEL",
        {
            {JZ_LV_STYLE_WIDTH_PCT, {.num = 100}},
            {JZ_LV_STYLE_SET_TEXT, {.text = UI_FACE_JPEGINFO_SEARCH_RESULT}},
            {JZ_LV_STYLE_TEXT_ALIGN, {.align = {LV_TEXT_ALIGN_LEFT}, .part = LV_PART_MAIN}},
            {JZ_LV_STYLE_TEXT_FONT, {.font = &jz_ui_font_16, .part = LV_PART_MAIN}}
        },
        4
    },
    {
        "SEARCH_RESULT_LABEL",
        {
            {JZ_LV_STYLE_WIDTH_PCT, {.num = 100}},
            {JZ_LV_STYLE_SET_TEXT, {.text = UI_FACE_JPEGINFO_SEARCH_RESULT_EMPTY}},
            {JZ_LV_STYLE_TEXT_FONT, {.font = &jz_ui_font_16, .part = LV_PART_MAIN}},
            {JZ_LV_STYLE_TEXT_COLOR, {.color = 0x333333, .part = LV_PART_MAIN}}
        },
        4
    },
    {
        "FILE_LIST",
        {
            {JZ_LV_STYLE_WIDTH_PCT, {.num = 100}},
            {JZ_LV_STYLE_HEIGHT_AUTO, {}},
            {JZ_LV_STYLE_BG_OPA, {.opa = LV_OPA_TRANSP, .part = LV_PART_MAIN}},
            {JZ_LV_STYLE_PAD_VER, {.num = 0, .part = LV_PART_MAIN}},
            {JZ_LV_STYLE_PAD_HOR, {.num = 0, .part = LV_PART_MAIN}},
            {JZ_LV_STYLE_BORDER_WIDTH, {.num = 0, .part = LV_PART_MAIN}},
            {JZ_LV_STYLE_TEXT_FONT, {.font = &jz_ui_font_16, .part = LV_PART_MAIN}},
            {JZ_LV_STYLE_SCROLLBAR_MODE, {.scrollbar_mode = LV_SCROLLBAR_MODE_OFF}}
        },
        8
    },
};
// clang-format on

static int im_face_jpeginfo_send_service_msg(im_face_jpeginfo_cmd_t cmd,
                                         const im_face_jpeginfo_message_t *payload)
{
    im_hmi_msg_t msg;
    /* Copied by the send API (free_cb == NULL) before this function returns. */
    im_face_jpeginfo_message_t face_jpeginfo_cmd_payload = {0};

    if (payload != NULL) {
        face_jpeginfo_cmd_payload = *payload;
    }

    memset(&msg, 0, sizeof(msg));
    msg.msg_type = IM_HMI_TYPE_FACE_JPEGINFO;
    msg.cmd = cmd;
    msg.data = &face_jpeginfo_cmd_payload;
    msg.len = sizeof(face_jpeginfo_cmd_payload);

    if (!im_send_msg_to_service(msg)) {
        return -1;
    }

    return 0;
}

/* Delete the keyboard */
static void delete_keyboard(void)
{
    /* Shared teardown: the keyboard owns the pinyin IME binding. */
    jz_lv_keyboard_destroy(keyboard);
    keyboard = NULL;
}

/* Keyboard event callback */
static void keyboard_event_cb(lv_event_t *e)
{
    lv_event_code_t code = lv_event_get_code(e);

    if (code == LV_EVENT_READY || code == LV_EVENT_CANCEL) {
        /* Get the text area currently linked to the keyboard */
        lv_obj_t *kb = lv_event_get_target(e);
        lv_obj_t *ta = lv_keyboard_get_textarea(kb);

        if (code == LV_EVENT_READY && ta) {
            /* Input finished (OK key pressed) */
            const char *pic_count_text = lv_textarea_get_text(ta);

            /* Keep it empty when the text area is empty or blank */
            if (pic_count_text == NULL || pic_count_text[0] == '\0' ||
                (pic_count_text[0] == ' ' && pic_count_text[1] == '\0')) {
                lv_textarea_set_text(ta, "");
                IM_LOGI("pic count cleared (empty input)\n");
            } else {
                /* Only handle non-empty input */
                int count = atoi(pic_count_text);

                /* Clamp the lower bound to 0, no upper bound */
                if (count < 0) {
                    count = 0;
                }

                /* Refresh the text area */
                char count_str[16];
                sprintf(count_str, "%d", count);
                lv_textarea_set_text(ta, count_str);

                IM_LOGI("snap count set to %d\n", count);
            }
        }

        /* Delete the keyboard */
        delete_keyboard();
    }
}

/* Text area click event */
static void count_textarea_event_cb(lv_event_t *e)
{
    lv_obj_t *ta = lv_event_get_target(e);

    if (keyboard == NULL) {
        keyboard = jz_lv_keyboard_create(ta);
        if (keyboard == NULL) {
            IM_LOGE("create keyboard failed");
            return;
        }
        lv_obj_add_event_cb(keyboard, keyboard_event_cb, LV_EVENT_ALL, NULL);
    } else {
        lv_keyboard_set_textarea(keyboard, ta);
    }
}

/* Save config button */
static void snap_cfg_btn_cb(lv_event_t *e)
{
    im_face_jpeginfo_message_t payload = {0};

    (void)e;

    if (!face_jpeginfo_config) {
        IM_LOGE("face jpeginfo config is NULL\n");
        return;
    }

    /* Save path selection */
    if (snap_path_dropdown && lv_obj_is_valid(snap_path_dropdown)) {
        face_jpeginfo_config->save_path = lv_dropdown_get_selected(snap_path_dropdown);
    }

    if (pic_type_dropdown && lv_obj_is_valid(pic_type_dropdown)) {
        face_jpeginfo_config->pic_type = lv_dropdown_get_selected(pic_type_dropdown);
    }
    if (face_jpeginfo_count_section && lv_obj_is_valid(face_jpeginfo_count_section)) {
        face_jpeginfo_config->pic_count = atoi(lv_textarea_get_text(lv_obj_get_child(face_jpeginfo_count_section, 1)));
    }

    if (im_face_jpeginfo_cfg_save(face_jpeginfo_config) < 0) {
        IM_LOGE("save face jpeginfo config failed\n");
        show_snap_toast(UI_FACE_SAVE_FAILED);
        return;
    }

    payload.save_path = face_jpeginfo_config->save_path;
    payload.pic_type = face_jpeginfo_config->pic_type;
    payload.pic_count = face_jpeginfo_config->pic_count;

    if (im_face_jpeginfo_send_service_msg(IM_FACE_JPEGINFO_CMD_UPDATE_PIC_CFG, &payload) < 0) {
        IM_LOGE("send face jpeginfo pic cfg msg failed\n");
        show_snap_toast(UI_FACE_SAVE_FAILED);
        return;
    }

    show_snap_toast(UI_FACE_SAVE_SUCCESS);
}

static void hide_snap_fail_toast(void)
{
    if (snap_fail_timer) {
        lv_timer_pause(snap_fail_timer);
    }

    if (snap_fail_toast) {
        lv_obj_add_flag(snap_fail_toast, LV_OBJ_FLAG_HIDDEN);
    }
}

static void snap_fail_timer_cb(lv_timer_t *timer)
{
    (void)timer;
    hide_snap_fail_toast();
}

static void show_snap_toast(const char *text)
{
    if (text == NULL || snap_fail_toast == NULL || snap_fail_timer == NULL) {
        return;
    }

    /* Language strings stay valid while the page reuses this label and timer. */
    lv_label_set_text_static(snap_fail_toast, text);
    lv_obj_clear_flag(snap_fail_toast, LV_OBJ_FLAG_HIDDEN);
    lv_obj_align(snap_fail_toast, LV_ALIGN_BOTTOM_MID, 0, -50);
    lv_timer_reset(snap_fail_timer);
    lv_timer_resume(snap_fail_timer);
}

/**
 * @brief Close the time picker and release the toast timer on page deletion.
 * @param e Page deletion event; no external resources are referenced.
 */
static void snap_page_delete_cb(lv_event_t *e)
{
    (void)e;
    if (time_picker.overlay) {
        lv_obj_del(time_picker.overlay);
    }
    if (snap_fail_timer) {
        lv_timer_del(snap_fail_timer);
        snap_fail_timer = NULL;
    }
    snap_fail_toast = NULL;
}

/**
 * @brief Close time editing and hide transient feedback when the tab changes.
 * @param e Tab selection event.
 */
static void snap_tab_changed_cb(lv_event_t *e)
{
    (void)e;
    if (time_picker.overlay) {
        lv_obj_del(time_picker.overlay);
    }
    hide_snap_fail_toast();
}

static void show_snap_fail_toast(void)
{
    show_snap_toast(UI_FACE_JPEGINFO_SAVE_FAILED);
}

static void update_snap_btn_status(int is_saving)
{
    lv_obj_t *label;

    is_save = is_saving ? true : false;
    if (!snap_btn || !lv_obj_is_valid(snap_btn)) {
        return;
    }

    label = lv_obj_get_child(snap_btn, 0);
    if (!label || !lv_obj_is_valid(label)) {
        return;
    }

    if (is_save) {
        lv_obj_set_style_bg_color(snap_btn, lv_color_hex(UI_FACE_JPEGINFO_SNAP_START_BG), 0);
        lv_label_set_text(label, UI_FACE_JPEGINFO_SNAP_STOP_BTN);
    } else {
        lv_obj_set_style_bg_color(snap_btn, lv_color_hex(UI_FACE_JPEGINFO_SNAP_BTN_BG), 0);
        lv_label_set_text(label, UI_FACE_JPEGINFO_SNAP_START_BTN);
    }
}

/* Capture button callback: start/pause toggle */
static void snap_btn_cb(lv_event_t *e)
{
    im_face_jpeginfo_message_t payload = {0};
    int next_saving;

    (void)e;
    next_saving = is_save ? 0 : 1;

    payload.is_saving = next_saving;
    if (im_face_jpeginfo_send_service_msg(IM_FACE_JPEGINFO_CMD_SET_SAVING, &payload) < 0) {
        IM_LOGE("send face jpeginfo snap saving msg failed\n");
        return;
    }

    IM_LOGI("request snap %s\n", next_saving ? "start" : "stop");
}

/* Back button callback */
static void snap_back_callback(lv_event_t *e)
{
    IM_LOGI("snap_back_callback \n");

    /* Delete the keyboard first if it is still shown */
    if (keyboard != NULL) {
        delete_keyboard();
        IM_LOGI("Keyboard closed before exit\n");
    }

    if (time_picker.overlay) {
        lv_obj_del(time_picker.overlay);
    }

    hide_snap_fail_toast();
    if (delete_dialog_overlay && lv_obj_is_valid(delete_dialog_overlay)) {
        lv_obj_del(delete_dialog_overlay);
    }

    /* Get the original parent container from the user data */
    lv_obj_t *original_parent = (lv_obj_t *)lv_event_get_user_data(e);

    /* Get the root container of the capture page (the whole page is deleted) */
    lv_obj_t *btn = lv_event_get_target(e);
    lv_obj_t *top_bar = lv_obj_get_parent(btn);
    lv_obj_t *main_container = lv_obj_get_parent(top_bar);

    /* Delete the capture page root container */
    if (main_container) {
        lv_obj_del(main_container);
        IM_LOGI("snap interface closed\n");
        search_container = NULL;
        search_path_dropdown = NULL;
        search_pic_type_dropdown = NULL;
        search_result_label = NULL;
        start_time_ta = NULL;
        end_time_ta = NULL;
        snap_path_dropdown = NULL;
        pic_type_dropdown = NULL;
        face_jpeginfo_count_section = NULL;
        snap_btn = NULL;

        /* Restore the original parent page if needed */
        if (original_parent && lv_obj_is_valid(original_parent)) {
            /* Make sure the original page is visible */
            lv_obj_clear_flag(original_parent, LV_OBJ_FLAG_HIDDEN);
            lv_obj_invalidate(original_parent);
        }
    } else {
        IM_LOGE("face jpeginfo snap main container not found\n");
    }

    /* The main page expects the boxes again once this page is gone. */
    im_face_display_set_boxes_visible(true);
}

/* Create the save-count setting area */
static lv_obj_t *create_count_section(lv_obj_t *parent, int count)
{
    char count_string[16];

    /* Create the count container */
    lv_obj_t *count_section = lv_obj_create(parent);
    jz_lv_apply_style_by_name(count_section, "COUNT_SECTION", ui_face_jpeginfo_snap_style_d,
                              JZ_LV_ARRAY_SIZE(ui_face_jpeginfo_snap_style_d));
    lv_obj_set_flex_align(count_section, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_clear_flag(count_section, LV_OBJ_FLAG_SCROLLABLE);

    /* "Save count" label */
    lv_obj_t *count_label = lv_label_create(count_section);
    jz_lv_apply_style_by_name(count_label, "COUNT_LABEL", ui_face_jpeginfo_snap_style_d,
                              JZ_LV_ARRAY_SIZE(ui_face_jpeginfo_snap_style_d));

    /* Count input */
    lv_obj_t *count_input = lv_textarea_create(count_section);
    lv_textarea_set_one_line(count_input, true);
    jz_lv_apply_style_by_name(count_input, "COUNT_INPUT", ui_face_jpeginfo_snap_style_d,
                              JZ_LV_ARRAY_SIZE(ui_face_jpeginfo_snap_style_d));
    lv_textarea_set_placeholder_text(count_input, UI_FACE_JPEGINFO_SNAP_COUNT_HINT);
    if (count > 0) {
        snprintf(count_string, sizeof(count_string), "%d", count);
        lv_textarea_set_text(count_input, count_string);
    } else {
        lv_textarea_set_text(count_input, "");
    }
    lv_obj_clear_flag(count_input, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_event_cb(count_input, count_textarea_event_cb, LV_EVENT_CLICKED, NULL);

    return count_section;
}

static lv_obj_t *create_snap_dropdown_row(lv_obj_t *parent, const char *label_text,
                                          const char *options, uint16_t selected_idx)
{
    lv_obj_t *row;
    lv_obj_t *label;
    lv_obj_t *dropdown;
    lv_obj_t *dropdown_list;

    if (!parent || !label_text || !options) {
        return NULL;
    }

    row = lv_obj_create(parent);
    jz_lv_apply_style_by_name(row, "DROPDOWN_ROW", ui_face_jpeginfo_snap_style_d,
                              JZ_LV_ARRAY_SIZE(ui_face_jpeginfo_snap_style_d));
    lv_obj_set_flex_align(row, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_clear_flag(row, LV_OBJ_FLAG_SCROLLABLE);

    label = lv_label_create(row);
    jz_lv_apply_style_by_name(label, "DROPDOWN_LABEL", ui_face_jpeginfo_snap_style_d,
                              JZ_LV_ARRAY_SIZE(ui_face_jpeginfo_snap_style_d));
    lv_label_set_text(label, label_text);

    dropdown = lv_dropdown_create(row);
    jz_lv_apply_style_by_name(dropdown, "DROPDOWN", ui_face_jpeginfo_snap_style_d,
                              JZ_LV_ARRAY_SIZE(ui_face_jpeginfo_snap_style_d));
    dropdown_list = lv_dropdown_get_list(dropdown);
    lv_obj_set_style_text_font(dropdown_list, &jz_ui_font_16, LV_PART_MAIN);
    lv_dropdown_set_options(dropdown, options);
    lv_dropdown_set_selected(dropdown, selected_idx);

    return dropdown;
}

/* Create the capture page */
static lv_obj_t *create_snap_tab(lv_obj_t *tabview)
{
    lv_obj_t *snap_tab = lv_tabview_add_tab(tabview, UI_FACE_JPEGINFO_SNAP_TAB_TITLE);
    jz_lv_apply_style_by_name(snap_tab, "SNAP_TAB", ui_face_jpeginfo_snap_style_d, JZ_LV_ARRAY_SIZE(ui_face_jpeginfo_snap_style_d));
    lv_obj_set_flex_align(snap_tab, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_clear_flag(snap_tab, LV_OBJ_FLAG_SCROLLABLE);

    /* Size the panel to its fields so the page background stays visible. */
    lv_obj_t *main_cont = lv_obj_create(snap_tab);
    jz_lv_apply_style_by_name(main_cont, "FACE_JPEGINFO_SEARCH_CON", ui_face_jpeginfo_pic_search_style_d,
                              JZ_LV_ARRAY_SIZE(ui_face_jpeginfo_pic_search_style_d));
    lv_obj_set_flex_align(main_cont, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_clear_flag(main_cont, LV_OBJ_FLAG_SCROLLABLE);

    /* Select the configured entry by default */
    int selected_idx = 0;
    if (face_jpeginfo_config && face_jpeginfo_config->save_path == IM_FACE_JPEGINFO_SAVE_PATH_SD) {
        selected_idx = 1;
    }
    snap_path_dropdown = create_snap_dropdown_row(main_cont,
                                                  UI_FACE_JPEGINFO_SNAP_PATH,
                                                  UI_FACE_JPEGINFO_SNAP_PATH_OPTIONS,
                                                  (uint16_t)selected_idx);

    /* Select the configured entry by default */
    int pic_type_selected_idx = 0;
    if (face_jpeginfo_config && face_jpeginfo_config->pic_type == IM_FACE_JPEGINFO_PIC_TYPE_NV12) {
        pic_type_selected_idx = 1;
    } else if (face_jpeginfo_config && face_jpeginfo_config->pic_type == IM_FACE_JPEGINFO_PIC_TYPE_BOTH) {
        pic_type_selected_idx = 2;
    }
    pic_type_dropdown = create_snap_dropdown_row(main_cont,
                                                 UI_FACE_JPEGINFO_SNAP_TYPE,
                                                 UI_FACE_JPEGINFO_SNAP_TYPE_OPTIONS,
                                                 (uint16_t)pic_type_selected_idx);

    /* Create the "save count" input */
    face_jpeginfo_count_section = create_count_section(main_cont,
                                                       face_jpeginfo_config ? face_jpeginfo_config->pic_count : 0U);

    /* Create the control button row */
    lv_obj_t *control_button_row = lv_obj_create(main_cont);
    jz_lv_apply_style_by_name(control_button_row, "CONTROL_BTN_ROW", ui_face_jpeginfo_snap_style_d,
                              JZ_LV_ARRAY_SIZE(ui_face_jpeginfo_snap_style_d));
    lv_obj_set_flex_align(control_button_row, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_clear_flag(control_button_row, LV_OBJ_FLAG_SCROLLABLE);

    /* Save config button */
    lv_obj_t *snap_cfg_btn = lv_btn_create(control_button_row);
    jz_lv_apply_style_by_name(snap_cfg_btn, "SNAP_BTN", ui_face_jpeginfo_snap_style_d,
                              JZ_LV_ARRAY_SIZE(ui_face_jpeginfo_snap_style_d));
    lv_obj_set_style_bg_color(snap_cfg_btn, lv_color_hex(0xFFFFFF), 0);
    lv_obj_set_style_border_width(snap_cfg_btn, 1, 0);
    lv_obj_set_style_border_color(snap_cfg_btn, lv_color_hex(0xCCCCCC), 0);
    lv_obj_add_event_cb(snap_cfg_btn, snap_cfg_btn_cb, LV_EVENT_CLICKED, NULL);

    lv_obj_t *snap_cfg_label = lv_label_create(snap_cfg_btn);
    jz_lv_apply_style_by_name(snap_cfg_label, "SNAP_CFG_LABEL", ui_face_jpeginfo_snap_style_d,
                              JZ_LV_ARRAY_SIZE(ui_face_jpeginfo_snap_style_d));
    lv_obj_center(snap_cfg_label);

    /* Start/stop capture toggle button */
    snap_btn = lv_btn_create(control_button_row);
    jz_lv_apply_style_by_name(snap_btn, "SNAP_BTN", ui_face_jpeginfo_snap_style_d,
                              JZ_LV_ARRAY_SIZE(ui_face_jpeginfo_snap_style_d));
    lv_obj_set_style_bg_color(snap_btn, lv_color_hex(UI_FACE_JPEGINFO_SNAP_TOP_BAR_BTN), LV_STATE_PRESSED);
    lv_obj_add_event_cb(snap_btn, snap_btn_cb, LV_EVENT_CLICKED, NULL);

    lv_obj_t *toggle_label = lv_label_create(snap_btn);
    jz_lv_apply_style_by_name(toggle_label, "SNAP_START_LABEL", ui_face_jpeginfo_snap_style_d,
                              JZ_LV_ARRAY_SIZE(ui_face_jpeginfo_snap_style_d));
    lv_obj_center(toggle_label);
    update_snap_btn_status(im_face_jpeginfo_is_saving());

    return snap_tab;
}

static bool im_lv_is_leap_year(int year)
{
    return ((year % 4 == 0 && year % 100 != 0) || (year % 400 == 0));
}

static int get_days_in_month(int year, int month)
{
    // clang-format off
    switch (month) {
    case 1:
    case 3:
    case 5:
    case 7:
    case 8:
    case 10:
    case 12:
        return 31;
    case 4:
    case 6:
    case 9:
    case 11:
        return 30;
    case 2:
        return im_lv_is_leap_year(year) ? 29 : 28;
    default:
        return 30;
    }
    // clang-format on
}

/**
 * @brief Keep the selected day valid when the user changes year or month.
 * @param e Dropdown event carrying the shared time picker context.
 */
static void search_month_changed_cb(lv_event_t *e)
{
    search_time_picker_t *picker = lv_event_get_user_data(e);

    picker->date.year = UI_FACE_JPEGINFO_YEAR_MIN + lv_dropdown_get_selected(picker->year_dropdown);
    picker->date.month = lv_dropdown_get_selected(picker->month_dropdown) + 1;
    int days = get_days_in_month(picker->date.year, picker->date.month);
    if (picker->date.day > days) {
        picker->date.day = days;
    }

    lv_calendar_set_showed_date(picker->calendar, picker->date.year, picker->date.month);
    lv_calendar_set_highlighted_dates(picker->calendar, &picker->date, 1);
}

/**
 * @brief Highlight a clicked date without changing the search field yet.
 * @param e Calendar event bubbled from its day button matrix.
 */
static void search_date_changed_cb(lv_event_t *e)
{
    search_time_picker_t *picker = lv_event_get_user_data(e);
    lv_calendar_date_t date;

    if (lv_calendar_get_pressed_date(lv_event_get_current_target(e), &date) == LV_RES_OK) {
        picker->date = date;
        lv_calendar_set_highlighted_dates(picker->calendar, &picker->date, 1);
    }
}

/**
 * @brief Select an hour from the fixed 24-hour button matrix.
 * @param e Hour selection event carrying the shared time picker context.
 */
static void search_hour_changed_cb(lv_event_t *e)
{
    search_time_picker_t *picker = lv_event_get_user_data(e);
    uint16_t hour = lv_btnmatrix_get_selected_btn(lv_event_get_target(e));

    if (hour < 24) {
        picker->hour = hour;
    }
}

/**
 * @brief Clear the active modal reference when LVGL deletes its object tree.
 * @param e Overlay deletion event carrying the static time picker context.
 */
static void search_time_picker_delete_cb(lv_event_t *e)
{
    search_time_picker_t *picker = lv_event_get_user_data(e);

    picker->overlay = NULL;
    picker->ta = NULL;
}

static void parse_ta_time_to_range(lv_obj_t *ta, search_time_range_t *range)
{
    if (ta == NULL || !lv_obj_is_valid(ta) || range == NULL) {
        IM_LOGE("param is invalid\n");
        return;
    }

    memset(range, 0, sizeof(search_time_range_t));

    const char *text = lv_textarea_get_text(ta);
    if (text == NULL || strlen(text) == 0) {
        return;
    }

    sscanf(text, "%d-%d-%d-%d", &range->year, &range->month, &range->day, &range->hour);

    if (range->month < 1 || range->month > 12)
        range->month = 0;
    if (range->day < 1 || range->day > 31)
        range->day = 0;
    if (range->hour < 0 || range->hour > 23)
        range->hour = 0;
}

static int search_range_to_date(const search_time_range_t *range)
{
    if (!range || range->year <= 0 || range->month <= 0 || range->day <= 0) {
        return -1;
    }

    return range->year * 10000 + range->month * 100 + range->day;
}

static void search_update_result_label(const im_face_jpeginfo_message_t *msg)
{
    char text[160];

    if (!search_result_label || !lv_obj_is_valid(search_result_label) || !msg) {
        return;
    }

    if (msg->status < 0) {
        lv_label_set_text(search_result_label, UI_FACE_JPEGINFO_SEARCH_FAILED);
        return;
    }

    if (msg->is_delete) {
        snprintf(text,
                 sizeof(text),
                 UI_FACE_JPEGINFO_SEARCH_DELETE_FMT,
                 (unsigned int)msg->delete_count,
                 (unsigned int)msg->fail_count);
    } else {
        snprintf(text,
                 sizeof(text),
                 UI_FACE_JPEGINFO_SEARCH_RESULT_FMT,
                 (unsigned int)msg->total_count,
                 (unsigned int)msg->jpeg_count,
                 (unsigned int)msg->nv12_count);
    }

    lv_label_set_text(search_result_label, text);
}

static void face_jpeginfo_snap_ui_handler(const im_hmi_msg_t *msg)
{
    const im_face_jpeginfo_message_t *payload;

    if (!msg) {
        return;
    }

    if (msg->cmd == IM_FACE_JPEGINFO_CMD_SAVING_RESULT) {
        if (msg->data == NULL || msg->len < sizeof(im_face_jpeginfo_message_t)) {
            IM_LOGE("face jpeginfo saving result payload is invalid\n");
            return;
        }
        payload = (const im_face_jpeginfo_message_t *)msg->data;
        /* The HMI task must serialize all widget changes with the GUI loop. */
        lv_port_lvgl_mutex_lock();
        update_snap_btn_status(payload->is_saving);
        if (payload->status < 0) {
            IM_LOGE("face jpeginfo saving request failed\n");
            show_snap_fail_toast();
        }
        lv_port_lvgl_mutex_unlock();
        return;
    }

    if (msg->cmd == IM_FACE_JPEGINFO_CMD_SNAP_DONE) {
        if (msg->data != NULL && msg->len >= sizeof(im_face_jpeginfo_message_t)) {
            payload = (const im_face_jpeginfo_message_t *)msg->data;
            IM_LOGI("face jpeginfo snap done, saved_count:%u\n",
                        (unsigned int)payload->total_count);
        } else {
            IM_LOGI("face jpeginfo snap done\n");
        }
        lv_port_lvgl_mutex_lock();
        update_snap_btn_status(0);
        lv_port_lvgl_mutex_unlock();
        return;
    }

    if (msg->cmd != IM_FACE_JPEGINFO_CMD_PIC_OP_RESULT) {
        return;
    }

    if (msg->data == NULL || msg->len < sizeof(im_face_jpeginfo_message_t)) {
        IM_LOGE("face jpeginfo pic op result payload is invalid\n");
        return;
    }
    payload = (const im_face_jpeginfo_message_t *)msg->data;

    lv_port_lvgl_mutex_lock();
    update_snap_btn_status(0);
    search_update_result_label(payload);
    lv_port_lvgl_mutex_unlock();
}

/* Register the face capture page's HMI UI handler (business -> UI direction). */
int im_ui_face_jpeginfo_hmi_register(void)
{
    return im_hmi_register_ui_handler(IM_HMI_TYPE_FACE_JPEGINFO,
                                      face_jpeginfo_snap_ui_handler,
                                      "face_jpeginfo_snap_ui");
}

/**
 * @brief Read the selected interval and reject invalid or reversed times.
 * @param payload Receives the dates and hours only when the interval is valid.
 * @return 0 on success, negative on invalid input; reversed times show a toast.
 */
static int read_search_time_range(im_face_jpeginfo_message_t *payload)
{
    search_time_range_t start = {0};
    search_time_range_t end = {0};
    int start_date;
    int end_date;

    parse_ta_time_to_range(start_time_ta, &start);
    parse_ta_time_to_range(end_time_ta, &end);
    start_date = search_range_to_date(&start);
    end_date = search_range_to_date(&end);
    if (start_date < 0 || end_date < 0) {
        IM_LOGE("invalid search date range\n");
        return -1;
    }
    /* Queries and deletions must use the interval shown in the time fields. */
    if ((uint64_t)(uint32_t)start_date * 100U + (uint32_t)start.hour >
        (uint64_t)(uint32_t)end_date * 100U + (uint32_t)end.hour) {
        show_snap_toast(UI_FACE_JPEGINFO_SEARCH_TIME_ORDER_ERROR);
        return -1;
    }

    payload->start_date = (uint32_t)start_date;
    payload->end_date = (uint32_t)end_date;
    payload->start_hour = (uint8_t)start.hour;
    payload->end_hour = (uint8_t)end.hour;
    return 0;
}

static int search_send_request(im_face_jpeginfo_cmd_t type)
{
    im_face_jpeginfo_message_t payload = {0};
    uint16_t search_type = UI_FACE_JPEGINFO_SEARCH_TYPE_ALL_IDX;

    if (read_search_time_range(&payload) < 0) {
        return -1;
    }

    if (search_pic_type_dropdown && lv_obj_is_valid(search_pic_type_dropdown)) {
        search_type = lv_dropdown_get_selected(search_pic_type_dropdown);
    }

    if (search_path_dropdown && lv_obj_is_valid(search_path_dropdown)) {
        payload.save_path = (uint8_t)lv_dropdown_get_selected(search_path_dropdown);
    }

    payload.search_pic_type = (uint8_t)search_type;
    if (im_face_jpeginfo_send_service_msg(type, &payload) < 0) {
        IM_LOGE("send face jpeginfo pic search msg failed\n");
        return -1;
    }

    return 0;
}

static void delete_dialog_overlay_delete_cb(lv_event_t *e)
{
    (void)e;
    delete_dialog_overlay = NULL;
}

static void delete_confirm_cb(lv_event_t *e)
{
    (void)e;

    if (search_send_request(IM_FACE_JPEGINFO_CMD_DELETE_PIC) < 0) {
        if (search_result_label && lv_obj_is_valid(search_result_label)) {
            lv_label_set_text(search_result_label, UI_FACE_JPEGINFO_SEARCH_FAILED);
        }
    } else if (search_result_label && lv_obj_is_valid(search_result_label)) {
        lv_label_set_text(search_result_label, UI_FACE_JPEGINFO_SEARCH_DOING);
    }
}

static void create_delete_confirm_dialog(void)
{
    jz_popup_item_t delete_popup_items[] = {
        JZ_POPUP_LABEL(NULL, UI_FACE_JPEGINFO_DELETE_CONFIRM_MESSAGE, NULL, NULL),
        JZ_POPUP_BUTTON(NULL, UI_FACE_BUTTON_CANCEL, NULL, NULL),
        JZ_POPUP_BUTTON(NULL, UI_FACE_BUTTON_OK, delete_confirm_cb, NULL),
    };

    if (delete_dialog_overlay && lv_obj_is_valid(delete_dialog_overlay)) {
        return;
    }

    delete_dialog_overlay = lv_obj_create(lv_layer_top());
    lv_obj_add_event_cb(delete_dialog_overlay, delete_dialog_overlay_delete_cb, LV_EVENT_DELETE, NULL);
    lv_obj_set_size(delete_dialog_overlay, LV_HOR_RES, LV_VER_RES);
    lv_obj_set_style_bg_color(delete_dialog_overlay, lv_color_hex(0x000000), LV_PART_MAIN);
    lv_obj_set_style_bg_opa(delete_dialog_overlay, LV_OPA_60, LV_PART_MAIN);
    lv_obj_set_style_border_width(delete_dialog_overlay, 0, LV_PART_MAIN);
    lv_obj_set_style_radius(delete_dialog_overlay, 0, LV_PART_MAIN);
    lv_obj_set_style_pad_all(delete_dialog_overlay, 0, LV_PART_MAIN);
    lv_obj_clear_flag(delete_dialog_overlay, LV_OBJ_FLAG_SCROLLABLE);

    lv_obj_t *dialog = jz_lv_popup_create(delete_dialog_overlay,
                                         UI_FACE_JPEGINFO_DELETE_CONFIRM_TITLE,
                                         delete_popup_items,
                                         JZ_LV_ARRAY_SIZE(delete_popup_items));
    if (dialog == NULL) {
        lv_obj_del(delete_dialog_overlay);
        return;
    }

    lv_obj_set_width(dialog, UI_LCD_WIDTH - 100);
    lv_obj_set_style_bg_color(dialog, lv_color_hex(0xFFFFFF), 0);
    lv_obj_set_style_bg_opa(dialog, LV_OPA_COVER, 0);
    lv_obj_set_style_text_color(dialog, lv_color_hex(0x333333), 0);
    lv_obj_set_style_text_font(dialog, &jz_ui_font_16, 0);
    lv_obj_set_style_border_color(dialog, lv_color_hex(0xCCCCCC), 0);
    lv_obj_set_style_border_width(dialog, 1, 0);
    lv_obj_set_style_radius(dialog, 8, 0);
    lv_obj_set_style_pad_all(dialog, 24, 0);
    lv_obj_set_style_pad_row(dialog, 16, 0);
    lv_obj_set_style_shadow_width(dialog, 0, 0);
    lv_obj_center(dialog);

    lv_obj_t *buttons = lv_obj_get_child(dialog, -1);
    lv_obj_set_width(buttons, LV_PCT(100));
    lv_obj_set_style_pad_all(buttons, 0, 0);
    lv_obj_set_style_pad_column(buttons, 12, 0);
    for (uint32_t i = 0; i < lv_obj_get_child_cnt(buttons); i++) {
        lv_obj_t *button = lv_obj_get_child(buttons, i);
        lv_obj_set_size(button, LV_PCT(48), 48);
        lv_obj_set_style_pad_all(button, 0, 0);
        lv_obj_set_style_radius(button, 8, 0);
        lv_obj_set_style_shadow_width(button, 0, 0);
        lv_obj_set_style_border_width(button, 1, 0);
        lv_obj_set_style_border_color(button, lv_color_hex(0xCCCCCC), 0);
        lv_obj_set_style_bg_color(button, lv_color_hex(i == 0 ? 0xFFFFFF : UI_FACE_JPEGINFO_SNAP_START_BG), 0);
        lv_obj_set_style_bg_opa(button, LV_OPA_COVER, 0);
        lv_obj_set_style_text_color(lv_obj_get_child(button, 0), lv_color_hex(i == 0 ? 0x333333 : 0xFFFFFF), 0);
    }
}

static void search_btn_event_cb(lv_event_t *e)
{
    (void)e;

    if (search_send_request(IM_FACE_JPEGINFO_CMD_SEARCH_PIC) < 0) {
        if (search_result_label && lv_obj_is_valid(search_result_label)) {
            lv_label_set_text(search_result_label, UI_FACE_JPEGINFO_SEARCH_FAILED);
        }
    } else if (search_result_label && lv_obj_is_valid(search_result_label)) {
        lv_label_set_text(search_result_label, UI_FACE_JPEGINFO_SEARCH_DOING);
    }
}

static void del_btn_event_cb(lv_event_t *e)
{
    im_face_jpeginfo_message_t payload = {0};

    (void)e;

    if (read_search_time_range(&payload) < 0) {
        return;
    }
    create_delete_confirm_dialog();
}

/**
 * @brief Commit the selected date and hour to the active search field.
 * @param e Confirm click carrying the shared time picker context.
 */
static void confirm_search_time_cb(lv_event_t *e)
{
    search_time_picker_t *picker = lv_event_get_user_data(e);
    char text[20];

    snprintf(text, sizeof(text), "%04u-%02u-%02u-%02u",
             (unsigned int)picker->date.year, (unsigned int)picker->date.month,
             (unsigned int)picker->date.day, (unsigned int)picker->hour);
    lv_textarea_set_text(picker->ta, text);
    lv_obj_del(picker->overlay);
}

/**
 * @brief Discard time editing without changing the active search field.
 * @param e Cancel click carrying the shared time picker context.
 */
static void cancel_search_time_cb(lv_event_t *e)
{
    search_time_picker_t *picker = lv_event_get_user_data(e);

    lv_obj_del(picker->overlay);
}

/**
 * @brief Open the date and hour selector for either search time field.
 * @param e Text field click; selected values are committed only on confirmation.
 */
static void select_search_time_cb(lv_event_t *e)
{
    static const char *day_names[] = UI_FACE_JPEGINFO_CALENDAR_DAY_NAMES;
    static const char *hour_map[] = {
        "00", "01", "02", "03", "04", "05", "\n",
        "06", "07", "08", "09", "10", "11", "\n",
        "12", "13", "14", "15", "16", "17", "\n",
        "18", "19", "20", "21", "22", "23", ""
    };
    lv_obj_t *ta = lv_event_get_target(e);
    search_time_range_t value = {0};
    const char *text = lv_textarea_get_text(ta);
    char year_options[(UI_FACE_JPEGINFO_YEAR_MAX - UI_FACE_JPEGINFO_YEAR_MIN + 1) * 5 + 1];
    char *year_option = year_options;

    if (text && text[0]) {
        sscanf(text, "%d-%d-%d-%d", &value.year, &value.month, &value.day, &value.hour);
    }
    if (value.year < UI_FACE_JPEGINFO_YEAR_MIN || value.year > UI_FACE_JPEGINFO_YEAR_MAX) {
        value.year = UI_FACE_JPEGINFO_YEAR_MIN;
    }
    if (value.month < 1 || value.month > 12) {
        value.month = 1;
    }
    if (value.day < 1 || value.day > get_days_in_month(value.year, value.month)) {
        value.day = 1;
    }
    if (value.hour < 0 || value.hour > 23) {
        value.hour = 0;
    }

    if (time_picker.overlay) {
        lv_obj_del(time_picker.overlay);
    }
    time_picker.ta = ta;
    time_picker.date.year = value.year;
    time_picker.date.month = value.month;
    time_picker.date.day = value.day;
    time_picker.hour = value.hour;

    time_picker.overlay = lv_obj_create(lv_layer_top());
    lv_obj_add_event_cb(time_picker.overlay, search_time_picker_delete_cb, LV_EVENT_DELETE, &time_picker);
    lv_obj_set_size(time_picker.overlay, UI_LCD_WIDTH, UI_LCD_HEIGHT);
    lv_obj_set_style_bg_color(time_picker.overlay, lv_color_hex(0x000000), 0);
    lv_obj_set_style_bg_opa(time_picker.overlay, LV_OPA_60, 0);
    lv_obj_set_style_border_width(time_picker.overlay, 0, 0);
    lv_obj_set_style_radius(time_picker.overlay, 0, 0);
    lv_obj_set_style_pad_all(time_picker.overlay, 0, 0);
    lv_obj_clear_flag(time_picker.overlay, LV_OBJ_FLAG_SCROLLABLE);

    lv_obj_t *card = lv_obj_create(time_picker.overlay);
    jz_lv_apply_style_by_name(card, "TIME_PICKER", ui_face_jpeginfo_pic_search_style_d,
                              JZ_LV_ARRAY_SIZE(ui_face_jpeginfo_pic_search_style_d));
    lv_obj_clear_flag(card, LV_OBJ_FLAG_SCROLLABLE);

    lv_obj_t *title = lv_label_create(card);
    lv_label_set_text_static(title, ta == start_time_ta ? UI_FACE_JPEGINFO_SEARCH_START_TIME : UI_FACE_JPEGINFO_SEARCH_END_TIME);

    lv_obj_t *header = lv_obj_create(card);
    jz_lv_apply_style_by_name(header, "TIME_PICKER_HEADER", ui_face_jpeginfo_pic_search_style_d,
                              JZ_LV_ARRAY_SIZE(ui_face_jpeginfo_pic_search_style_d));
    lv_obj_set_flex_align(header, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_clear_flag(header, LV_OBJ_FLAG_SCROLLABLE);

    /* The application owns the selectable year range and its dropdown mapping. */
    for (int year = UI_FACE_JPEGINFO_YEAR_MIN; year <= UI_FACE_JPEGINFO_YEAR_MAX; year++) {
        year_option += sprintf(year_option, "%04d\n", year);
    }
    year_option[-1] = '\0';
    time_picker.year_dropdown = lv_dropdown_create(header);
    lv_dropdown_set_options(time_picker.year_dropdown, year_options);
    lv_dropdown_set_selected(time_picker.year_dropdown, value.year - UI_FACE_JPEGINFO_YEAR_MIN);
    lv_obj_t *year_label = lv_label_create(header);
    lv_label_set_text_static(year_label, UI_SETTING_TIME_YEAR);

    time_picker.month_dropdown = lv_dropdown_create(header);
    lv_dropdown_set_options_static(time_picker.month_dropdown,
                                  "01\n02\n03\n04\n05\n06\n07\n08\n09\n10\n11\n12");
    lv_dropdown_set_selected(time_picker.month_dropdown, value.month - 1);
    lv_obj_t *month_label = lv_label_create(header);
    lv_label_set_text_static(month_label, UI_SETTING_TIME_MONTH);

    lv_obj_t *dropdowns[] = {time_picker.year_dropdown, time_picker.month_dropdown};
    for (uint32_t i = 0; i < JZ_LV_ARRAY_SIZE(dropdowns); i++) {
        jz_lv_apply_style_by_name(dropdowns[i], "TIME_PICKER_DROPDOWN", ui_face_jpeginfo_pic_search_style_d,
                                  JZ_LV_ARRAY_SIZE(ui_face_jpeginfo_pic_search_style_d));
        lv_obj_t *list = lv_dropdown_get_list(dropdowns[i]);
        lv_obj_set_style_text_font(list, &jz_ui_font_16, 0);
        lv_obj_set_style_text_line_space(list, 24, 0);
        lv_obj_set_style_max_height(list, 260, 0);
        lv_obj_set_style_bg_color(list, lv_color_hex(UI_FACE_JPEGINFO_SNAP_BTN_BG), LV_PART_SELECTED);
        lv_obj_add_event_cb(dropdowns[i], search_month_changed_cb, LV_EVENT_VALUE_CHANGED, &time_picker);
    }

    time_picker.calendar = lv_calendar_create(card);
    jz_lv_apply_style_by_name(time_picker.calendar, "TIME_PICKER_CALENDAR", ui_face_jpeginfo_pic_search_style_d,
                              JZ_LV_ARRAY_SIZE(ui_face_jpeginfo_pic_search_style_d));
    lv_calendar_set_day_names(time_picker.calendar, day_names);
    /* Year zero keeps the today marker outside the selectable date range. */
    lv_calendar_set_today_date(time_picker.calendar, 0, 1, 1);
    lv_calendar_set_showed_date(time_picker.calendar, value.year, value.month);
    lv_calendar_set_highlighted_dates(time_picker.calendar, &time_picker.date, 1);
    lv_obj_add_event_cb(time_picker.calendar, search_date_changed_cb, LV_EVENT_VALUE_CHANGED, &time_picker);
    lv_obj_t *days = lv_calendar_get_btnmatrix(time_picker.calendar);
    lv_obj_set_style_pad_all(days, 0, 0);
    lv_obj_set_style_pad_gap(days, 0, 0);
    lv_obj_set_style_text_font(days, &jz_ui_font_16, LV_PART_ITEMS);
    lv_obj_set_style_shadow_width(days, 0, LV_PART_ITEMS);

    lv_obj_t *hour_label = lv_label_create(card);
    lv_label_set_text_static(hour_label, UI_SETTING_TIME_HOUR);
    lv_obj_t *hours = lv_btnmatrix_create(card);
    lv_btnmatrix_set_map(hours, hour_map);
    lv_obj_set_size(hours, LV_PCT(100), 210);
    lv_obj_set_style_pad_all(hours, 0, 0);
    lv_obj_set_style_pad_gap(hours, 6, 0);
    lv_obj_set_style_border_width(hours, 0, 0);
    lv_obj_set_style_bg_opa(hours, LV_OPA_TRANSP, 0);
    lv_obj_set_style_text_font(hours, &jz_ui_font_16, LV_PART_ITEMS);
    lv_obj_set_style_bg_color(hours, lv_color_hex(0xF3F9FA), LV_PART_ITEMS);
    lv_obj_set_style_bg_opa(hours, LV_OPA_COVER, LV_PART_ITEMS);
    lv_obj_set_style_border_width(hours, 1, LV_PART_ITEMS);
    lv_obj_set_style_border_color(hours, lv_color_hex(0xCCCCCC), LV_PART_ITEMS);
    lv_obj_set_style_radius(hours, 8, LV_PART_ITEMS);
    lv_obj_set_style_shadow_width(hours, 0, LV_PART_ITEMS);
    lv_obj_set_style_bg_color(hours, lv_color_hex(UI_FACE_JPEGINFO_SNAP_BTN_BG), LV_PART_ITEMS | LV_STATE_CHECKED);
    lv_obj_set_style_text_color(hours, lv_color_white(), LV_PART_ITEMS | LV_STATE_CHECKED);
    lv_btnmatrix_set_btn_ctrl_all(hours, LV_BTNMATRIX_CTRL_CHECKABLE | LV_BTNMATRIX_CTRL_CLICK_TRIG | LV_BTNMATRIX_CTRL_NO_REPEAT);
    lv_btnmatrix_set_one_checked(hours, true);
    lv_btnmatrix_set_btn_ctrl(hours, value.hour, LV_BTNMATRIX_CTRL_CHECKED);
    lv_obj_add_event_cb(hours, search_hour_changed_cb, LV_EVENT_VALUE_CHANGED, &time_picker);

    lv_obj_t *buttons = lv_obj_create(card);
    jz_lv_apply_style_by_name(buttons, "TIME_PICKER_BUTTONS", ui_face_jpeginfo_pic_search_style_d,
                              JZ_LV_ARRAY_SIZE(ui_face_jpeginfo_pic_search_style_d));
    lv_obj_set_flex_align(buttons, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_clear_flag(buttons, LV_OBJ_FLAG_SCROLLABLE);

    lv_obj_t *cancel_btn = lv_btn_create(buttons);
    jz_lv_apply_style_by_name(cancel_btn, "TIME_PICKER_BUTTON", ui_face_jpeginfo_pic_search_style_d,
                              JZ_LV_ARRAY_SIZE(ui_face_jpeginfo_pic_search_style_d));
    lv_obj_set_style_bg_color(cancel_btn, lv_color_hex(0xFFFFFF), 0);
    lv_obj_set_style_text_color(cancel_btn, lv_color_hex(0x333333), 0);
    lv_obj_set_style_border_width(cancel_btn, 1, 0);
    lv_obj_set_style_border_color(cancel_btn, lv_color_hex(0xCCCCCC), 0);
    lv_obj_add_event_cb(cancel_btn, cancel_search_time_cb, LV_EVENT_CLICKED, &time_picker);

    lv_obj_t *cancel_label = lv_label_create(cancel_btn);
    lv_label_set_text_static(cancel_label, UI_FACE_BUTTON_CANCEL);
    lv_obj_center(cancel_label);

    lv_obj_t *ok_btn = lv_btn_create(buttons);
    jz_lv_apply_style_by_name(ok_btn, "TIME_PICKER_BUTTON", ui_face_jpeginfo_pic_search_style_d,
                              JZ_LV_ARRAY_SIZE(ui_face_jpeginfo_pic_search_style_d));
    lv_obj_add_event_cb(ok_btn, confirm_search_time_cb, LV_EVENT_CLICKED, &time_picker);

    lv_obj_t *ok_label = lv_label_create(ok_btn);
    lv_label_set_text_static(ok_label, UI_FACE_BUTTON_OK);
    lv_obj_center(ok_label);
}

static void face_jpeginfo_pic_search_create(lv_obj_t *parent)
{
    char time[64] = {0};
#ifdef CONFIG_TIME_SERVICE
    struct tm current_tm;

    if (im_time_get_local_tm(&current_tm) == IM_OK) {
        snprintf(time, sizeof(time), "%04d-%02d-%02d-%02d", current_tm.tm_year + 1900, current_tm.tm_mon + 1,
                 current_tm.tm_mday, current_tm.tm_hour);
    }
#endif
    search_container = lv_obj_create(parent);
    jz_lv_apply_style_by_name(search_container, "FACE_JPEGINFO_SEARCH_CON", ui_face_jpeginfo_pic_search_style_d,
                              JZ_LV_ARRAY_SIZE(ui_face_jpeginfo_pic_search_style_d));
    lv_obj_set_flex_align(search_container, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER);
    lv_obj_clear_flag(search_container, LV_OBJ_FLAG_SCROLLABLE);

    search_path_dropdown = create_snap_dropdown_row(search_container,
                                                    UI_FACE_JPEGINFO_SNAP_PATH,
                                                    UI_FACE_JPEGINFO_SEARCH_PATH_OPTIONS,
                                                    1);
    search_pic_type_dropdown = create_snap_dropdown_row(search_container,
                                                        UI_FACE_JPEGINFO_SNAP_TYPE,
                                                        UI_FACE_JPEGINFO_SEARCH_TYPE_OPTIONS,
                                                        UI_FACE_JPEGINFO_SEARCH_TYPE_ALL_IDX);

    lv_obj_t *start_container = lv_obj_create(search_container);
    jz_lv_apply_style_by_name(start_container, "SER_TIME_CONTAINER", ui_face_jpeginfo_pic_search_style_d,
                              JZ_LV_ARRAY_SIZE(ui_face_jpeginfo_pic_search_style_d));
    lv_obj_set_flex_align(start_container, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_clear_flag(start_container, LV_OBJ_FLAG_SCROLLABLE);

    lv_obj_t *start_label = lv_label_create(start_container);
    jz_lv_apply_style_by_name(start_label, "START_TIME_LABEL", ui_face_jpeginfo_pic_search_style_d,
                              JZ_LV_ARRAY_SIZE(ui_face_jpeginfo_pic_search_style_d));

    start_time_ta = lv_textarea_create(start_container);
    if (time[0] != '\0') {
        lv_textarea_set_text(start_time_ta, time);
    } else {
        lv_textarea_set_placeholder_text(start_time_ta, UI_FACE_JPEGINFO_SEARCH_START_TIME);
    }
    lv_textarea_set_one_line(start_time_ta, true);
    jz_lv_apply_style_by_name(start_time_ta, "TIME_RANGE_TA", ui_face_jpeginfo_pic_search_style_d,
                              JZ_LV_ARRAY_SIZE(ui_face_jpeginfo_pic_search_style_d));
    lv_obj_add_event_cb(start_time_ta, select_search_time_cb, LV_EVENT_CLICKED, NULL);

    lv_obj_t *end_container = lv_obj_create(search_container);
    jz_lv_apply_style_by_name(end_container, "SER_TIME_CONTAINER", ui_face_jpeginfo_pic_search_style_d,
                              JZ_LV_ARRAY_SIZE(ui_face_jpeginfo_pic_search_style_d));
    lv_obj_set_flex_align(end_container, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_clear_flag(end_container, LV_OBJ_FLAG_SCROLLABLE);

    lv_obj_t *end_label = lv_label_create(end_container);
    jz_lv_apply_style_by_name(end_label, "END_TIME_LABEL", ui_face_jpeginfo_pic_search_style_d,
                              JZ_LV_ARRAY_SIZE(ui_face_jpeginfo_pic_search_style_d));

    end_time_ta = lv_textarea_create(end_container);
    if (time[0] != '\0') {
        lv_textarea_set_text(end_time_ta, time);
    } else {
        lv_textarea_set_placeholder_text(end_time_ta, UI_FACE_JPEGINFO_SEARCH_END_TIME);
    }
    lv_textarea_set_one_line(end_time_ta, true);
    jz_lv_apply_style_by_name(end_time_ta, "TIME_RANGE_TA", ui_face_jpeginfo_pic_search_style_d,
                              JZ_LV_ARRAY_SIZE(ui_face_jpeginfo_pic_search_style_d));
    lv_obj_add_event_cb(end_time_ta, select_search_time_cb, LV_EVENT_CLICKED, NULL);

    lv_obj_t *search_btn_container = lv_obj_create(search_container);
    jz_lv_apply_style_by_name(search_btn_container, "SER_BTN_CONTAINER", ui_face_jpeginfo_pic_search_style_d,
                              JZ_LV_ARRAY_SIZE(ui_face_jpeginfo_pic_search_style_d));
    lv_obj_set_flex_align(search_btn_container, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_clear_flag(search_btn_container, LV_OBJ_FLAG_SCROLLABLE);

    lv_obj_t *del_btn = lv_btn_create(search_btn_container);
    jz_lv_apply_style_by_name(del_btn, "SER_BTN", ui_face_jpeginfo_pic_search_style_d,
                              JZ_LV_ARRAY_SIZE(ui_face_jpeginfo_pic_search_style_d));
    lv_obj_set_style_bg_color(del_btn, lv_color_hex(0xFFF4F4), 0);
    lv_obj_set_style_text_color(del_btn, lv_color_hex(UI_FACE_JPEGINFO_SNAP_START_BG), 0);
    lv_obj_set_style_border_width(del_btn, 1, 0);
    lv_obj_set_style_border_color(del_btn, lv_color_hex(UI_FACE_JPEGINFO_SNAP_START_BG), 0);
    lv_obj_add_event_cb(del_btn, del_btn_event_cb, LV_EVENT_CLICKED, parent);

    lv_obj_t *del_label = lv_label_create(del_btn);
    jz_lv_apply_style_by_name(del_label, "DEL_LABEL", ui_face_jpeginfo_pic_search_style_d,
                              JZ_LV_ARRAY_SIZE(ui_face_jpeginfo_pic_search_style_d));
    lv_obj_center(del_label);

    lv_obj_t *search_btn = lv_btn_create(search_btn_container);
    jz_lv_apply_style_by_name(search_btn, "SER_BTN", ui_face_jpeginfo_pic_search_style_d,
                              JZ_LV_ARRAY_SIZE(ui_face_jpeginfo_pic_search_style_d));
    lv_obj_set_style_bg_color(search_btn, lv_color_hex(UI_FACE_JPEGINFO_SNAP_TOP_BAR_BTN), LV_STATE_PRESSED);
    lv_obj_add_event_cb(search_btn, search_btn_event_cb, LV_EVENT_CLICKED, parent);

    lv_obj_t *search_label = lv_label_create(search_btn);
    jz_lv_apply_style_by_name(search_label, "SER_LABEL", ui_face_jpeginfo_pic_search_style_d,
                              JZ_LV_ARRAY_SIZE(ui_face_jpeginfo_pic_search_style_d));
    lv_obj_center(search_label);
}

static lv_obj_t *create_pic_search_tab(lv_obj_t *tabview)
{
    lv_obj_t *pic_search_tab = lv_tabview_add_tab(tabview, UI_FACE_JPEGINFO_PIC_SEARCH_TAB_TITLE);
    jz_lv_apply_style_by_name(pic_search_tab, "PIC_SEARCH_TAB", ui_face_jpeginfo_pic_search_style_d,
                              JZ_LV_ARRAY_SIZE(ui_face_jpeginfo_pic_search_style_d));
    lv_obj_set_flex_align(pic_search_tab, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START);

    /* Add the time selection and search area */
    face_jpeginfo_pic_search_create(pic_search_tab);

    lv_obj_t *file_list_section = lv_obj_create(pic_search_tab);
    jz_lv_apply_style_by_name(file_list_section, "FILE_LIST_SECTION", ui_face_jpeginfo_pic_search_style_d,
                              JZ_LV_ARRAY_SIZE(ui_face_jpeginfo_pic_search_style_d));
    lv_obj_set_flex_align(file_list_section, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER);

    lv_obj_t *file_label = lv_label_create(file_list_section);
    jz_lv_apply_style_by_name(file_label, "FILE_LIST_LABEL", ui_face_jpeginfo_pic_search_style_d,
                              JZ_LV_ARRAY_SIZE(ui_face_jpeginfo_pic_search_style_d));

    search_result_label = lv_label_create(file_list_section);
    jz_lv_apply_style_by_name(search_result_label, "SEARCH_RESULT_LABEL", ui_face_jpeginfo_pic_search_style_d,
                              JZ_LV_ARRAY_SIZE(ui_face_jpeginfo_pic_search_style_d));

    return pic_search_tab;
}

/* Create the capture page */
lv_obj_t *create_face_jpeginfo_snap(lv_obj_t *parent)
{
    face_jpeginfo_config = im_face_jpeginfo_cfg_get();

    /* Create the root container */
    lv_obj_t *main_container = lv_obj_create(parent);
    lv_obj_add_event_cb(main_container, snap_page_delete_cb, LV_EVENT_DELETE, NULL);
    jz_lv_apply_style_by_name(main_container, "MAIN_CONTAINER", ui_face_jpeginfo_snap_style_d,
                              JZ_LV_ARRAY_SIZE(ui_face_jpeginfo_snap_style_d));
    lv_obj_clear_flag(main_container, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_style_pad_row(main_container, 0, LV_STATE_DEFAULT);

    /* Create the top bar */
    lv_obj_t *top_bar = lv_obj_create(main_container);
    jz_lv_apply_style_by_name(top_bar, "TOP_BAR", ui_face_jpeginfo_snap_style_d, JZ_LV_ARRAY_SIZE(ui_face_jpeginfo_snap_style_d));
    lv_obj_clear_flag(top_bar, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_flex_align(top_bar, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);

    /* Create the back button */
    lv_obj_t *back_btn = lv_btn_create(top_bar);
    jz_lv_apply_style_by_name(back_btn, "TOP_BAR_BTN", ui_face_jpeginfo_snap_style_d,
                              JZ_LV_ARRAY_SIZE(ui_face_jpeginfo_snap_style_d));
    lv_obj_add_event_cb(back_btn, snap_back_callback, LV_EVENT_CLICKED, parent);

    /* Back button icon */
    lv_obj_t *back_icon = lv_label_create(back_btn);
    jz_lv_apply_style_by_name(back_icon, "TOP_BAR_ICON", ui_face_jpeginfo_snap_style_d,
                              JZ_LV_ARRAY_SIZE(ui_face_jpeginfo_snap_style_d));
    lv_obj_center(back_icon);

    /* Create the "capture" title */
    lv_obj_t *title_label = lv_label_create(top_bar);
    jz_lv_apply_style_by_name(title_label, "TOP_BAR_TITLE", ui_face_jpeginfo_snap_style_d,
                              JZ_LV_ARRAY_SIZE(ui_face_jpeginfo_snap_style_d));

    /* Create the tab view */
    lv_obj_t *tabview = lv_tabview_create(main_container, LV_DIR_TOP, 40);
    jz_lv_apply_style_by_name(tabview, "TABVIEW", ui_face_jpeginfo_snap_style_d, JZ_LV_ARRAY_SIZE(ui_face_jpeginfo_snap_style_d));
    lv_obj_add_event_cb(tabview, snap_tab_changed_cb, LV_EVENT_VALUE_CHANGED, NULL);
    lv_obj_t *tab_buttons = lv_tabview_get_tab_btns(tabview);
    lv_obj_set_style_bg_color(tab_buttons, lv_color_hex(0xF3F9FA), 0);
    lv_obj_set_style_text_color(tab_buttons, lv_color_hex(0x58757C), LV_PART_ITEMS);
    lv_obj_set_style_bg_color(tab_buttons, lv_color_hex(0xFFFFFF), LV_PART_ITEMS | LV_STATE_CHECKED);
    lv_obj_set_style_text_color(tab_buttons, lv_color_hex(UI_FACE_JPEGINFO_SNAP_TOP_BAR_BTN), LV_PART_ITEMS | LV_STATE_CHECKED);
    lv_obj_set_style_border_color(tab_buttons, lv_color_hex(UI_FACE_JPEGINFO_SNAP_BTN_BG), LV_PART_ITEMS | LV_STATE_CHECKED);
    lv_obj_set_style_border_width(tab_buttons, 3, LV_PART_ITEMS | LV_STATE_CHECKED);
    lv_obj_set_style_border_side(tab_buttons, LV_BORDER_SIDE_BOTTOM, LV_PART_ITEMS | LV_STATE_CHECKED);

    /* Create the capture page */
    create_snap_tab(tabview);

    /* Create the search page */
    create_pic_search_tab(tabview);

    /* A single non-interactive toast is owned by this page. */
    snap_fail_toast = lv_label_create(main_container);
    lv_label_set_text_static(snap_fail_toast, "");
    lv_obj_add_flag(snap_fail_toast, LV_OBJ_FLAG_IGNORE_LAYOUT | LV_OBJ_FLAG_HIDDEN);
    lv_obj_set_style_max_width(snap_fail_toast, UI_LCD_WIDTH - 40, 0);
    lv_obj_set_style_text_font(snap_fail_toast, &jz_ui_font_16, 0);
    lv_obj_set_style_text_color(snap_fail_toast, lv_color_hex(0xFFFFFF), 0);
    lv_obj_set_style_text_align(snap_fail_toast, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_set_style_bg_color(snap_fail_toast, lv_color_hex(0x333333), 0);
    lv_obj_set_style_bg_opa(snap_fail_toast, LV_OPA_COVER, 0);
    lv_obj_set_style_pad_all(snap_fail_toast, 12, 0);
    lv_obj_set_style_radius(snap_fail_toast, 8, 0);
    snap_fail_timer = lv_timer_create(snap_fail_timer_cb, UI_FACE_JPEGINFO_FAIL_TOAST_MS, NULL);
    if (snap_fail_timer) {
        lv_timer_pause(snap_fail_timer);
    }

    return main_container;
}
