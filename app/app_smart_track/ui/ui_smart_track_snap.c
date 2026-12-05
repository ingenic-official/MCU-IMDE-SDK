#include <stdint.h>
#include <stdbool.h>
#include <stdlib.h>
#include <stdio.h>
#include <string.h>
#include "im_log.h"

#ifdef CONFIG_TIME_SERVICE
#include <time.h>
#include "im_time_service.h"
#endif

#include "lvgl.h"
#include "jz_lvgl_widget.h"
#include "jz_lvgl_style.h"
#include "lv_port_lvgl_mutex.h"

#include "ui_language_smart_track.h"
#include "ui_common.h"
#include "ui_config.h"
#include "hmi_service.h"
#include "smart_track_cfg.h"
#include "smart_track_snap.h"
#include "smart_track_vf.h"
#include "ui_smart_track_snap.h"

#define UI_SMART_TRACK_SNAP_PATH_OPTIONS \
    UI_SMART_TRACK_SNAP_PATH_FLASH "\n"  \
    UI_SMART_TRACK_SNAP_PATH_SD_CARD

#define UI_SMART_TRACK_SNAP_TYPE_OPTIONS "JPEG\nNV12\nBOTH"

#define UI_SMART_TRACK_SEARCH_MODULE_OPTIONS UI_SMART_TRACK_SEARCH_MODULE_SMART_TRACK
#define UI_SMART_TRACK_SEARCH_TYPE_OPTIONS   UI_SMART_TRACK_SEARCH_TYPE_ALL "\nJPEG\nNV12"
#define UI_SMART_TRACK_SEARCH_TYPE_ALL_IDX   0

/* Chinese font declaration */
extern lv_font_t jz_ui_font_16;

/* Global object variables */
static lv_obj_t *keyboard = NULL;
static lv_obj_t *search_container = NULL;
static lv_obj_t *search_module_dropdown = NULL;
static lv_obj_t *search_pic_type_dropdown = NULL;
static lv_obj_t *search_result_label = NULL;
static lv_obj_t *start_time_ta = NULL;
static lv_obj_t *end_time_ta = NULL;

static lv_obj_t *snap_path_dropdown = NULL;
static lv_obj_t *pic_type_dropdown = NULL;
static lv_obj_t *smart_track_count_section = NULL;
static lv_obj_t *snap_btn = NULL;
static lv_obj_t *snap_fail_toast = NULL;
static lv_timer_t *snap_fail_timer = NULL;

/* Configuration */
static jz_smart_track_cfg_t *smart_track_config = NULL;
static bool is_save = false;

static void show_snap_toast(const char *text);
static void show_snap_failure_toast(void);
static void snap_fail_timer_cb(lv_timer_t *timer);
static void snap_page_delete_cb(lv_event_t *e);

typedef struct {
    int year;
    int month;
    int day;
    int hour;
} search_time_range_t;

/* Modal date and hour selector shared by the start and end search fields. */
typedef struct {
    lv_obj_t *overlay;
    lv_obj_t *ta;
    lv_obj_t *calendar;
    lv_obj_t *year_dropdown;
    lv_obj_t *month_dropdown;
    lv_calendar_date_t date;
    int hour;
} search_time_picker_t;

static search_time_picker_t g_search_time_picker;

#define SMART_TRACK_SEARCH_YEAR_MIN 1900
#define SMART_TRACK_SEARCH_YEAR_MAX 2099

// clang-format off
jz_lv_style_t ui_smart_track_snap_style_d[] = {
    {
        "MAIN_CONTAINER",
        {
            {JZ_LV_STYLE_SET_SIZE, {.width = UI_LCD_WIDTH, .height = UI_LCD_HEIGHT}},
            {JZ_LV_STYLE_FLEX_FLOW, {.flex_flow = LV_FLEX_FLOW_COLUMN}},
            {JZ_LV_STYLE_BG_COLOR, {.color = UI_SMART_TRACK_SNAP_BG_COLOR, .part = LV_PART_MAIN}},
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
            {JZ_LV_STYLE_BG_COLOR, {.color = UI_SMART_TRACK_SNAP_TOP_BAR, .part = LV_PART_MAIN}},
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
            {JZ_LV_STYLE_SET_TEXT, {.text = UI_SMART_TRACK_SNAP_TITLE}},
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
            {JZ_LV_STYLE_BG_COLOR, {.color = UI_SMART_TRACK_SNAP_BG_COLOR, .part = LV_PART_MAIN}},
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
            {JZ_LV_STYLE_BG_COLOR, {.color = UI_SMART_TRACK_SNAP_BG_COLOR, .part = LV_PART_MAIN}},
            {JZ_LV_STYLE_BORDER_WIDTH, {.num = 0, .part = LV_PART_MAIN}}
        },
        5
    },
    {
        "COUNT_SECTION",
        {
            {JZ_LV_STYLE_FLEX_FLOW, {.flex_flow = LV_FLEX_FLOW_ROW_WRAP}},
            {JZ_LV_STYLE_SET_SIZE, {.width = LV_PCT(100), .height = LV_SIZE_CONTENT}},
            {JZ_LV_STYLE_BG_OPA, {.opa = LV_OPA_TRANSP, .part = LV_PART_MAIN}},
            {JZ_LV_STYLE_BORDER_WIDTH, {.num = 0, .part = LV_PART_MAIN}},
            {JZ_LV_STYLE_PAD_ALL, {.num = 0, .part = LV_PART_MAIN}},
            {JZ_LV_STYLE_PAD_GAP, {.num = 16, .part = LV_PART_MAIN}},
            {JZ_LV_STYLE_PAD_ROW, {.num = 4, .part = LV_PART_MAIN}}
        },
        7
    },
    {
        "COUNT_LABEL",
        {
            {JZ_LV_STYLE_SET_TEXT, {.text = UI_SMART_TRACK_SNAP_COUNT}},
            {JZ_LV_STYLE_TEXT_FONT, {.font = &jz_ui_font_16, .part = LV_PART_MAIN}},
            {JZ_LV_STYLE_WIDTH_NUM, {.num = 96}},
            {JZ_LV_STYLE_TEXT_COLOR, {.color = 0x333333, .part = LV_PART_MAIN}}
        },
        4
    },
    {
        "COUNT_INPUT",
        {
            {JZ_LV_STYLE_SET_SIZE, {.width = 0, .height = 48}},
            {JZ_LV_STYLE_FLEX_GROW, {.num = 1}},
            {JZ_LV_STYLE_TEXT_FONT, {.font = &jz_ui_font_16, .part = LV_PART_MAIN}},
            {JZ_LV_STYLE_BG_COLOR, {.color = 0xFFFFFF, .part = LV_PART_MAIN}},
            {JZ_LV_STYLE_BORDER_WIDTH, {.num = 1, .part = LV_PART_MAIN}},
            {JZ_LV_STYLE_BORDER_COLOR, {.color = 0xCCCCCC, .part = LV_PART_MAIN}},
            {JZ_LV_STYLE_RADIUS, {.num = 8, .part = LV_PART_MAIN}},
            {JZ_LV_STYLE_PAD_ALL, {.num = 12, .part = LV_PART_MAIN}},
            {JZ_LV_STYLE_TEXT_ALIGN, {.align = {LV_TEXT_ALIGN_LEFT}, .part = LV_PART_MAIN}},
            {JZ_LV_STYLE_TEXT_COLOR, {.color = 0x333333, .part = LV_PART_MAIN}}
        },
        10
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
            {JZ_LV_STYLE_SET_SIZE, {.width = 0, .height = 48}},
            {JZ_LV_STYLE_FLEX_GROW, {.num = 1}},
            {JZ_LV_STYLE_BG_COLOR, {.color = UI_SMART_TRACK_SNAP_BTN_BG, .part = LV_PART_MAIN}},
            {JZ_LV_STYLE_RADIUS, {.num = 8, .part = LV_PART_MAIN}},
            {JZ_LV_STYLE_PAD_ALL, {.num = 0, .part = LV_PART_MAIN}},
            {JZ_LV_STYLE_SHADOW_WIDTH, {.num = 0, .part = LV_PART_MAIN}}
        },
        6
    },
    {
        "SNAP_CFG_LABEL",
        {
            {JZ_LV_STYLE_SET_TEXT, {.text = UI_SMART_TRACK_SNAP_CFG_BTN}},
            {JZ_LV_STYLE_TEXT_FONT, {.font = &jz_ui_font_16, .part = LV_PART_MAIN}},
            {JZ_LV_STYLE_TEXT_COLOR, {.color = 0x333333, .part = LV_PART_MAIN}}
        },
        3
    },
    {
        "SNAP_START_LABEL",
        {
            {JZ_LV_STYLE_SET_TEXT, {.text = UI_SMART_TRACK_SNAP_START_BTN}},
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
            {JZ_LV_STYLE_PAD_GAP, {.num = 16, .part = LV_PART_MAIN}},
            {JZ_LV_STYLE_FLEX_FLOW, {.flex_flow = LV_FLEX_FLOW_ROW}}
        },
        6
    },
    {
        "DROPDOWN_LABEL",
        {
            {JZ_LV_STYLE_TEXT_FONT, {.font = &jz_ui_font_16, .part = LV_PART_MAIN}},
            {JZ_LV_STYLE_TEXT_COLOR, {.color = 0x333333, .part = LV_PART_MAIN}},
            {JZ_LV_STYLE_WIDTH_NUM, {.num = 96}}
        },
        3
    },
    {
        "DROPDOWN",
        {
            {JZ_LV_STYLE_SET_SIZE, {.width = 0, .height = 48}},
            {JZ_LV_STYLE_FLEX_GROW, {.num = 1}},
            {JZ_LV_STYLE_TEXT_FONT, {.font = &jz_ui_font_16, .part = LV_PART_MAIN}},
            {JZ_LV_STYLE_TEXT_FONT, {.font = &lv_font_montserrat_14, .part = LV_PART_INDICATOR}},
            {JZ_LV_STYLE_BG_COLOR, {.color = 0xFFFFFF, .part = LV_PART_MAIN}},
            {JZ_LV_STYLE_BORDER_COLOR, {.color = 0xCCCCCC, .part = LV_PART_MAIN}},
            {JZ_LV_STYLE_BORDER_WIDTH, {.num = 1, .part = LV_PART_MAIN}},
            {JZ_LV_STYLE_RADIUS, {.num = 8, .part = LV_PART_MAIN}},
            {JZ_LV_STYLE_PAD_ALL, {.num = 12, .part = LV_PART_MAIN}},
            {JZ_LV_STYLE_TEXT_COLOR, {.color = 0x333333, .part = LV_PART_MAIN}}
        },
        10
    },
};

jz_lv_style_t ui_smart_track_pic_search_style_d[] = {
    {
        "PIC_SEARCH_TAB",
        {
            {JZ_LV_STYLE_FLEX_FLOW, {.flex_flow = LV_FLEX_FLOW_COLUMN}},
            {JZ_LV_STYLE_PAD_VER, {.num = 24, .part = LV_PART_MAIN}},
            {JZ_LV_STYLE_PAD_HOR, {.num = 20, .part = LV_PART_MAIN}},
            {JZ_LV_STYLE_PAD_ROW, {.num = 20, .part = LV_PART_MAIN}},
            {JZ_LV_STYLE_BG_COLOR, {.color = UI_SMART_TRACK_SNAP_BG_COLOR, .part = LV_PART_MAIN}},
            {JZ_LV_STYLE_BORDER_WIDTH, {.num = 0, .part = LV_PART_MAIN}}
        },
        6
    },
    {
        "RECORD_PLAY_SER_CON",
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
            {JZ_LV_STYLE_PAD_GAP, {.num = 16, .part = LV_PART_MAIN}},
            {JZ_LV_STYLE_BG_OPA, {.opa = LV_OPA_TRANSP, .part = LV_PART_MAIN}},
            {JZ_LV_STYLE_BORDER_WIDTH, {.num = 0, .part = LV_PART_MAIN}}
        },
        6
    },
    {
        "START_TIME_LABEL",
        {
            {JZ_LV_STYLE_WIDTH_NUM, {.num = 96}},
            {JZ_LV_STYLE_SET_TEXT, {.text = UI_RECORD_START_TIME}},
            {JZ_LV_STYLE_TEXT_ALIGN, {.align = {LV_TEXT_ALIGN_LEFT}, .part = LV_PART_MAIN}},
            {JZ_LV_STYLE_TEXT_FONT, {.font = &jz_ui_font_16, .part = LV_PART_MAIN}},
            {JZ_LV_STYLE_TEXT_COLOR, {.color = 0x333333, .part = LV_PART_MAIN}}
        },
        5
    },
    {
        "END_TIME_LABEL",
        {
            {JZ_LV_STYLE_WIDTH_NUM, {.num = 96}},
            {JZ_LV_STYLE_SET_TEXT, {.text = UI_RECORD_END_TIME}},
            {JZ_LV_STYLE_TEXT_ALIGN, {.align = {LV_TEXT_ALIGN_LEFT}, .part = LV_PART_MAIN}},
            {JZ_LV_STYLE_TEXT_FONT, {.font = &jz_ui_font_16, .part = LV_PART_MAIN}},
            {JZ_LV_STYLE_TEXT_COLOR, {.color = 0x333333, .part = LV_PART_MAIN}}
        },
        5
    },
    {
        "TIME_RANGE_TA",
        {
            {JZ_LV_STYLE_SET_SIZE, {.width = 0, .height = 48}},
            {JZ_LV_STYLE_FLEX_GROW, {.num = 1}},
            {JZ_LV_STYLE_TEXT_FONT, {.font = &jz_ui_font_16, .part = LV_PART_MAIN}},
            {JZ_LV_STYLE_PAD_ALL, {.num = 12, .part = LV_PART_MAIN}},
            {JZ_LV_STYLE_BG_COLOR, {.color = 0xFFFFFF, .part = LV_PART_MAIN}},
            {JZ_LV_STYLE_BORDER_COLOR, {.color = 0xCCCCCC, .part = LV_PART_MAIN}},
            {JZ_LV_STYLE_BORDER_WIDTH, {.num = 1, .part = LV_PART_MAIN}},
            {JZ_LV_STYLE_RADIUS, {.num = 8, .part = LV_PART_MAIN}},
            {JZ_LV_STYLE_TEXT_COLOR, {.color = 0x333333, .part = LV_PART_MAIN}}
        },
        9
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
            {JZ_LV_STYLE_SET_SIZE, {.width = 0, .height = 48}},
            {JZ_LV_STYLE_FLEX_GROW, {.num = 1}},
            {JZ_LV_STYLE_BG_COLOR, {.color = UI_SMART_TRACK_SNAP_BTN_BG, .part = LV_PART_MAIN}},
            {JZ_LV_STYLE_RADIUS, {.num = 8, .part = LV_PART_MAIN}},
            {JZ_LV_STYLE_PAD_ALL, {.num = 0, .part = LV_PART_MAIN}},
            {JZ_LV_STYLE_TEXT_COLOR, {.color = 0xFFFFFF, .part = LV_PART_MAIN}},
            {JZ_LV_STYLE_SHADOW_WIDTH, {.num = 0, .part = LV_PART_MAIN}}
        },
        7
    },
    {
        "SER_LABEL",
        {
            {JZ_LV_STYLE_SET_TEXT, {.text = UI_RECORD_SEARCH_BTN}},
            {JZ_LV_STYLE_TEXT_FONT, {.font = &jz_ui_font_16, .part = LV_PART_MAIN}}
        },
        2
    },
    {
        "DEL_LABEL",
        {
            {JZ_LV_STYLE_SET_TEXT, {.text = UI_RECORD_DEL_BTN}},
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
            {JZ_LV_STYLE_BG_COLOR, {.color = UI_SMART_TRACK_SNAP_BTN_BG, .part = LV_PART_MAIN}},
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
            {JZ_LV_STYLE_PAD_ROW, {.num = 16, .part = LV_PART_MAIN}},
            {JZ_LV_STYLE_PAD_ALL, {.num = 20, .part = LV_PART_MAIN}},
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
            {JZ_LV_STYLE_SET_TEXT, {.text = UI_SMART_TRACK_SEARCH_RESULT}},
            {JZ_LV_STYLE_TEXT_ALIGN, {.align = {LV_TEXT_ALIGN_LEFT}, .part = LV_PART_MAIN}},
            {JZ_LV_STYLE_TEXT_FONT, {.font = &jz_ui_font_16, .part = LV_PART_MAIN}}
        },
        4
    },
    {
        "SEARCH_RESULT_LABEL",
        {
            {JZ_LV_STYLE_WIDTH_PCT, {.num = 100}},
            {JZ_LV_STYLE_SET_TEXT, {.text = UI_SMART_TRACK_SEARCH_RESULT_EMPTY}},
            {JZ_LV_STYLE_TEXT_FONT, {.font = &jz_ui_font_16, .part = LV_PART_MAIN}},
            {JZ_LV_STYLE_TEXT_COLOR, {.color = 0x58757C, .part = LV_PART_MAIN}}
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

static int jz_smart_track_send_service_msg(jz_smart_track_cmd_t cmd,
                                         const jz_smart_track_message_t *payload)
{
    im_hmi_msg_t msg;
    jz_smart_track_message_t smart_track_cmd_payload = {0};

    if (payload != NULL) {
        smart_track_cmd_payload = *payload;
    }

    memset(&msg, 0, sizeof(msg));
    msg.msg_type = IM_HMI_TYPE_MULTI_OBJ;
    msg.cmd = cmd;
    msg.data = &smart_track_cmd_payload;
    msg.len = sizeof(smart_track_cmd_payload);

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
    jz_smart_track_message_t payload = {0};

    (void)e;

    /* Save path selection */
    if (snap_path_dropdown && lv_obj_is_valid(snap_path_dropdown)) {
        smart_track_config->save_path = lv_dropdown_get_selected(snap_path_dropdown);
    }

    if (pic_type_dropdown && lv_obj_is_valid(pic_type_dropdown)) {
        smart_track_config->pic_type = lv_dropdown_get_selected(pic_type_dropdown);
    }
    if (smart_track_count_section && lv_obj_is_valid(smart_track_count_section)) {
        smart_track_config->pic_count  = atoi(lv_textarea_get_text(lv_obj_get_child(smart_track_count_section, 1)));
    }

    if (jz_smart_track_cfg_save(smart_track_config) < 0) {
        IM_LOGE("save smart track config failed\n");
        return;
    }

    payload.save_path = smart_track_config->save_path;
    payload.pic_type = smart_track_config->pic_type;
    payload.pic_count = smart_track_config->pic_count;

    if (jz_smart_track_send_service_msg(JZ_SMART_TRACK_CMD_UPDATE_PIC_CFG, &payload) < 0) {
        IM_LOGE("send smart track pic cfg msg failed\n");
    }
}

static void update_snap_btn_status(int save_flag)
{
    lv_obj_t *label;
    lv_color_t color;

    is_save = save_flag ? true : false;
    if (!snap_btn || !lv_obj_is_valid(snap_btn)) {
        return;
    }

    label = lv_obj_get_child(snap_btn, 0);
    if (!label || !lv_obj_is_valid(label)) {
        return;
    }

    color = lv_color_hex(is_save ? UI_SMART_TRACK_SNAP_START_BG : UI_SMART_TRACK_SNAP_BTN_BG);
    lv_obj_set_style_bg_color(snap_btn, color, LV_STATE_DEFAULT);
    lv_obj_set_style_bg_color(snap_btn, color, LV_STATE_PRESSED);
    lv_label_set_text(label, is_save ? UI_SMART_TRACK_SNAP_STOP_BTN : UI_SMART_TRACK_SNAP_START_BTN);
}

static void stop_snap_for_search(void)
{
    update_snap_btn_status(0);
}

/* Capture button callback: start/pause toggle */
static void snap_btn_cb(lv_event_t *e)
{
    jz_smart_track_message_t payload = {0};
    int next_save_flag;

    (void)e;

    next_save_flag = is_save ? 0 : 1;

    payload.save_flag = next_save_flag;
    if (jz_smart_track_send_service_msg(JZ_SMART_TRACK_CMD_SET_SNAP_SAVE_FLAG, &payload) < 0) {
        IM_LOGE("send smart track snap save flag msg failed\n");
        show_snap_failure_toast();
        return;
    }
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

    /* Get the original parent container from the user data */
    lv_obj_t *original_parent = (lv_obj_t *)lv_event_get_user_data(e);

    /* Get the root container of the capture page (the whole page is deleted) */
    lv_obj_t *btn = lv_event_get_target(e);
    lv_obj_t *top_bar = lv_obj_get_parent(btn);
    lv_obj_t *main_container = lv_obj_get_parent(top_bar);

    /* Close the time picker if it is still open when the page goes away. */
    if (g_search_time_picker.overlay) {
        lv_obj_del(g_search_time_picker.overlay);
    }

    /* Delete the capture page root container */
    if (main_container) {
        lv_obj_del(main_container);
        IM_LOGI("snap interface closed\n");
        search_container = NULL;
        search_module_dropdown = NULL;
        search_pic_type_dropdown = NULL;
        search_result_label = NULL;
        start_time_ta = NULL;
        end_time_ta = NULL;
        snap_path_dropdown = NULL;
        pic_type_dropdown = NULL;
        smart_track_count_section = NULL;
        snap_btn = NULL;

        /* Restore the original parent page if needed */
        if (original_parent && lv_obj_is_valid(original_parent)) {
            /* Make sure the original page is visible */
            lv_obj_clear_flag(original_parent, LV_OBJ_FLAG_HIDDEN);
            lv_obj_invalidate(original_parent);
        }
    } else {
        IM_LOGE("[AUDIO_UI] err, failed to find main container\n");
    }

    /* The detection page expects the boxes again once this page is gone. */
    jz_smart_track_vf_set_boxes_visible(true);
}

/* Create the save-count setting area */
static lv_obj_t *create_count_section(lv_obj_t *parent, int count)
{
    char count_string[16];

    /* Create the count container */
    lv_obj_t *count_section = lv_obj_create(parent);
    jz_lv_apply_style_by_name(count_section, "COUNT_SECTION", ui_smart_track_snap_style_d,
                              JZ_LV_ARRAY_SIZE(ui_smart_track_snap_style_d));
    lv_obj_set_flex_align(count_section, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_clear_flag(count_section, LV_OBJ_FLAG_SCROLLABLE);

    /* "Save count" label */
    lv_obj_t *count_label = lv_label_create(count_section);
    jz_lv_apply_style_by_name(count_label, "COUNT_LABEL", ui_smart_track_snap_style_d,
                              JZ_LV_ARRAY_SIZE(ui_smart_track_snap_style_d));

    /* Count input */
    lv_obj_t *count_input = lv_textarea_create(count_section);
    /* Single-line mode resets the height; apply the field size afterwards. */
    lv_textarea_set_one_line(count_input, true);
    jz_lv_apply_style_by_name(count_input, "COUNT_INPUT", ui_smart_track_snap_style_d,
                              JZ_LV_ARRAY_SIZE(ui_smart_track_snap_style_d));
    snprintf(count_string, sizeof(count_string), "%d", count);
    lv_textarea_set_text(count_input, count_string);
    lv_obj_clear_flag(count_input, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_event_cb(count_input, count_textarea_event_cb, LV_EVENT_CLICKED, NULL);

    lv_obj_t *count_hint = lv_label_create(count_section);
    lv_label_set_text(count_hint, UI_SMART_TRACK_SNAP_COUNT_HINT);
    lv_obj_set_width(count_hint, LV_PCT(100));
    lv_obj_add_flag(count_hint, LV_OBJ_FLAG_FLEX_IN_NEW_TRACK);
    lv_obj_set_style_pad_left(count_hint, 112, 0);
    lv_obj_set_style_text_font(count_hint, &jz_ui_font_16, 0);
    lv_obj_set_style_text_color(count_hint, lv_color_hex(0x58757C), 0);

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
    jz_lv_apply_style_by_name(row, "DROPDOWN_ROW", ui_smart_track_snap_style_d,
                              JZ_LV_ARRAY_SIZE(ui_smart_track_snap_style_d));
    lv_obj_set_flex_align(row, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_clear_flag(row, LV_OBJ_FLAG_SCROLLABLE);

    label = lv_label_create(row);
    jz_lv_apply_style_by_name(label, "DROPDOWN_LABEL", ui_smart_track_snap_style_d,
                              JZ_LV_ARRAY_SIZE(ui_smart_track_snap_style_d));
    lv_label_set_text(label, label_text);

    dropdown = lv_dropdown_create(row);
    jz_lv_apply_style_by_name(dropdown, "DROPDOWN", ui_smart_track_snap_style_d,
                              JZ_LV_ARRAY_SIZE(ui_smart_track_snap_style_d));
    lv_dropdown_set_symbol(dropdown, LV_SYMBOL_DOWN);

    dropdown_list = lv_dropdown_get_list(dropdown);
    lv_obj_set_style_text_font(dropdown_list, &jz_ui_font_16, LV_PART_MAIN);
    lv_dropdown_set_options(dropdown, options);
    lv_dropdown_set_selected(dropdown, selected_idx);

    return dropdown;
}

/* Create the capture page */
static lv_obj_t *create_snap_tab(lv_obj_t *tabview)
{
    lv_obj_t *snap_tab = lv_tabview_add_tab(tabview, UI_SMART_TRACK_SNAP_TAB_TITLE);
    jz_lv_apply_style_by_name(snap_tab, "SNAP_TAB", ui_smart_track_snap_style_d, JZ_LV_ARRAY_SIZE(ui_smart_track_snap_style_d));
    lv_obj_set_flex_align(snap_tab, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_clear_flag(snap_tab, LV_OBJ_FLAG_SCROLLABLE);

    /* Keep the settings in a content-sized panel inside the tab. */
    lv_obj_t *main_cont = lv_obj_create(snap_tab);
    jz_lv_apply_style_by_name(main_cont, "RECORD_PLAY_SER_CON", ui_smart_track_pic_search_style_d,
                              JZ_LV_ARRAY_SIZE(ui_smart_track_pic_search_style_d));
    lv_obj_set_flex_align(main_cont, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_clear_flag(main_cont, LV_OBJ_FLAG_SCROLLABLE);

    lv_obj_t *settings_title = lv_label_create(main_cont);
    lv_label_set_text(settings_title, UI_SMART_TRACK_SNAP_SETTINGS);
    lv_obj_set_width(settings_title, LV_PCT(100));
    lv_obj_set_style_text_font(settings_title, &jz_ui_font_16, 0);
    lv_obj_set_style_text_color(settings_title, lv_color_hex(0x333333), 0);

    /* Select the configured entry by default */
    int selected_idx = 0;
    if (smart_track_config->save_path == JZ_SMART_TRACK_CFG_SAVE_PATH_SD) {
        selected_idx = 1;
    }
    snap_path_dropdown = create_snap_dropdown_row(main_cont,
                                                  UI_SMART_TRACK_SNAP_PATH,
                                                  UI_SMART_TRACK_SNAP_PATH_OPTIONS,
                                                  (uint16_t)selected_idx);

    /* Select the configured entry by default */
    int pic_type_selected_idx = 0;
    if (smart_track_config->pic_type == JZ_SMART_TRACK_CFG_PIC_TYPE_NV12) {
        pic_type_selected_idx = 1;
    } else if (smart_track_config->pic_type == JZ_SMART_TRACK_CFG_PIC_TYPE_BOTH) {
        pic_type_selected_idx = 2;
    }
    pic_type_dropdown = create_snap_dropdown_row(main_cont,
                                                 UI_SMART_TRACK_SNAP_TYPE,
                                                 UI_SMART_TRACK_SNAP_TYPE_OPTIONS,
                                                 (uint16_t)pic_type_selected_idx);

    /* Create the "save count" input */
    smart_track_count_section = create_count_section(main_cont, smart_track_config->pic_count);

    /* Create the control button row */
    lv_obj_t *control_button_row = lv_obj_create(main_cont);
    jz_lv_apply_style_by_name(control_button_row, "CONTROL_BTN_ROW", ui_smart_track_snap_style_d,
                              JZ_LV_ARRAY_SIZE(ui_smart_track_snap_style_d));
    lv_obj_set_flex_align(control_button_row, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_clear_flag(control_button_row, LV_OBJ_FLAG_SCROLLABLE);

    /* Save config button */
    lv_obj_t *snap_cfg_btn = lv_btn_create(control_button_row);
    jz_lv_apply_style_by_name(snap_cfg_btn, "SNAP_BTN", ui_smart_track_snap_style_d,
                              JZ_LV_ARRAY_SIZE(ui_smart_track_snap_style_d));
    lv_obj_set_style_bg_color(snap_cfg_btn, lv_color_hex(0xFFFFFF), 0);
    lv_obj_set_style_bg_color(snap_cfg_btn, lv_color_hex(0xF3F9FA), LV_STATE_PRESSED);
    lv_obj_set_style_border_width(snap_cfg_btn, 1, 0);
    lv_obj_set_style_border_color(snap_cfg_btn, lv_color_hex(0xCCCCCC), 0);
    lv_obj_add_event_cb(snap_cfg_btn, snap_cfg_btn_cb, LV_EVENT_CLICKED, NULL);

    lv_obj_t *snap_cfg_label = lv_label_create(snap_cfg_btn);
    jz_lv_apply_style_by_name(snap_cfg_label, "SNAP_CFG_LABEL", ui_smart_track_snap_style_d,
                              JZ_LV_ARRAY_SIZE(ui_smart_track_snap_style_d));
    lv_obj_center(snap_cfg_label);

    /* Start/stop capture toggle button */
    snap_btn = lv_btn_create(control_button_row);
    jz_lv_apply_style_by_name(snap_btn, "SNAP_BTN", ui_smart_track_snap_style_d,
                              JZ_LV_ARRAY_SIZE(ui_smart_track_snap_style_d));
    /* A result can arrive during release; keep the previous color out of theme transitions. */
    lv_obj_set_style_transition(snap_btn, NULL, LV_STATE_DEFAULT);
    lv_obj_set_style_transition(snap_btn, NULL, LV_STATE_PRESSED);
    lv_obj_add_event_cb(snap_btn, snap_btn_cb, LV_EVENT_CLICKED, NULL);

    lv_obj_t *toggle_label = lv_label_create(snap_btn);
    jz_lv_apply_style_by_name(toggle_label, "SNAP_START_LABEL", ui_smart_track_snap_style_d,
                              JZ_LV_ARRAY_SIZE(ui_smart_track_snap_style_d));
    lv_obj_center(toggle_label);
    update_snap_btn_status(jz_smart_track_snap_get_save_flag());

    return snap_tab;
}

static bool jz_lv_is_leap_year(int year)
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
        return jz_lv_is_leap_year(year) ? 29 : 28;
    default:
        return 30;
    }
    // clang-format on
}


static void search_month_changed_cb(lv_event_t *e)
{
    search_time_picker_t *picker = lv_event_get_user_data(e);
    int days;

    picker->date.year = SMART_TRACK_SEARCH_YEAR_MIN + lv_dropdown_get_selected(picker->year_dropdown);
    picker->date.month = lv_dropdown_get_selected(picker->month_dropdown) + 1;
    days = get_days_in_month(picker->date.year, picker->date.month);
    if (picker->date.day > days) {
        picker->date.day = days;
    }

    lv_calendar_set_showed_date(picker->calendar, picker->date.year, picker->date.month);
    lv_calendar_set_highlighted_dates(picker->calendar, &picker->date, 1);
}

static void search_date_changed_cb(lv_event_t *e)
{
    search_time_picker_t *picker = lv_event_get_user_data(e);
    lv_calendar_date_t date;

    if (lv_calendar_get_pressed_date(lv_event_get_current_target(e), &date) == LV_RES_OK) {
        picker->date = date;
        lv_calendar_set_highlighted_dates(picker->calendar, &picker->date, 1);
    }
}

static void search_hour_changed_cb(lv_event_t *e)
{
    search_time_picker_t *picker = lv_event_get_user_data(e);
    uint16_t hour = lv_btnmatrix_get_selected_btn(lv_event_get_target(e));

    if (hour < 24) {
        picker->hour = hour;
    }
}

static void search_time_picker_delete_cb(lv_event_t *e)
{
    search_time_picker_t *picker = lv_event_get_user_data(e);

    picker->overlay = NULL;
    picker->ta = NULL;
}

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

static void cancel_search_time_cb(lv_event_t *e)
{
    search_time_picker_t *picker = lv_event_get_user_data(e);

    lv_obj_del(picker->overlay);
}

/* Open the date and hour selector for either search time field; the values are
 * committed to the field only after confirmation. */
static void select_search_time_cb(lv_event_t *e)
{
    static const char *day_names[] = UI_SMART_TRACK_CALENDAR_DAY_NAMES;
    static const char *hour_map[] = {
        "00", "01", "02", "03", "04", "05", "\n",
        "06", "07", "08", "09", "10", "11", "\n",
        "12", "13", "14", "15", "16", "17", "\n",
        "18", "19", "20", "21", "22", "23", ""
    };
    lv_obj_t *ta = lv_event_get_target(e);
    search_time_range_t value = {0};
    const char *text = lv_textarea_get_text(ta);
    char year_options[(SMART_TRACK_SEARCH_YEAR_MAX - SMART_TRACK_SEARCH_YEAR_MIN + 1) * 5 + 1];
    char *year_option = year_options;

    if (text && text[0]) {
        sscanf(text, "%d-%d-%d-%d", &value.year, &value.month, &value.day, &value.hour);
    }
    if (value.year < SMART_TRACK_SEARCH_YEAR_MIN || value.year > SMART_TRACK_SEARCH_YEAR_MAX) {
        value.year = SMART_TRACK_SEARCH_YEAR_MIN;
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

    if (g_search_time_picker.overlay) {
        lv_obj_del(g_search_time_picker.overlay);
    }
    g_search_time_picker.ta = ta;
    g_search_time_picker.date.year = value.year;
    g_search_time_picker.date.month = value.month;
    g_search_time_picker.date.day = value.day;
    g_search_time_picker.hour = value.hour;

    g_search_time_picker.overlay = lv_obj_create(lv_layer_top());
    lv_obj_add_event_cb(g_search_time_picker.overlay, search_time_picker_delete_cb, LV_EVENT_DELETE, &g_search_time_picker);
    lv_obj_set_size(g_search_time_picker.overlay, UI_LCD_WIDTH, UI_LCD_HEIGHT);
    lv_obj_set_style_bg_color(g_search_time_picker.overlay, lv_color_hex(0x000000), 0);
    lv_obj_set_style_bg_opa(g_search_time_picker.overlay, LV_OPA_60, 0);
    lv_obj_set_style_border_width(g_search_time_picker.overlay, 0, 0);
    lv_obj_set_style_radius(g_search_time_picker.overlay, 0, 0);
    lv_obj_set_style_pad_all(g_search_time_picker.overlay, 0, 0);
    lv_obj_clear_flag(g_search_time_picker.overlay, LV_OBJ_FLAG_SCROLLABLE);

    lv_obj_t *card = lv_obj_create(g_search_time_picker.overlay);
    jz_lv_apply_style_by_name(card, "TIME_PICKER", ui_smart_track_pic_search_style_d,
                              JZ_LV_ARRAY_SIZE(ui_smart_track_pic_search_style_d));
    lv_obj_clear_flag(card, LV_OBJ_FLAG_SCROLLABLE);

    lv_obj_t *title = lv_label_create(card);
    lv_label_set_text_static(title, ta == start_time_ta ? UI_RECORD_START_TIME : UI_RECORD_END_TIME);

    lv_obj_t *header = lv_obj_create(card);
    jz_lv_apply_style_by_name(header, "TIME_PICKER_HEADER", ui_smart_track_pic_search_style_d,
                              JZ_LV_ARRAY_SIZE(ui_smart_track_pic_search_style_d));
    lv_obj_set_flex_align(header, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_clear_flag(header, LV_OBJ_FLAG_SCROLLABLE);

    for (int year = SMART_TRACK_SEARCH_YEAR_MIN; year <= SMART_TRACK_SEARCH_YEAR_MAX; year++) {
        year_option += sprintf(year_option, "%04d\n", year);
    }
    year_option[-1] = '\0';
    g_search_time_picker.year_dropdown = lv_dropdown_create(header);
    lv_dropdown_set_options(g_search_time_picker.year_dropdown, year_options);
    lv_dropdown_set_selected(g_search_time_picker.year_dropdown, value.year - SMART_TRACK_SEARCH_YEAR_MIN);
    lv_obj_t *year_label = lv_label_create(header);
    lv_label_set_text_static(year_label, UI_SETTING_TIME_YEAR);

    g_search_time_picker.month_dropdown = lv_dropdown_create(header);
    lv_dropdown_set_options_static(g_search_time_picker.month_dropdown,
                                   "01\n02\n03\n04\n05\n06\n07\n08\n09\n10\n11\n12");
    lv_dropdown_set_selected(g_search_time_picker.month_dropdown, value.month - 1);
    lv_obj_t *month_label = lv_label_create(header);
    lv_label_set_text_static(month_label, UI_SETTING_TIME_MONTH);

    lv_obj_t *dropdowns[] = {g_search_time_picker.year_dropdown, g_search_time_picker.month_dropdown};
    for (uint32_t i = 0; i < JZ_LV_ARRAY_SIZE(dropdowns); i++) {
        jz_lv_apply_style_by_name(dropdowns[i], "TIME_PICKER_DROPDOWN", ui_smart_track_pic_search_style_d,
                                  JZ_LV_ARRAY_SIZE(ui_smart_track_pic_search_style_d));
        lv_obj_t *list = lv_dropdown_get_list(dropdowns[i]);
        lv_obj_set_style_text_font(list, &jz_ui_font_16, 0);
        lv_obj_set_style_text_line_space(list, 24, 0);
        lv_obj_set_style_max_height(list, 260, 0);
        lv_obj_set_style_bg_color(list, lv_color_hex(UI_SMART_TRACK_SNAP_BTN_BG), LV_PART_SELECTED);
        lv_obj_add_event_cb(dropdowns[i], search_month_changed_cb, LV_EVENT_VALUE_CHANGED, &g_search_time_picker);
    }

    g_search_time_picker.calendar = lv_calendar_create(card);
    jz_lv_apply_style_by_name(g_search_time_picker.calendar, "TIME_PICKER_CALENDAR", ui_smart_track_pic_search_style_d,
                              JZ_LV_ARRAY_SIZE(ui_smart_track_pic_search_style_d));
    lv_calendar_set_day_names(g_search_time_picker.calendar, day_names);
    /* Year zero keeps the today marker outside the selectable date range. */
    lv_calendar_set_today_date(g_search_time_picker.calendar, 0, 1, 1);
    lv_calendar_set_showed_date(g_search_time_picker.calendar, value.year, value.month);
    lv_calendar_set_highlighted_dates(g_search_time_picker.calendar, &g_search_time_picker.date, 1);
    lv_obj_add_event_cb(g_search_time_picker.calendar, search_date_changed_cb, LV_EVENT_VALUE_CHANGED,
                        &g_search_time_picker);
    lv_obj_t *days = lv_calendar_get_btnmatrix(g_search_time_picker.calendar);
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
    lv_obj_set_style_bg_color(hours, lv_color_hex(UI_SMART_TRACK_SNAP_BTN_BG), LV_PART_ITEMS | LV_STATE_CHECKED);
    lv_obj_set_style_text_color(hours, lv_color_white(), LV_PART_ITEMS | LV_STATE_CHECKED);
    lv_btnmatrix_set_btn_ctrl_all(hours, LV_BTNMATRIX_CTRL_CHECKABLE | LV_BTNMATRIX_CTRL_CLICK_TRIG | LV_BTNMATRIX_CTRL_NO_REPEAT);
    lv_btnmatrix_set_one_checked(hours, true);
    lv_btnmatrix_set_btn_ctrl(hours, value.hour, LV_BTNMATRIX_CTRL_CHECKED);
    lv_obj_add_event_cb(hours, search_hour_changed_cb, LV_EVENT_VALUE_CHANGED, &g_search_time_picker);

    lv_obj_t *buttons = lv_obj_create(card);
    jz_lv_apply_style_by_name(buttons, "TIME_PICKER_BUTTONS", ui_smart_track_pic_search_style_d,
                              JZ_LV_ARRAY_SIZE(ui_smart_track_pic_search_style_d));
    lv_obj_set_flex_align(buttons, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_clear_flag(buttons, LV_OBJ_FLAG_SCROLLABLE);

    lv_obj_t *cancel_btn = lv_btn_create(buttons);
    jz_lv_apply_style_by_name(cancel_btn, "TIME_PICKER_BUTTON", ui_smart_track_pic_search_style_d,
                              JZ_LV_ARRAY_SIZE(ui_smart_track_pic_search_style_d));
    lv_obj_set_style_bg_color(cancel_btn, lv_color_hex(0xFFFFFF), 0);
    lv_obj_set_style_text_color(cancel_btn, lv_color_hex(0x333333), 0);
    lv_obj_set_style_border_width(cancel_btn, 1, 0);
    lv_obj_set_style_border_color(cancel_btn, lv_color_hex(0xCCCCCC), 0);
    lv_obj_add_event_cb(cancel_btn, cancel_search_time_cb, LV_EVENT_CLICKED, &g_search_time_picker);

    lv_obj_t *cancel_label = lv_label_create(cancel_btn);
    lv_label_set_text_static(cancel_label, UI_GENERAL_BUTTON_CANCEL);
    lv_obj_center(cancel_label);

    lv_obj_t *ok_btn = lv_btn_create(buttons);
    jz_lv_apply_style_by_name(ok_btn, "TIME_PICKER_BUTTON", ui_smart_track_pic_search_style_d,
                              JZ_LV_ARRAY_SIZE(ui_smart_track_pic_search_style_d));
    lv_obj_add_event_cb(ok_btn, confirm_search_time_cb, LV_EVENT_CLICKED, &g_search_time_picker);

    lv_obj_t *ok_label = lv_label_create(ok_btn);
    lv_label_set_text_static(ok_label, UI_GENERAL_BUTTON_OK);
    lv_obj_center(ok_label);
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

static void search_update_result_label(const jz_smart_track_message_t *msg)
{
    char text[160];

    if (!search_result_label || !lv_obj_is_valid(search_result_label) || !msg) {
        return;
    }

    if (msg->status < 0) {
        lv_label_set_text(search_result_label, UI_SMART_TRACK_SEARCH_FAILED);
        return;
    }

    if (msg->is_delete) {
        snprintf(text,
                 sizeof(text),
                 UI_SMART_TRACK_SEARCH_DELETE_FMT,
                 (unsigned int)msg->delete_count,
                 (unsigned int)msg->fail_count);
    } else {
        snprintf(text,
                 sizeof(text),
                 UI_SMART_TRACK_SEARCH_RESULT_FMT,
                 (unsigned int)msg->total_count,
                 (unsigned int)msg->jpeg_count,
                 (unsigned int)msg->nv12_count);
    }

    lv_label_set_text(search_result_label, text);
}

static void smart_track_snap_ui_handler(const im_hmi_msg_t *msg)
{
    const jz_smart_track_message_t *payload;

    if (!msg) {
        return;
    }

    if (msg->cmd == JZ_SMART_TRACK_CMD_SNAP_DONE) {
        if (msg->data != NULL && msg->len >= sizeof(jz_smart_track_message_t)) {
            payload = (const jz_smart_track_message_t *)msg->data;
            IM_LOGI("smart track snap done, saved_count:%u\n",
                        (unsigned int)payload->total_count);
        } else {
            IM_LOGI("smart track snap done\n");
        }
        /* HMI UI handlers run on the HMI thread; LVGL objects need the GUI
         * mutex that the GUI loop holds while it runs lv_timer_handler(). */
        lv_port_lvgl_mutex_lock();
        update_snap_btn_status(0);
        lv_port_lvgl_mutex_unlock();
        return;
    }

    if (msg->cmd != JZ_SMART_TRACK_CMD_PIC_OP_RESULT &&
        msg->cmd != JZ_SMART_TRACK_CMD_SNAP_SAVE_RESULT) {
        return;
    }

    if (msg->data == NULL || msg->len < sizeof(jz_smart_track_message_t)) {
        IM_LOGE("smart track snap result payload is invalid\n");
        return;
    }
    payload = (const jz_smart_track_message_t *)msg->data;

    lv_port_lvgl_mutex_lock();
    if (msg->cmd == JZ_SMART_TRACK_CMD_SNAP_SAVE_RESULT) {
        /* Only the service result confirms that a start or stop has taken effect. */
        update_snap_btn_status(payload->save_flag);
        if (payload->status < 0) {
            show_snap_failure_toast();
        }
        IM_LOGI("snap saving=%d status=%d\n", payload->save_flag, payload->status);
    } else {
        update_snap_btn_status(0);
        search_update_result_label(payload);
    }
    lv_port_lvgl_mutex_unlock();
}

static int search_send_request(jz_smart_track_cmd_t type)
{
    search_time_range_t start = {0};
    search_time_range_t end = {0};
    jz_smart_track_message_t payload = {0};
    int start_date;
    int end_date;
    uint16_t search_type = UI_SMART_TRACK_SEARCH_TYPE_ALL_IDX;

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
        show_snap_toast(UI_SMART_TRACK_SEARCH_TIME_ORDER_ERROR);
        return -1;
    }

    if (search_pic_type_dropdown && lv_obj_is_valid(search_pic_type_dropdown)) {
        search_type = lv_dropdown_get_selected(search_pic_type_dropdown);
    }
    if (search_module_dropdown && lv_obj_is_valid(search_module_dropdown) &&
        lv_dropdown_get_selected(search_module_dropdown) != 0) {
        IM_LOGE("unsupported search module\n");
        return -1;
    }

    payload.search_pic_type = (uint8_t)search_type;
    payload.start_date = (uint32_t)start_date;
    payload.end_date = (uint32_t)end_date;
    payload.start_hour = (uint8_t)start.hour;
    payload.end_hour = (uint8_t)end.hour;
    if (jz_smart_track_send_service_msg(type, &payload) < 0) {
        IM_LOGE("send smart track pic search msg failed\n");
        return -1;
    }

    return 0;
}

static void search_btn_event_cb(lv_event_t *e)
{
    (void)e;

    stop_snap_for_search();
    if (search_send_request(JZ_SMART_TRACK_CMD_SEARCH_PIC) < 0) {
        if (search_result_label && lv_obj_is_valid(search_result_label)) {
            lv_label_set_text(search_result_label, UI_SMART_TRACK_SEARCH_FAILED);
        }
    } else if (search_result_label && lv_obj_is_valid(search_result_label)) {
        lv_label_set_text(search_result_label, UI_SMART_TRACK_SEARCH_DOING);
    }
}

static void del_btn_event_cb(lv_event_t *e)
{
    (void)e;

    stop_snap_for_search();
    if (search_send_request(JZ_SMART_TRACK_CMD_DELETE_PIC) < 0) {
        if (search_result_label && lv_obj_is_valid(search_result_label)) {
            lv_label_set_text(search_result_label, UI_SMART_TRACK_SEARCH_FAILED);
        }
    } else if (search_result_label && lv_obj_is_valid(search_result_label)) {
        lv_label_set_text(search_result_label, UI_SMART_TRACK_SEARCH_DOING);
    }
}

void pic_search_create(lv_obj_t *parent)
{
    char time[64] = {0};
#ifdef CONFIG_TIME_SERVICE
    struct tm local_tm;

    /* Default the range to the current hour, matching where new snapshots land. */
    if (im_time_get_local_tm(&local_tm) == IM_OK) {
        snprintf(time, sizeof(time), "%04d-%02d-%02d-%02d",
                 local_tm.tm_year + 1900, local_tm.tm_mon + 1,
                 local_tm.tm_mday, local_tm.tm_hour);
    }
#endif
    search_container = lv_obj_create(parent);
    jz_lv_apply_style_by_name(search_container, "RECORD_PLAY_SER_CON", ui_smart_track_pic_search_style_d,
                              JZ_LV_ARRAY_SIZE(ui_smart_track_pic_search_style_d));
    lv_obj_set_flex_align(search_container, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER);
    lv_obj_clear_flag(search_container, LV_OBJ_FLAG_SCROLLABLE);

    search_module_dropdown = create_snap_dropdown_row(search_container,
                                                      UI_SMART_TRACK_SEARCH_MODULE,
                                                      UI_SMART_TRACK_SEARCH_MODULE_OPTIONS,
                                                      0);
    search_pic_type_dropdown = create_snap_dropdown_row(search_container,
                                                        UI_SMART_TRACK_SNAP_TYPE,
                                                        UI_SMART_TRACK_SEARCH_TYPE_OPTIONS,
                                                        UI_SMART_TRACK_SEARCH_TYPE_ALL_IDX);

    lv_obj_t *start_container = lv_obj_create(search_container);
    jz_lv_apply_style_by_name(start_container, "SER_TIME_CONTAINER", ui_smart_track_pic_search_style_d,
                              JZ_LV_ARRAY_SIZE(ui_smart_track_pic_search_style_d));
    lv_obj_set_flex_align(start_container, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_clear_flag(start_container, LV_OBJ_FLAG_SCROLLABLE);

    lv_obj_t *start_label = lv_label_create(start_container);
    jz_lv_apply_style_by_name(start_label, "START_TIME_LABEL", ui_smart_track_pic_search_style_d,
                              JZ_LV_ARRAY_SIZE(ui_smart_track_pic_search_style_d));

    start_time_ta = lv_textarea_create(start_container);
    lv_textarea_set_one_line(start_time_ta, true);
    if (time[0] != '\0') {
        lv_textarea_set_text(start_time_ta, time);
    } else {
        lv_textarea_set_text(start_time_ta, JZ_SMART_TRACK_SNAP_STORE_TIME_TEXT);
    }
    jz_lv_apply_style_by_name(start_time_ta, "TIME_RANGE_TA", ui_smart_track_pic_search_style_d,
                              JZ_LV_ARRAY_SIZE(ui_smart_track_pic_search_style_d));
    lv_obj_add_event_cb(start_time_ta, select_search_time_cb, LV_EVENT_CLICKED, NULL);

    lv_obj_t *end_container = lv_obj_create(search_container);
    jz_lv_apply_style_by_name(end_container, "SER_TIME_CONTAINER", ui_smart_track_pic_search_style_d,
                              JZ_LV_ARRAY_SIZE(ui_smart_track_pic_search_style_d));
    lv_obj_set_flex_align(end_container, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_clear_flag(end_container, LV_OBJ_FLAG_SCROLLABLE);

    lv_obj_t *end_label = lv_label_create(end_container);
    jz_lv_apply_style_by_name(end_label, "END_TIME_LABEL", ui_smart_track_pic_search_style_d,
                              JZ_LV_ARRAY_SIZE(ui_smart_track_pic_search_style_d));

    end_time_ta = lv_textarea_create(end_container);
    lv_textarea_set_one_line(end_time_ta, true);
    if (time[0] != '\0') {
        lv_textarea_set_text(end_time_ta, time);
    } else {
        lv_textarea_set_text(end_time_ta, JZ_SMART_TRACK_SNAP_STORE_TIME_TEXT);
    }
    jz_lv_apply_style_by_name(end_time_ta, "TIME_RANGE_TA", ui_smart_track_pic_search_style_d,
                              JZ_LV_ARRAY_SIZE(ui_smart_track_pic_search_style_d));
    lv_obj_add_event_cb(end_time_ta, select_search_time_cb, LV_EVENT_CLICKED, NULL);

    lv_obj_t *search_btn_container = lv_obj_create(search_container);
    jz_lv_apply_style_by_name(search_btn_container, "SER_BTN_CONTAINER", ui_smart_track_pic_search_style_d,
                              JZ_LV_ARRAY_SIZE(ui_smart_track_pic_search_style_d));
    lv_obj_set_flex_align(search_btn_container, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_clear_flag(search_btn_container, LV_OBJ_FLAG_SCROLLABLE);

    lv_obj_t *del_btn = lv_btn_create(search_btn_container);
    jz_lv_apply_style_by_name(del_btn, "SER_BTN", ui_smart_track_pic_search_style_d,
                              JZ_LV_ARRAY_SIZE(ui_smart_track_pic_search_style_d));
    lv_obj_set_style_bg_color(del_btn, lv_color_hex(0xFFF4F4), 0);
    lv_obj_set_style_text_color(del_btn, lv_color_hex(UI_SMART_TRACK_SNAP_START_BG), 0);
    lv_obj_set_style_border_width(del_btn, 1, 0);
    lv_obj_set_style_border_color(del_btn, lv_color_hex(UI_SMART_TRACK_SNAP_START_BG), 0);
    lv_obj_add_event_cb(del_btn, del_btn_event_cb, LV_EVENT_CLICKED, parent);

    lv_obj_t *del_label = lv_label_create(del_btn);
    jz_lv_apply_style_by_name(del_label, "DEL_LABEL", ui_smart_track_pic_search_style_d,
                              JZ_LV_ARRAY_SIZE(ui_smart_track_pic_search_style_d));
    lv_obj_center(del_label);

    lv_obj_t *search_btn = lv_btn_create(search_btn_container);
    jz_lv_apply_style_by_name(search_btn, "SER_BTN", ui_smart_track_pic_search_style_d,
                              JZ_LV_ARRAY_SIZE(ui_smart_track_pic_search_style_d));
    lv_obj_set_style_bg_color(search_btn, lv_color_hex(UI_SMART_TRACK_SNAP_TOP_BAR_BTN), LV_STATE_PRESSED);
    lv_obj_add_event_cb(search_btn, search_btn_event_cb, LV_EVENT_CLICKED, parent);

    lv_obj_t *search_label = lv_label_create(search_btn);
    jz_lv_apply_style_by_name(search_label, "SER_LABEL", ui_smart_track_pic_search_style_d,
                              JZ_LV_ARRAY_SIZE(ui_smart_track_pic_search_style_d));
    lv_obj_center(search_label);
}

static lv_obj_t *create_pic_search_tab(lv_obj_t *tabview)
{
    lv_obj_t *pic_search_tab = lv_tabview_add_tab(tabview, UI_SMART_TRACK_PIC_SEARCH_TAB_TITLE);
    jz_lv_apply_style_by_name(pic_search_tab, "PIC_SEARCH_TAB", ui_smart_track_pic_search_style_d,
                              JZ_LV_ARRAY_SIZE(ui_smart_track_pic_search_style_d));
    lv_obj_set_flex_align(pic_search_tab, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START);

    /* Add the time selection and search area */
    pic_search_create(pic_search_tab);

    lv_obj_t *file_list_section = lv_obj_create(pic_search_tab);
    jz_lv_apply_style_by_name(file_list_section, "FILE_LIST_SECTION", ui_smart_track_pic_search_style_d,
                              JZ_LV_ARRAY_SIZE(ui_smart_track_pic_search_style_d));
    lv_obj_set_flex_align(file_list_section, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER);

    lv_obj_t *file_label = lv_label_create(file_list_section);
    jz_lv_apply_style_by_name(file_label, "FILE_LIST_LABEL", ui_smart_track_pic_search_style_d,
                              JZ_LV_ARRAY_SIZE(ui_smart_track_pic_search_style_d));

    search_result_label = lv_label_create(file_list_section);
    jz_lv_apply_style_by_name(search_result_label, "SEARCH_RESULT_LABEL", ui_smart_track_pic_search_style_d,
                              JZ_LV_ARRAY_SIZE(ui_smart_track_pic_search_style_d));

    return pic_search_tab;
}

/* Create the capture page */
lv_obj_t *create_smart_track_snap(lv_obj_t *parent)
{
    smart_track_config = jz_smart_track_cfg_get();
    if (im_hmi_register_ui_handler(IM_HMI_TYPE_MULTI_OBJ, smart_track_snap_ui_handler, "smart_track_snap_ui") < 0) {
        IM_LOGE("register smart track snap ui handler failed\n");
    }

    /* Create the root container */
    lv_obj_t *main_container = lv_obj_create(parent);
    jz_lv_apply_style_by_name(main_container, "MAIN_CONTAINER", ui_smart_track_snap_style_d,
                              JZ_LV_ARRAY_SIZE(ui_smart_track_snap_style_d));
    lv_obj_clear_flag(main_container, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_style_pad_row(main_container, 0, LV_STATE_DEFAULT);

    /* Create the top bar */
    lv_obj_t *top_bar = lv_obj_create(main_container);
    jz_lv_apply_style_by_name(top_bar, "TOP_BAR", ui_smart_track_snap_style_d, JZ_LV_ARRAY_SIZE(ui_smart_track_snap_style_d));
    lv_obj_clear_flag(top_bar, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_flex_align(top_bar, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);

    /* Create the back button */
    lv_obj_t *back_btn = lv_btn_create(top_bar);
    jz_lv_apply_style_by_name(back_btn, "TOP_BAR_BTN", ui_smart_track_snap_style_d,
                              JZ_LV_ARRAY_SIZE(ui_smart_track_snap_style_d));
    lv_obj_add_event_cb(back_btn, snap_back_callback, LV_EVENT_CLICKED, parent);

    /* Back button icon */
    lv_obj_t *back_icon = lv_label_create(back_btn);
    jz_lv_apply_style_by_name(back_icon, "TOP_BAR_ICON", ui_smart_track_snap_style_d,
                              JZ_LV_ARRAY_SIZE(ui_smart_track_snap_style_d));
    lv_obj_center(back_icon);

    /* Create the "capture" title */
    lv_obj_t *title_label = lv_label_create(top_bar);
    jz_lv_apply_style_by_name(title_label, "TOP_BAR_TITLE", ui_smart_track_snap_style_d,
                              JZ_LV_ARRAY_SIZE(ui_smart_track_snap_style_d));

    /* Create the tab view */
    lv_obj_t *tabview = lv_tabview_create(main_container, LV_DIR_TOP, 40);
    /* Switch pages only through the tab buttons: dragging between them is disabled. */
    lv_obj_clear_flag(lv_tabview_get_content(tabview), LV_OBJ_FLAG_SCROLLABLE);
    jz_lv_apply_style_by_name(tabview, "TABVIEW", ui_smart_track_snap_style_d, JZ_LV_ARRAY_SIZE(ui_smart_track_snap_style_d));
    lv_obj_t *tab_buttons = lv_tabview_get_tab_btns(tabview);
    lv_obj_set_style_bg_color(tab_buttons, lv_color_hex(0xF3F9FA), 0);
    lv_obj_set_style_text_color(tab_buttons, lv_color_hex(0x58757C), LV_PART_ITEMS);
    lv_obj_set_style_bg_color(tab_buttons, lv_color_hex(0xFFFFFF), LV_PART_ITEMS | LV_STATE_CHECKED);
    lv_obj_set_style_text_color(tab_buttons, lv_color_hex(UI_SMART_TRACK_SNAP_TOP_BAR_BTN), LV_PART_ITEMS | LV_STATE_CHECKED);
    lv_obj_set_style_border_color(tab_buttons, lv_color_hex(UI_SMART_TRACK_SNAP_BTN_BG), LV_PART_ITEMS | LV_STATE_CHECKED);
    lv_obj_set_style_border_width(tab_buttons, 3, LV_PART_ITEMS | LV_STATE_CHECKED);
    lv_obj_set_style_border_side(tab_buttons, LV_BORDER_SIDE_BOTTOM, LV_PART_ITEMS | LV_STATE_CHECKED);

    /* Create the capture page */
    create_snap_tab(tabview);

    /* Create the search page */
    create_pic_search_tab(tabview);

    /* One page-owned label and timer are reused for failed requests. */
    snap_fail_toast = lv_label_create(main_container);
    lv_label_set_text_static(snap_fail_toast, UI_SMART_TRACK_SNAP_FAILED);
    lv_obj_add_flag(snap_fail_toast, LV_OBJ_FLAG_IGNORE_LAYOUT | LV_OBJ_FLAG_HIDDEN);
    lv_obj_set_style_max_width(snap_fail_toast, UI_LCD_WIDTH - 40, 0);
    lv_obj_set_style_text_font(snap_fail_toast, &jz_ui_font_16, 0);
    lv_obj_set_style_text_color(snap_fail_toast, lv_color_hex(0xFFFFFF), 0);
    lv_obj_set_style_text_align(snap_fail_toast, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_set_style_bg_color(snap_fail_toast, lv_color_hex(0x333333), 0);
    lv_obj_set_style_bg_opa(snap_fail_toast, LV_OPA_COVER, 0);
    lv_obj_set_style_pad_all(snap_fail_toast, 12, 0);
    lv_obj_set_style_radius(snap_fail_toast, 8, 0);
    snap_fail_timer = lv_timer_create(snap_fail_timer_cb, 2000, snap_fail_toast);
    if (snap_fail_timer) {
        lv_timer_pause(snap_fail_timer);
    }
    lv_obj_add_event_cb(main_container, snap_page_delete_cb, LV_EVENT_DELETE, snap_fail_timer);

    return main_container;
}

/* Reuse the page-owned notice while the capture page is alive. */
static void show_snap_toast(const char *text)
{
    if (snap_fail_toast == NULL || snap_fail_timer == NULL) {
        return;
    }

    if (text != NULL) {
        lv_label_set_text_static(snap_fail_toast, text);
    }
    lv_obj_clear_flag(snap_fail_toast, LV_OBJ_FLAG_HIDDEN);
    lv_obj_align(snap_fail_toast, LV_ALIGN_BOTTOM_MID, 0, -50);
    lv_timer_reset(snap_fail_timer);
    lv_timer_resume(snap_fail_timer);
}

static void show_snap_failure_toast(void)
{
    show_snap_toast(UI_SMART_TRACK_SNAP_FAILED);
}

/**
 * @brief Hide the page-owned failure notice when its display time expires.
 * @param timer Timer whose user data is the notice label; paused after expiry.
 */
static void snap_fail_timer_cb(lv_timer_t *timer)
{
    lv_obj_t *toast = timer->user_data;

    lv_obj_add_flag(toast, LV_OBJ_FLAG_HIDDEN);
    lv_timer_pause(timer);
}

/**
 * @brief Release the notice timer before its page and label are destroyed.
 * @param e Page deletion event carrying the page-owned timer in user data.
 */
static void snap_page_delete_cb(lv_event_t *e)
{
    lv_timer_t *timer = lv_event_get_user_data(e);

    if (timer) {
        lv_timer_del(timer);
    }
    snap_fail_timer = NULL;
    snap_fail_toast = NULL;
    snap_btn = NULL;
}
