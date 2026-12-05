#include <math.h>
#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdlib.h>
#include <stdio.h>
#include <string.h>
#include "im_time_service.h"

#include "lvgl.h"
#include "jz_lvgl_widget.h"
#include "jz_lvgl_style.h"

#include "ui_audio_language.h"
#include "ui_common.h"
#include "ui_config.h"
#include "im_status_bar.h"
#include "ui_audio.h"
#include "ui_audio_record.h"
#include "im_record_cfg.h"
#include "audio_record.h"
#include "im_af_player.h"
#include "lv_port_lvgl_mutex.h"
#include "im_log.h"

/* Chinese font declaration */
extern lv_font_t jz_ui_font_16;

/* Global object variables */
static lv_obj_t *keyboard = NULL;
static lv_obj_t *search_container = NULL;
static lv_obj_t *file_list = NULL;
static lv_obj_t *start_time_ta = NULL;
static lv_obj_t *end_time_ta = NULL;

/* Audio mode state */
static unsigned char audio_cap_enabled = 1; /* Enabled by default */
static unsigned char audio_loop_enabled = 1;
static unsigned char audio_valid_enabled = 1;
static unsigned char audio_valid_for_vi_enabled = 0;
static lv_obj_t *audio_cap_duration_section = NULL;
static lv_obj_t *audio_loop_duration_section = NULL;
static lv_obj_t *audio_valid_duration_section = NULL;
static lv_obj_t *audio_valid_for_vi_duration_section = NULL;

static void set_audio_duration_visible(lv_obj_t *duration_section, bool visible)
{
    lv_obj_t *mode_row;

    if (duration_section == NULL || !lv_obj_is_valid(duration_section)) {
        return;
    }

    if (visible) {
        lv_obj_clear_flag(duration_section, LV_OBJ_FLAG_HIDDEN);
    } else {
        lv_obj_add_flag(duration_section, LV_OBJ_FLAG_HIDDEN);
    }

    mode_row = lv_obj_get_parent(duration_section);
    if (mode_row != NULL) {
        lv_obj_update_layout(mode_row);
    }
}

/* Recording control state */
static bool is_record = false;
static bool is_playing = false;
static lv_obj_t *record_save_btn = NULL;
static lv_obj_t *path_dropdown = NULL;
static im_record_cfg_t *record_config = NULL;

/* Audio file currently being played */
static char record_file_play_name[48] = {0};

typedef struct {
    lv_obj_t *year_roller;
    lv_obj_t *month_roller;
    lv_obj_t *day_roller;
    lv_obj_t *hour_roller;
} im_audio_search_date_t;

typedef struct {
    lv_obj_t *ta;
    lv_obj_t *roller_box;
    im_audio_search_date_t *search_data;
} roller_ctx_t;

// clang-format off
jz_lv_style_t ui_audio_record_style_d[] = {
    {
        "MAIN_CONTAINER",
        {
            {JZ_LV_STYLE_SET_SIZE, {.width = UI_LCD_WIDTH, .height = UI_LCD_HEIGHT}},
            {JZ_LV_STYLE_FLEX_FLOW, {.flex_flow = LV_FLEX_FLOW_COLUMN}},
            {JZ_LV_STYLE_BG_COLOR, {.color = UI_RECORD_BG_COLOR, .part = LV_PART_MAIN}},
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
            {JZ_LV_STYLE_PAD_ALL, {.num = 0, .part = LV_PART_MAIN}},
            {JZ_LV_STYLE_BG_COLOR, {.color = UI_RECORD_TOP_BAR, .part = LV_PART_MAIN}},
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
            {JZ_LV_STYLE_BG_COLOR, {.color = UI_RECORD_TOP_BAR_BTN, .part = LV_PART_MAIN}},
            {JZ_LV_STYLE_RADIUS, {.num = 5, .part = LV_PART_MAIN}},
            {JZ_LV_STYLE_PAD_LEFT, {.num = 10, .part = LV_PART_MAIN}},
            {JZ_LV_STYLE_ADD_FLAG, {.flag = LV_OBJ_FLAG_FLEX_IN_NEW_TRACK}}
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
            {JZ_LV_STYLE_SET_TEXT, {.text = UI_AUDIO_RECORD_TITLE}},
            {JZ_LV_STYLE_TEXT_FONT, {.font = &jz_ui_font_16, .part = LV_PART_MAIN}},
            {JZ_LV_STYLE_TEXT_COLOR, {.color = 0xFFFFFF, .part = LV_PART_MAIN}},
            {JZ_LV_STYLE_FLEX_GROW, {.num = 1}},
            {JZ_LV_STYLE_ALIGN, {.align = {.align = LV_ALIGN_CENTER,.x_ofs = 0,.y_ofs = 0}}}
        },
        5
    },
    {
        "TABVIEW",
        {
            {JZ_LV_STYLE_SET_SIZE, {.width = UI_LCD_WIDTH, .height = UI_LCD_HEIGHT}},
            {JZ_LV_STYLE_ALIGN, {.align = {.align = LV_ALIGN_CENTER,.x_ofs = 0,.y_ofs = 0}}},
            {JZ_LV_STYLE_BG_COLOR, {.color = UI_RECORD_BG_COLOR, .part = LV_PART_MAIN}},
            {JZ_LV_STYLE_RADIUS, {.num = 0, .part = LV_PART_MAIN}},
            {JZ_LV_STYLE_TEXT_FONT, {.font = &jz_ui_font_16, .part = LV_PART_MAIN}},
            {JZ_LV_STYLE_PAD_ALL, {.num = 0, .part = LV_PART_MAIN}},
            {JZ_LV_STYLE_FLEX_GROW, {.num = 1}}
        },
        7
    },
    {
        "SAVE_TAB",
        {
            {JZ_LV_STYLE_FLEX_FLOW, {.flex_flow = LV_FLEX_FLOW_COLUMN}},
            {JZ_LV_STYLE_PAD_ALL, {.num = 0, .part = LV_PART_MAIN}},
            {JZ_LV_STYLE_BG_COLOR, {.color = UI_RECORD_BG_COLOR, .part = LV_PART_MAIN}}
        },
        3
    },
    {
        "AUDIO_MODE_ROW",
        {
            {JZ_LV_STYLE_SET_SIZE, {.width = LV_PCT(100), .height = LV_SIZE_CONTENT}},
            {JZ_LV_STYLE_BG_OPA, {.opa = LV_OPA_TRANSP, .part = LV_PART_MAIN}},
            {JZ_LV_STYLE_BORDER_WIDTH, {.num = 0, .part = LV_PART_MAIN}},
            {JZ_LV_STYLE_PAD_ALL, {.num = 4, .part = LV_PART_MAIN}},
            {JZ_LV_STYLE_PAD_BOTTOM, {.num = 5, .part = LV_PART_MAIN}},
            {JZ_LV_STYLE_FLEX_FLOW, {.flex_flow = LV_FLEX_FLOW_COLUMN}}
        },
        6
    },
    {
        "AUDIO_CONTROL_ROW",
        {
            {JZ_LV_STYLE_FLEX_FLOW, {.flex_flow = LV_FLEX_FLOW_ROW}},
            {JZ_LV_STYLE_SET_SIZE, {.width = LV_PCT(100), .height = LV_SIZE_CONTENT}},
            {JZ_LV_STYLE_BG_OPA, {.opa = LV_OPA_TRANSP, .part = LV_PART_MAIN}},
            {JZ_LV_STYLE_BORDER_WIDTH, {.num = 0, .part = LV_PART_MAIN}},
            {JZ_LV_STYLE_PAD_ALL, {.num = 0, .part = LV_PART_MAIN}},
            {JZ_LV_STYLE_PAD_BOTTOM, {.num = 5, .part = LV_PART_MAIN}}
        },
        6
    },
    {
        "MODE_LABEL",
        {
            {JZ_LV_STYLE_TEXT_FONT, {.font = &jz_ui_font_16, .part = LV_PART_MAIN}},
            {JZ_LV_STYLE_TEXT_COLOR, {.color = 0x333333, .part = LV_PART_MAIN}},
            {JZ_LV_STYLE_FLEX_GROW, {.num = 1}}
        },
        3
    },
    {
        "DURATION_SECTION",
        {
            {JZ_LV_STYLE_FLEX_FLOW, {.flex_flow = LV_FLEX_FLOW_ROW}},
            {JZ_LV_STYLE_SET_SIZE, {.width = UI_LCD_WIDTH - 130, .height = LV_SIZE_CONTENT}},
            {JZ_LV_STYLE_BG_OPA, {.opa = LV_OPA_TRANSP, .part = LV_PART_MAIN}},
            {JZ_LV_STYLE_BORDER_WIDTH, {.num = 0, .part = LV_PART_MAIN}},
            {JZ_LV_STYLE_PAD_ALL, {.num = 6, .part = LV_PART_MAIN}},
            {JZ_LV_STYLE_PAD_TOP, {.num = 3, .part = LV_PART_MAIN}}
        },
        6
    },
    {
        "DURATION_LABEL",
        {
            {JZ_LV_STYLE_SET_TEXT, {.text = UI_AUDIO_DURATION_LABEL}},
            {JZ_LV_STYLE_TEXT_FONT, {.font = &jz_ui_font_16, .part = LV_PART_MAIN}},
            {JZ_LV_STYLE_TEXT_COLOR, {.color = 0x666666, .part = LV_PART_MAIN}}
        },
        3
    },
    {
        "DURATION_INPUT",
        {
            {JZ_LV_STYLE_SET_SIZE, {.width = 80, .height = 35}},
            {JZ_LV_STYLE_TEXT_FONT, {.font = &jz_ui_font_16, .part = LV_PART_MAIN}},
            {JZ_LV_STYLE_BG_COLOR, {.color = 0xFFFFFF, .part = LV_PART_MAIN}},
            {JZ_LV_STYLE_BORDER_WIDTH, {.num = 1, .part = LV_PART_MAIN}},
            {JZ_LV_STYLE_BORDER_COLOR, {.color = 0xCCCCCC, .part = LV_PART_MAIN}},
            {JZ_LV_STYLE_RADIUS, {.num = 4, .part = LV_PART_MAIN}},
            {JZ_LV_STYLE_PAD_ALL, {.num = 8, .part = LV_PART_MAIN}},
            {JZ_LV_STYLE_TEXT_ALIGN, {.align = {LV_TEXT_ALIGN_CENTER}, .part = LV_PART_MAIN}}
        },
        8
    },
    {
        "CONTROL_BTN_ROW",
        {
            {JZ_LV_STYLE_FLEX_FLOW, {.flex_flow = LV_FLEX_FLOW_ROW}},
            {JZ_LV_STYLE_SET_SIZE, {.width = LV_PCT(100), .height = LV_SIZE_CONTENT}},
            {JZ_LV_STYLE_BG_OPA, {.opa = LV_OPA_TRANSP, .part = LV_PART_MAIN}},
            {JZ_LV_STYLE_BORDER_WIDTH, {.num = 0, .part = LV_PART_MAIN}},
            {JZ_LV_STYLE_PAD_ALL, {.num = 5, .part = LV_PART_MAIN}},
            {JZ_LV_STYLE_PAD_TOP, {.num = 8, .part = LV_PART_MAIN}}
        },
        6
    },
    {
        "RECORD_BTN",
        {
            {JZ_LV_STYLE_SET_SIZE, {.width = 90, .height = 40}},
            {JZ_LV_STYLE_BG_COLOR, {.color = UI_RECORD_BTN_BG, .part = LV_PART_MAIN}},
            {JZ_LV_STYLE_RADIUS, {.num = 6, .part = LV_PART_MAIN}},
            {JZ_LV_STYLE_PAD_RIGHT, {.num = 8, .part = LV_PART_MAIN}}
        },
        4
    },
    {
        "RECORD_CFG_LABEL",
        {
            {JZ_LV_STYLE_SET_TEXT, {.text = UI_AUDIO_SAVE_CFG_BTN}},
            {JZ_LV_STYLE_TEXT_FONT, {.font = &jz_ui_font_16, .part = LV_PART_MAIN}},
            {JZ_LV_STYLE_TEXT_COLOR, {.color = 0xFFFFFF, .part = LV_PART_MAIN}}
        },
        3
    },
    {
        "RECORD_START_LABEL",
        {
            {JZ_LV_STYLE_SET_TEXT, {.text = UI_AUDIO_START_BTN}},
            {JZ_LV_STYLE_TEXT_FONT, {.font = &jz_ui_font_16, .part = LV_PART_MAIN}},
            {JZ_LV_STYLE_TEXT_COLOR, {.color = 0xFFFFFF, .part = LV_PART_MAIN}}
        },
        3
    },
    {
        "PATH_DROPDOWN_ROW",
        {
            {JZ_LV_STYLE_SET_SIZE, {.width = LV_PCT(100), .height = LV_SIZE_CONTENT}},
            {JZ_LV_STYLE_BG_OPA, {.opa = LV_OPA_TRANSP, .part = LV_PART_MAIN}},
            {JZ_LV_STYLE_BORDER_WIDTH, {.num = 0, .part = LV_PART_MAIN}},
            {JZ_LV_STYLE_PAD_ALL, {.num = 8, .part = LV_PART_MAIN}},
            {JZ_LV_STYLE_PAD_BOTTOM, {.num = 15, .part = LV_PART_MAIN}},
            {JZ_LV_STYLE_FLEX_FLOW, {.flex_flow = LV_FLEX_FLOW_ROW}}
        },
        6
    },
    {
        "PATH_DROPDOWN_LABEL",
        {
            {JZ_LV_STYLE_TEXT_FONT, {.font = &jz_ui_font_16, .part = LV_PART_MAIN}},
            {JZ_LV_STYLE_TEXT_COLOR, {.color = 0x333333, .part = LV_PART_MAIN}},
            {JZ_LV_STYLE_FLEX_GROW, {.num = 1}}
        },
        3
    },
    {
        "PATH_DROPDOWN",
        {
            {JZ_LV_STYLE_WIDTH_PCT, {.num = 65}},
            {JZ_LV_STYLE_TEXT_FONT, {.font = &jz_ui_font_16, .part = LV_PART_MAIN}},
            /* The arrow is drawn on LV_PART_INDICATOR with LV_SYMBOL_DOWN, a
             * FontAwesome glyph the CJK text font does not carry. Montserrat
             * ships the FontAwesome range, so give the indicator its own font
             * and leave the option text on the CJK font. */
            {JZ_LV_STYLE_TEXT_FONT, {.font = &lv_font_montserrat_16, .part = LV_PART_INDICATOR}}
        },
        3
    },
};

jz_lv_style_t ui_audio_record_play_style_d[] = {
    {
        "RECORD_PLAY_TAB",
        {
            {JZ_LV_STYLE_FLEX_FLOW, {.flex_flow = LV_FLEX_FLOW_COLUMN}},
            {JZ_LV_STYLE_PAD_ALL, {.num = 5, .part = LV_PART_MAIN}},
            {JZ_LV_STYLE_BG_COLOR, {.color = 0xFFFFFF, .part = LV_PART_MAIN}}
        },
        3
    },
    {
        "RECORD_PLAY_SER_CON",
        {
            {JZ_LV_STYLE_SET_SIZE, {.width = UI_LCD_WIDTH - 10, .height = 170}},
            {JZ_LV_STYLE_FLEX_FLOW, {.flex_flow = LV_FLEX_FLOW_COLUMN}},
            {JZ_LV_STYLE_PAD_ROW, {.num = 0, .part = LV_PART_MAIN}},
            {JZ_LV_STYLE_PAD_ALL, {.num = 0, .part = LV_PART_MAIN}},
            {JZ_LV_STYLE_BG_OPA, {.opa = LV_OPA_TRANSP, .part = LV_PART_MAIN}}
        },
        5
    },
    {
        "SER_TIME_CONTAINER",
        {
            {JZ_LV_STYLE_SET_SIZE, {.width = UI_LCD_WIDTH, .height = 60}},
            {JZ_LV_STYLE_FLEX_FLOW, {.flex_flow = LV_FLEX_FLOW_ROW}},
            {JZ_LV_STYLE_PAD_ALL, {.num = 0, .part = LV_PART_MAIN}},
            {JZ_LV_STYLE_PAD_LEFT, {.num = 10, .part = LV_PART_MAIN}},
            {JZ_LV_STYLE_BG_OPA, {.opa = LV_OPA_TRANSP, .part = LV_PART_MAIN}},
            {JZ_LV_STYLE_BORDER_WIDTH, {.num = 0, .part = LV_PART_MAIN}}
        },
        6
    },
    {
        "START_TIME_LABEL",
        {
            {JZ_LV_STYLE_WIDTH_NUM, {.num = 65}},
            {JZ_LV_STYLE_SET_TEXT, {.text = UI_RECORD_START_TIME}},
            {JZ_LV_STYLE_TEXT_ALIGN, {.align = {LV_TEXT_ALIGN_LEFT}, .part = LV_PART_MAIN}},
            {JZ_LV_STYLE_TEXT_FONT, {.font = &jz_ui_font_16, .part = LV_PART_MAIN}}
        },
        4
    },
    {
        "END_TIME_LABEL",
        {
            {JZ_LV_STYLE_WIDTH_NUM, {.num = 65}},
            {JZ_LV_STYLE_SET_TEXT, {.text = UI_RECORD_END_TIME}},
            {JZ_LV_STYLE_TEXT_ALIGN, {.align = {LV_TEXT_ALIGN_LEFT}, .part = LV_PART_MAIN}},
            {JZ_LV_STYLE_TEXT_FONT, {.font = &jz_ui_font_16, .part = LV_PART_MAIN}}
        },
        4
    },
    {
        "TIME_RANGE_TA",
        {
            {JZ_LV_STYLE_WIDTH_PCT, {.num = 40}},
            {JZ_LV_STYLE_HEIGHT_AUTO, {}},
            {JZ_LV_STYLE_TEXT_FONT, {.font = &jz_ui_font_16, .part = LV_PART_MAIN}}
        },
        3
    },
    {
        "SER_BTN_CONTAINER",
        {
            {JZ_LV_STYLE_SET_SIZE, {.width = UI_LCD_WIDTH, .height = 40}},
            {JZ_LV_STYLE_FLEX_FLOW, {.flex_flow = LV_FLEX_FLOW_ROW}},
            {JZ_LV_STYLE_PAD_ALL, {.num = 0, .part = LV_PART_MAIN}},
            {JZ_LV_STYLE_PAD_LEFT, {.num = 85, .part = LV_PART_MAIN}},
            {JZ_LV_STYLE_BG_OPA, {.opa = LV_OPA_TRANSP, .part = LV_PART_MAIN}},
            {JZ_LV_STYLE_BORDER_WIDTH, {.num = 0, .part = LV_PART_MAIN}}
        },
        6
    },
    {
        "SER_BTN",
        {
            {JZ_LV_STYLE_SET_SIZE, {.width = 90, .height = 40}},
            {JZ_LV_STYLE_BG_COLOR, {.color = UI_RECORD_BTN_BG, .part = LV_PART_MAIN}},
            {JZ_LV_STYLE_RADIUS, {.num = 4, .part = LV_PART_MAIN}},
            {JZ_LV_STYLE_TEXT_COLOR, {.color = 0xFFFFFF, .part = LV_PART_MAIN}}
        },
        4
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
        "ROLL_BOX",
        {
            {JZ_LV_STYLE_WIDTH_PCT, {.num = 90}},
            {JZ_LV_STYLE_HEIGHT_AUTO, {}},
            {JZ_LV_STYLE_BG_OPA, {.opa = LV_OPA_COVER, .part = LV_PART_MAIN | LV_STATE_DEFAULT}},
            {JZ_LV_STYLE_BG_COLOR, {.color = 0xffffff, .part = LV_PART_MAIN}},
            {JZ_LV_STYLE_PAD_ALL, {.num = 10, .part = LV_PART_MAIN}},
            {JZ_LV_STYLE_BORDER_WIDTH, {.num = 0, .part = LV_PART_MAIN}},
            {JZ_LV_STYLE_RADIUS, {.num = 12, .part = LV_PART_MAIN}},
            {JZ_LV_STYLE_FLEX_FLOW, {.flex_flow = LV_FLEX_FLOW_COLUMN}},
            {JZ_LV_STYLE_TEXT_FONT, {.font = &jz_ui_font_16, .part = LV_PART_MAIN}},
            {JZ_LV_STYLE_ALIGN, {.align = {.align = LV_ALIGN_TOP_MID,.x_ofs = 0,.y_ofs = 100}}},
            {JZ_LV_STYLE_SCROLLBAR_DIR, {.dir = LV_DIR_NONE}}
        },
        11
    },
    {
        "TIME_ROLL_BOX",
        {
            {JZ_LV_STYLE_WIDTH_PCT, {.num = 90}},
            {JZ_LV_STYLE_HEIGHT_AUTO, {}},
            {JZ_LV_STYLE_BG_OPA, {.opa = LV_OPA_COVER, .part = LV_PART_MAIN | LV_STATE_DEFAULT}},
            {JZ_LV_STYLE_BG_COLOR, {.color = 0xffffff, .part = LV_PART_MAIN}},
            {JZ_LV_STYLE_PAD_ALL, {.num = 10, .part = LV_PART_MAIN}},
            {JZ_LV_STYLE_BORDER_WIDTH, {.num = 0, .part = LV_PART_MAIN}},
            {JZ_LV_STYLE_RADIUS, {.num = 12, .part = LV_PART_MAIN}},
            {JZ_LV_STYLE_FLEX_FLOW, {.flex_flow = LV_FLEX_FLOW_ROW}},
            {JZ_LV_STYLE_TEXT_FONT, {.font = &jz_ui_font_16, .part = LV_PART_MAIN}},
            {JZ_LV_STYLE_ALIGN, {.align = {.align = LV_ALIGN_CENTER,.x_ofs = 0,.y_ofs = 0}}},
            {JZ_LV_STYLE_SCROLLBAR_DIR, {.dir = LV_DIR_NONE}}
        },
        11
    },
    {
        "TIME_ROLLER",
        {
            {JZ_LV_STYLE_WIDTH_PCT, {.num = 15}},
            {JZ_LV_STYLE_HEIGHT_AUTO},
            {JZ_LV_STYLE_BORDER_WIDTH, {.num = 0, .part = LV_PART_MAIN}},
            {JZ_LV_STYLE_RADIUS, {.num = 12, .part = LV_PART_SELECTED}}
        },
        4
    },
    {
        "TIME_ROLL_LABEL",
        {
            {JZ_LV_STYLE_TEXT_FONT, {.font = &jz_ui_font_16, .part = LV_PART_MAIN}}
        },
        1
    },
    {
        "TIME_ROLL_BTN_CON",
        {
            {JZ_LV_STYLE_SET_SIZE, {.width = LV_SIZE_CONTENT, .height = LV_SIZE_CONTENT}},
            {JZ_LV_STYLE_FLEX_FLOW, {.flex_flow = LV_FLEX_FLOW_ROW}},
            {JZ_LV_STYLE_PAD_ALL, {.num = 0, .part = LV_PART_MAIN}},
            {JZ_LV_STYLE_BG_OPA, {.opa = LV_OPA_TRANSP, .part = LV_PART_MAIN}},
            {JZ_LV_STYLE_BORDER_WIDTH, {.num = 0, .part = LV_PART_MAIN}}
        },
        5
    },
    {
        "TIME_ROLL_BTN",
        {
            {JZ_LV_STYLE_SET_SIZE, {.width = 150, .height = 40}},
            {JZ_LV_STYLE_BG_COLOR, {.color = UI_RECORD_BTN_BG, .part = LV_PART_MAIN}},
            {JZ_LV_STYLE_RADIUS, {.num = 4, .part = LV_PART_MAIN}},
            {JZ_LV_STYLE_TEXT_COLOR, {.color = 0xFFFFFF, .part = LV_PART_MAIN}}
        },
        4
    },
    {
        "FILE_LIST_SECTION",
        {
            {JZ_LV_STYLE_SET_SIZE, {.width = UI_LCD_WIDTH - 10, .height = LV_SIZE_CONTENT}},
            {JZ_LV_STYLE_FLEX_FLOW, {.flex_flow = LV_FLEX_FLOW_COLUMN}},
            {JZ_LV_STYLE_PAD_ROW, {.num = 0, .part = LV_PART_MAIN}},
            {JZ_LV_STYLE_PAD_ALL, {.num = 0, .part = LV_PART_MAIN}},
            {JZ_LV_STYLE_BG_OPA, {.opa = LV_OPA_TRANSP, .part = LV_PART_MAIN}},
            {JZ_LV_STYLE_BG_COLOR, {.color = UI_RECORD_BG_COLOR, .part = LV_PART_MAIN}},
            {JZ_LV_STYLE_PAD_VER, {.num = 0, .part = LV_PART_MAIN}},
            {JZ_LV_STYLE_PAD_HOR, {.num = 0, .part = LV_PART_MAIN}},
            {JZ_LV_STYLE_PAD_ROW, {.num = 0, .part = LV_PART_MAIN}},
            {JZ_LV_STYLE_RADIUS, {.num = 12, .part = LV_PART_MAIN}},
        },
        10
    },
    {
        "FILE_LIST_LABEL",
        {
            {JZ_LV_STYLE_WIDTH_NUM, {.num = 65}},
            {JZ_LV_STYLE_SET_TEXT, {.text = UI_RECORD_FILE_LIST}},
            {JZ_LV_STYLE_TEXT_ALIGN, {.align = {LV_TEXT_ALIGN_LEFT}, .part = LV_PART_MAIN}},
            {JZ_LV_STYLE_TEXT_FONT, {.font = &jz_ui_font_16, .part = LV_PART_MAIN}}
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

/* Audio mode switch callback */
static void audio_cap_switch_event_cb(lv_event_t *e)
{
    lv_obj_t *sw = lv_event_get_target(e);
    audio_cap_enabled = lv_obj_has_state(sw, LV_STATE_CHECKED);
    set_audio_duration_visible(audio_cap_duration_section, audio_cap_enabled);

    IM_LOGI("Audio Cap %s\n", audio_cap_enabled ? "enabled" : "disabled");
}

static void audio_loop_switch_event_cb(lv_event_t *e)
{
    lv_obj_t *sw = lv_event_get_target(e);
    audio_loop_enabled = lv_obj_has_state(sw, LV_STATE_CHECKED);
    set_audio_duration_visible(audio_loop_duration_section, audio_loop_enabled);

    IM_LOGI("Audio Loop %s\n", audio_loop_enabled ? "enabled" : "disabled");
}

static void audio_valid_switch_event_cb(lv_event_t *e)
{
    lv_obj_t *sw = lv_event_get_target(e);
    audio_valid_enabled = lv_obj_has_state(sw, LV_STATE_CHECKED);
    set_audio_duration_visible(audio_valid_duration_section, audio_valid_enabled);

    IM_LOGI("Audio Valid %s\n", audio_valid_enabled ? "enabled" : "disabled");
}

static void audio_valid_for_vi_switch_event_cb(lv_event_t *e)
{
    lv_obj_t *sw = lv_event_get_target(e);
    audio_valid_for_vi_enabled = lv_obj_has_state(sw, LV_STATE_CHECKED);
    set_audio_duration_visible(audio_valid_for_vi_duration_section, audio_valid_for_vi_enabled);

    IM_LOGI("Audio Valid for VI %s\n",
                audio_valid_for_vi_enabled ? "enabled" : "disabled");
}

/* Delete the keyboard */
static void delete_keyboard(void)
{
    if (keyboard) {
        lv_obj_del(keyboard);
        keyboard = NULL;
    }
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
            const char *duration_text = lv_textarea_get_text(ta);

            /* Keep it empty when the text area is empty or blank */
            if (duration_text == NULL || duration_text[0] == '\0' ||
                (duration_text[0] == ' ' && duration_text[1] == '\0')) {
                lv_textarea_set_text(ta, "");
                IM_LOGI("record duration cleared (empty input)\n");
            } else {
                /* Only handle non-empty input */
                int duration = atoi(duration_text);

                /* Clamp the lower bound to 0, no upper bound */
                if (duration < 0) {
                    duration = 0;
                }

                /* Refresh the text area */
                char duration_str[16];
                sprintf(duration_str, "%d", duration);
                lv_textarea_set_text(ta, duration_str);

                IM_LOGI("record duration set to %d seconds\n", duration);
            }
        }

        /* Delete the keyboard */
        delete_keyboard();
    }
}

/* Text area click event */
static void duration_textarea_event_cb(lv_event_t *e)
{
    lv_obj_t *ta = lv_event_get_target(e);

    if (keyboard == NULL) {
        keyboard = lv_keyboard_create(lv_layer_top());
        lv_obj_set_size(keyboard, LV_HOR_RES, LV_VER_RES / 3);
        lv_keyboard_set_textarea(keyboard, ta);
        lv_obj_add_event_cb(keyboard, keyboard_event_cb, LV_EVENT_ALL, NULL);
        lv_obj_align(keyboard, LV_ALIGN_BOTTOM_MID, 0, 0);
    } else {
        lv_keyboard_set_textarea(keyboard, ta);
    }
}

/* Save config button */
static void record_cfg_btn_cb(lv_event_t *e)
{
    if (is_record) {
        IM_LOGI("stop recording before changing record config\n");
        return;
    }

    record_config->save_cap_file = audio_cap_enabled;
    record_config->save_loop_file = audio_loop_enabled;
    record_config->save_valid_file = audio_valid_enabled;
    record_config->save_valid_for_vi_file = audio_valid_for_vi_enabled;
    if (audio_cap_duration_section && lv_obj_is_valid(audio_cap_duration_section)) {
        record_config->cap_file_time = atoi(lv_textarea_get_text(lv_obj_get_child(audio_cap_duration_section, 1)));
    }
    if (audio_loop_duration_section && lv_obj_is_valid(audio_loop_duration_section)) {
        record_config->loop_file_time = atoi(lv_textarea_get_text(lv_obj_get_child(audio_loop_duration_section, 1)));
    }
    if (audio_valid_duration_section && lv_obj_is_valid(audio_valid_duration_section)) {
        record_config->valid_file_time = atoi(lv_textarea_get_text(lv_obj_get_child(audio_valid_duration_section, 1)));
    }
    if (audio_valid_for_vi_duration_section && lv_obj_is_valid(audio_valid_for_vi_duration_section)) {
        record_config->valid_for_vi_file_time =
            atoi(lv_textarea_get_text(lv_obj_get_child(audio_valid_for_vi_duration_section, 1)));
    }

    /* Save path selection */
    if (path_dropdown && lv_obj_is_valid(path_dropdown)) {
        uint16_t selected = lv_dropdown_get_selected(path_dropdown);
        if (selected == 0) {
            strncpy(record_config->save_path, RECORD_FILE_PATH_FLASH, RECORD_FILE_PATH_LEN - 1);
            record_config->save_path[RECORD_FILE_PATH_LEN - 1] = '\0';
        } else if (selected == 1) {
            strncpy(record_config->save_path, RECORD_FILE_PATH_SD_CARD, RECORD_FILE_PATH_LEN - 1);
            record_config->save_path[RECORD_FILE_PATH_LEN - 1] = '\0';
        }
    }

    im_save_record_config(record_config);
    im_set_record_cfg(record_config);
}

static void record_file_play_cb(im_af_player_handle_t handle,
                                im_af_player_event_t event,
                                void *user_data)
{
    (void)handle;
    (void)user_data;

    switch (event) {
    case IM_AF_PLAYER_EVENT_COMPLETE:
    case IM_AF_PLAYER_EVENT_STOPPED:
    case IM_AF_PLAYER_EVENT_ERROR:
        if (file_list && lv_obj_is_valid(file_list) && record_file_play_name[0] != '\0') {
            uint32_t index = 0;
            lv_obj_t *child = NULL;
            while ((child = lv_obj_get_child(file_list, index)) != NULL) {
                index++;
                if (!lv_obj_has_class(child, &lv_list_btn_class)) {
                    continue;
                }
                lv_obj_t *label = lv_obj_get_child(child, 0);
                if (label == NULL || !lv_obj_has_class(label, &lv_label_class)) {
                    continue;
                }
                const char *btn_file_name = lv_label_get_text(label);
                if (btn_file_name == NULL) {
                    continue;
                }
                IM_LOGD("btn_file_name:%s %d, record_file_play_name:%s\n", btn_file_name, strlen(btn_file_name), record_file_play_name);
                if (strcmp(btn_file_name, record_file_play_name) == 0) {
                    lv_obj_set_style_bg_color(child, lv_color_hex(0xffffff), LV_STATE_DEFAULT);
                    break;
                }
            }
        }
        is_playing = false;
        break;
    default:
        break;
    }
}

void update_record_btn_status(im_record_cmd_t type, const im_record_message_t *record_msg)
{
    if (record_msg == NULL) {
        return;
    }

    switch (type) {
    case RECORD_CMD_SAVE:
        if (!record_msg->status) {
            IM_LOGE("record error!\n");
        }

        is_record = false;
        if (record_save_btn && lv_obj_is_valid(record_save_btn)) {
            lv_obj_set_style_bg_color(record_save_btn, lv_color_hex(UI_RECORD_BTN_BG), 0);
            lv_obj_t *label = lv_obj_get_child(record_save_btn, 0);
            lv_label_set_text(label, UI_AUDIO_START_BTN);
        }
        break;
    default:
        break;
    }
}

/* Record button callback: start/pause toggle */
static void record_save_btn_cb(lv_event_t *e)
{
    if (!is_record) {
        /* Start recording */
        is_record = true;

        if (record_save_btn && lv_obj_is_valid(record_save_btn)) {
            lv_obj_set_style_bg_color(record_save_btn, lv_color_hex(UI_RECORD_START_BG), 0);
            lv_obj_t *label = lv_obj_get_child(record_save_btn, 0);
            lv_label_set_text(label, UI_AUDIO_STOP_BTN);
        }

        IM_LOGD("record started\n");
        im_set_record_start_status(1);
    } else {
        /* Stop recording */
        is_record = false;
        if (record_save_btn && lv_obj_is_valid(record_save_btn)) {
            lv_obj_set_style_bg_color(record_save_btn, lv_color_hex(UI_RECORD_BTN_BG), 0);
            lv_obj_t *label = lv_obj_get_child(record_save_btn, 0);
            lv_label_set_text(label, UI_AUDIO_START_BTN);
        }

        IM_LOGD("record stopped\n");
        im_set_record_start_status(0);
    }
}

/* Back button callback */
static void record_back_callback(lv_event_t *e)
{
    IM_LOGD("record_back_callback \n");

    /* Delete the keyboard first if it is still shown */
    if (keyboard != NULL) {
        delete_keyboard();
        IM_LOGD("Keyboard closed before exit\n");
    }

    /* Get the original parent container from the user data */
    lv_obj_t *original_parent = (lv_obj_t *)lv_event_get_user_data(e);

    /* Get the root container of the record page (the whole page is deleted) */
    lv_obj_t *btn = lv_event_get_target(e);
    lv_obj_t *top_bar = lv_obj_get_parent(btn);
    lv_obj_t *main_container = lv_obj_get_parent(top_bar);

    /* Delete the record page root container */
    if (main_container) {
        lv_obj_del(main_container);
        IM_LOGD("record interface closed\n");

        /* Restore the original parent page if needed */
        if (original_parent && lv_obj_is_valid(original_parent)) {
            /* Make sure the original page is visible */
            lv_obj_clear_flag(original_parent, LV_OBJ_FLAG_HIDDEN);
            lv_obj_invalidate(original_parent);
        }
    } else {
        IM_LOGE("[AUDIO_UI] err, failed to find main container\n");
    }

    if (search_container) {
        lv_obj_t *start_container = lv_obj_get_child(search_container, 0);
        lv_obj_t *end_container = lv_obj_get_child(search_container, 1);
        if (start_container) {
            im_audio_search_date_t *start_data = (im_audio_search_date_t *)lv_obj_get_user_data(start_container);
            if (start_data) {
                lv_mem_free(start_data);
                lv_obj_set_user_data(start_container, NULL);
                IM_LOGD("Start search date data freed\n");
            }
        }
        if (end_container) {
            im_audio_search_date_t *end_data = (im_audio_search_date_t *)lv_obj_get_user_data(end_container);
            if (end_data) {
                lv_mem_free(end_data);
                lv_obj_set_user_data(end_container, NULL);
                IM_LOGD("End search date data freed\n");
            }
        }
    }
}

/* Create the audio mode row */
static lv_obj_t *create_audio_mode_row(lv_obj_t *parent, const char *mode_name, bool initial_state,
                                       lv_event_cb_t switch_cb)
{
    /* Create the mode row container */
    lv_obj_t *mode_row = lv_obj_create(parent);
    jz_lv_apply_style_by_name(mode_row, "AUDIO_MODE_ROW", ui_audio_record_style_d,
                              JZ_LV_ARRAY_SIZE(ui_audio_record_style_d));
    lv_obj_clear_flag(mode_row, LV_OBJ_FLAG_SCROLLABLE);

    /* Create the top control row (label + switch) */
    lv_obj_t *control_row = lv_obj_create(mode_row);
    jz_lv_apply_style_by_name(control_row, "AUDIO_CONTROL_ROW", ui_audio_record_style_d,
                              JZ_LV_ARRAY_SIZE(ui_audio_record_style_d));
    lv_obj_set_flex_align(control_row, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_clear_flag(control_row, LV_OBJ_FLAG_SCROLLABLE);

    /* Mode label */
    lv_obj_t *mode_label = lv_label_create(control_row);
    lv_label_set_text(mode_label, mode_name);
    jz_lv_apply_style_by_name(mode_label, "MODE_LABEL", ui_audio_record_style_d,
                              JZ_LV_ARRAY_SIZE(ui_audio_record_style_d));

    /* Switch button */
    lv_obj_t *mode_switch = lv_switch_create(control_row);
    lv_obj_add_event_cb(mode_switch, switch_cb, LV_EVENT_VALUE_CHANGED, NULL);
    if (initial_state) {
        lv_obj_add_state(mode_switch, LV_STATE_CHECKED);
    }

    return mode_row;
}

/* Create the recording duration area */
static lv_obj_t *create_duration_section(lv_obj_t *parent, int time)
{
    char time_string[16];
    snprintf(time_string, sizeof(time_string), "%d", time);

    /* Create the duration container */
    lv_obj_t *duration_section = lv_obj_create(parent);
    jz_lv_apply_style_by_name(duration_section, "DURATION_SECTION", ui_audio_record_style_d,
                              JZ_LV_ARRAY_SIZE(ui_audio_record_style_d));
    lv_obj_set_flex_align(duration_section, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_clear_flag(duration_section, LV_OBJ_FLAG_SCROLLABLE);

    /* "Recording duration (s)" label */
    lv_obj_t *duration_label = lv_label_create(duration_section);
    jz_lv_apply_style_by_name(duration_label, "DURATION_LABEL", ui_audio_record_style_d,
                              JZ_LV_ARRAY_SIZE(ui_audio_record_style_d));

    /* Duration input */
    lv_obj_t *duration_input = lv_textarea_create(duration_section);
    jz_lv_apply_style_by_name(duration_input, "DURATION_INPUT", ui_audio_record_style_d,
                              JZ_LV_ARRAY_SIZE(ui_audio_record_style_d));
    lv_textarea_set_one_line(duration_input, true);
    lv_textarea_set_text(duration_input, time_string);
    lv_obj_add_flag(duration_section, LV_OBJ_FLAG_HIDDEN);
    lv_obj_clear_flag(duration_input, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_event_cb(duration_input, duration_textarea_event_cb, LV_EVENT_CLICKED, NULL);

    return duration_section;
}

/* Create the record-save page */
lv_obj_t *create_record_save_tab(lv_obj_t *tabview)
{
    lv_obj_t *save_tab = lv_tabview_add_tab(tabview, UI_AUDIO_SAVE_TAB_TITLE);
    jz_lv_apply_style_by_name(save_tab, "SAVE_TAB", ui_audio_record_style_d, JZ_LV_ARRAY_SIZE(ui_audio_record_style_d));
    lv_obj_set_flex_align(save_tab, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_clear_flag(save_tab, LV_OBJ_FLAG_SCROLLABLE);

    /* Create the root container */
    lv_obj_t *main_cont = lv_obj_create(save_tab);
    jz_lv_apply_style_by_name(main_cont, "MAIN_CONTAINER", ui_audio_record_style_d,
                              JZ_LV_ARRAY_SIZE(ui_audio_record_style_d));
    lv_obj_set_style_pad_top(main_cont, 5, 0);
    lv_obj_set_flex_align(main_cont, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_add_flag(main_cont, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_scroll_dir(main_cont, LV_DIR_VER);

    audio_cap_enabled = record_config->save_cap_file;
    audio_loop_enabled = record_config->save_loop_file;
    audio_valid_enabled = record_config->save_valid_file;

    /* Path selection row */
    lv_obj_t *path_row = lv_obj_create(main_cont);
    jz_lv_apply_style_by_name(path_row, "PATH_DROPDOWN_ROW", ui_audio_record_style_d,
                              JZ_LV_ARRAY_SIZE(ui_audio_record_style_d));
    lv_obj_set_flex_align(path_row, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_clear_flag(path_row, LV_OBJ_FLAG_SCROLLABLE);

    /* Path label */
    lv_obj_t *path_label = lv_label_create(path_row);
    jz_lv_apply_style_by_name(path_label, "PATH_DROPDOWN_LABEL", ui_audio_record_style_d,
                              JZ_LV_ARRAY_SIZE(ui_audio_record_style_d));
    lv_label_set_text(path_label, UI_AUDIO_SAVE_PATH);

    /* Create the path dropdown */
    path_dropdown = lv_dropdown_create(path_row);
    jz_lv_apply_style_by_name(path_dropdown, "PATH_DROPDOWN", ui_audio_record_style_d,
                              JZ_LV_ARRAY_SIZE(ui_audio_record_style_d));
    lv_dropdown_set_symbol(path_dropdown, LV_SYMBOL_DOWN);

    lv_obj_t *dropdown_list = lv_dropdown_get_list(path_dropdown);
    lv_obj_set_style_text_font(dropdown_list, &jz_ui_font_16, LV_PART_MAIN);

    /* Set the dropdown options */
    const char *path_options = UI_RECORD_PATH_FLASH "\n" UI_RECORD_PATH_SD_CARD;
    lv_dropdown_set_options(path_dropdown, path_options);

    /* Select the configured entry by default */
    int selected_idx = 0;
    if (record_config->save_path[0] != '\0') {
        if (strcmp(record_config->save_path, RECORD_FILE_PATH_SD_CARD) == 0) {
            selected_idx = 1;
        } else {
            selected_idx = 0;
        }
    }
    lv_dropdown_set_selected(path_dropdown, selected_idx);

    /* 1. Audio Cap mode row */
    lv_obj_t *audio_cap_row =
        create_audio_mode_row(main_cont, UI_AUDIO_CAP_MODE, record_config->save_cap_file, audio_cap_switch_event_cb);
    audio_cap_duration_section = create_duration_section(audio_cap_row, record_config->cap_file_time);

    /* 2. Audio Loop mode row */
    lv_obj_t *audio_loop_row =
        create_audio_mode_row(main_cont, UI_AUDIO_LOOP_MODE, record_config->save_loop_file, audio_loop_switch_event_cb);
    audio_loop_duration_section = create_duration_section(audio_loop_row, record_config->loop_file_time);

    /* 3. Audio Valid mode row */
    lv_obj_t *audio_valid_row = create_audio_mode_row(main_cont, UI_AUDIO_VALID_MODE, record_config->save_valid_file,
                                                      audio_valid_switch_event_cb);
    audio_valid_duration_section = create_duration_section(audio_valid_row, record_config->valid_file_time);

    /* 4. Audio Valid for VI mode row */
    audio_valid_for_vi_enabled = record_config->save_valid_for_vi_file;
    lv_obj_t *audio_valid_for_vi_row =
        create_audio_mode_row(main_cont, UI_AUDIO_VALID_FOR_VI_MODE, audio_valid_for_vi_enabled,
                              audio_valid_for_vi_switch_event_cb);
    audio_valid_for_vi_duration_section =
        create_duration_section(audio_valid_for_vi_row, record_config->valid_for_vi_file_time);

    /* Restore visibility of the duration controls from the saved mode settings. */
    set_audio_duration_visible(audio_cap_duration_section, record_config->save_cap_file);
    set_audio_duration_visible(audio_loop_duration_section, record_config->save_loop_file);
    set_audio_duration_visible(audio_valid_duration_section, record_config->save_valid_file);
    set_audio_duration_visible(audio_valid_for_vi_duration_section, record_config->save_valid_for_vi_file);

    /* Create the control button row */
    lv_obj_t *control_button_row = lv_obj_create(main_cont);
    jz_lv_apply_style_by_name(control_button_row, "CONTROL_BTN_ROW", ui_audio_record_style_d,
                              JZ_LV_ARRAY_SIZE(ui_audio_record_style_d));
    lv_obj_set_flex_align(control_button_row, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_clear_flag(control_button_row, LV_OBJ_FLAG_SCROLLABLE);

    /* Save config button */
    lv_obj_t *record_cfg_btn = lv_btn_create(control_button_row);
    jz_lv_apply_style_by_name(record_cfg_btn, "RECORD_BTN", ui_audio_record_style_d,
                              JZ_LV_ARRAY_SIZE(ui_audio_record_style_d));
    lv_obj_add_event_cb(record_cfg_btn, record_cfg_btn_cb, LV_EVENT_CLICKED, NULL);

    lv_obj_t *record_cfg_label = lv_label_create(record_cfg_btn);
    jz_lv_apply_style_by_name(record_cfg_label, "RECORD_CFG_LABEL", ui_audio_record_style_d,
                              JZ_LV_ARRAY_SIZE(ui_audio_record_style_d));
    lv_obj_center(record_cfg_label);

    /* Start/stop recording toggle button */
    record_save_btn = lv_btn_create(control_button_row);
    jz_lv_apply_style_by_name(record_save_btn, "RECORD_BTN", ui_audio_record_style_d,
                              JZ_LV_ARRAY_SIZE(ui_audio_record_style_d));
    lv_obj_add_event_cb(record_save_btn, record_save_btn_cb, LV_EVENT_CLICKED, NULL);

    lv_obj_t *toggle_label = lv_label_create(record_save_btn);
    jz_lv_apply_style_by_name(toggle_label, "RECORD_START_LABEL", ui_audio_record_style_d,
                              JZ_LV_ARRAY_SIZE(ui_audio_record_style_d));
    lv_obj_center(toggle_label);

    return save_tab;
}

static jz_popup_time_text_t time_text = {.year = UI_SETTING_TIME_YEAR,
                                         .month = UI_SETTING_TIME_MONTH,
                                         .day = UI_SETTING_TIME_DAY,
                                         .hour = UI_SETTING_TIME_HOUR,
                                         .minute = UI_SETTING_TIME_MINUTE};

static bool im_audio_record_is_leap_year(int year)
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
        return im_audio_record_is_leap_year(year) ? 29 : 28;
    default:
        return 30;
    }
    // clang-format on
}

static void update_day_roller(lv_obj_t *day_roller, int days)
{
    static char day_options[128];
    char *p = day_options;
    for (int i = 1; i <= days; i++)
        p += sprintf(p, "%02d\n", i);
    *(p - 1) = '\0';
    lv_roller_set_options(day_roller, day_options, LV_ROLLER_MODE_NORMAL);
}

static void date_change_event_cb(lv_event_t *e)
{
    im_audio_search_date_t *search_data = (im_audio_search_date_t *)lv_event_get_user_data(e);
    if (!search_data)
        return;

    lv_obj_t *target = lv_event_get_target(e);
    char buf[8] = {0};

    if (target == search_data->year_roller || target == search_data->month_roller) {
        lv_roller_get_selected_str(search_data->year_roller, buf, sizeof(buf));
        int year = atoi(buf);
        lv_roller_get_selected_str(search_data->month_roller, buf, sizeof(buf));
        int month = atoi(buf);

        int days = get_days_in_month(year, month);
        int current_day = lv_roller_get_selected(search_data->day_roller) + 1;
        update_day_roller(search_data->day_roller, days);

        if (current_day > days) {
            current_day = days;
            lv_roller_set_selected(search_data->day_roller, current_day - 1, LV_ANIM_OFF);
        }
    } else if (target == search_data->day_roller) {
        lv_roller_get_selected_str(search_data->day_roller, buf, sizeof(buf));
    } else if (target == search_data->hour_roller) {
        lv_roller_get_selected_str(search_data->hour_roller, buf, sizeof(buf));
    }
}

static void create_search_roller(lv_obj_t *parent, time_range_t time_info)
{
    im_audio_search_date_t *search_data = (im_audio_search_date_t *)lv_mem_alloc(sizeof(im_audio_search_date_t));
    if (!search_data)
        return;

    /* year roll */
    search_data->year_roller = lv_roller_create(parent);
    jz_lv_apply_style_by_name(search_data->year_roller, "TIME_ROLLER", ui_audio_record_play_style_d,
                              JZ_LV_ARRAY_SIZE(ui_audio_record_play_style_d));
    lv_roller_set_visible_row_count(search_data->year_roller, 3);

    static char year_options[2200];
    char *p_year = year_options;
    for (int y = 1900; y <= 2099; y++)
        p_year += sprintf(p_year, "%04d\n", y);
    *(p_year - 1) = '\0';
    lv_roller_set_options(search_data->year_roller, year_options, LV_ROLLER_MODE_NORMAL);
    lv_roller_set_selected(search_data->year_roller, time_info.year - 1900, LV_ANIM_OFF);

    /* year label */
    lv_obj_t *year_label = lv_label_create(parent);
    lv_label_set_text(year_label, time_text.year);
    jz_lv_apply_style_by_name(year_label, "TIME_ROLL_LABEL", ui_audio_record_play_style_d,
                              JZ_LV_ARRAY_SIZE(ui_audio_record_play_style_d));

    /* month roll */
    search_data->month_roller = lv_roller_create(parent);
    jz_lv_apply_style_by_name(search_data->month_roller, "TIME_ROLLER", ui_audio_record_play_style_d,
                              JZ_LV_ARRAY_SIZE(ui_audio_record_play_style_d));
    lv_roller_set_options(search_data->month_roller, "01\n02\n03\n04\n05\n06\n07\n08\n09\n10\n11\n12",
                          LV_ROLLER_MODE_NORMAL);
    lv_roller_set_visible_row_count(search_data->month_roller, 3);
    lv_roller_set_selected(search_data->month_roller, time_info.month - 1, LV_ANIM_OFF);

    /* month label */
    lv_obj_t *month_label = lv_label_create(parent);
    lv_label_set_text(month_label, time_text.month);
    jz_lv_apply_style_by_name(month_label, "TIME_ROLL_LABEL", ui_audio_record_play_style_d,
                              JZ_LV_ARRAY_SIZE(ui_audio_record_play_style_d));
    /* day roll */
    search_data->day_roller = lv_roller_create(parent);
    jz_lv_apply_style_by_name(search_data->day_roller, "TIME_ROLLER", ui_audio_record_play_style_d,
                              JZ_LV_ARRAY_SIZE(ui_audio_record_play_style_d));
    update_day_roller(search_data->day_roller, 31);
    lv_roller_set_visible_row_count(search_data->day_roller, 3);
    lv_roller_set_selected(search_data->day_roller, time_info.day, LV_ANIM_OFF);

    /* day label */
    lv_obj_t *day_label = lv_label_create(parent);
    lv_label_set_text(day_label, time_text.day);
    jz_lv_apply_style_by_name(day_label, "TIME_ROLL_LABEL", ui_audio_record_play_style_d,
                              JZ_LV_ARRAY_SIZE(ui_audio_record_play_style_d));

    /* hour roll */
    search_data->hour_roller = lv_roller_create(parent);
    jz_lv_apply_style_by_name(search_data->hour_roller, "TIME_ROLLER", ui_audio_record_play_style_d,
                              JZ_LV_ARRAY_SIZE(ui_audio_record_play_style_d));

    lv_roller_set_options(
        search_data->hour_roller,
        "00\n01\n02\n03\n04\n05\n06\n07\n08\n09\n10\n11\n12\n13\n14\n15\n16\n17\n18\n19\n20\n21\n22\n23",
        LV_ROLLER_MODE_NORMAL);
    lv_roller_set_visible_row_count(search_data->hour_roller, 3);
    lv_roller_set_selected(search_data->hour_roller, time_info.hour, LV_ANIM_OFF);

    /* hour label */
    lv_obj_t *hour_label = lv_label_create(parent);
    lv_label_set_text(hour_label, time_text.hour);
    jz_lv_apply_style_by_name(hour_label, "TIME_ROLL_LABEL", ui_audio_record_play_style_d,
                              JZ_LV_ARRAY_SIZE(ui_audio_record_play_style_d));

    lv_obj_add_event_cb(search_data->year_roller, date_change_event_cb, LV_EVENT_VALUE_CHANGED, search_data);
    lv_obj_add_event_cb(search_data->month_roller, date_change_event_cb, LV_EVENT_VALUE_CHANGED, search_data);
    lv_obj_add_event_cb(search_data->day_roller, date_change_event_cb, LV_EVENT_VALUE_CHANGED, search_data);
    lv_obj_add_event_cb(search_data->hour_roller, date_change_event_cb, LV_EVENT_VALUE_CHANGED, search_data);
    lv_event_send(search_data->month_roller, LV_EVENT_VALUE_CHANGED, search_data);
    lv_obj_set_user_data(parent, search_data);
}

static void file_name_click_event(lv_event_t *e)
{
    im_af_player_task_cfg_t task_cfg;
    im_af_player_handle_t handle = IM_AF_PLAYER_INVALID_HANDLE;
    int ret;

    if (is_playing) {
        IM_LOGI("record file is playing!\n");
        return;
    }
    lv_obj_t *btn = lv_event_get_target(e);
    lv_obj_t *label = lv_obj_get_child(btn, 0);
    const char *file_name = lv_label_get_text(label);
    if (file_name == NULL) {
        IM_LOGI("file name is NULL\n");
        return;
    }

    memset(record_file_play_name, 0, sizeof(record_file_play_name));
    strncpy(record_file_play_name, file_name, sizeof(record_file_play_name) - 1);

    char fullpath[RECORD_FILE_PATH_LEN] = {0};
    im_parse_audio_file(file_name, fullpath, RECORD_FILE_PATH_LEN);

    im_af_player_task_cfg_set_default(&task_cfg);
    task_cfg.name = "record_play";
    task_cfg.pri = IM_AF_PLAYER_PRI_URGENT;
    task_cfg.event_cb = record_file_play_cb;
    ret = im_af_player_open_file(fullpath, NULL, &task_cfg, &handle);
    if (ret != IM_AF_OK) {
        IM_LOGE("open record file failed:%s ret=%d\n", fullpath, ret);
        return;
    }

    lv_obj_set_style_bg_color(btn, lv_color_hex(UI_RECORD_BTN_BG), LV_STATE_DEFAULT);
    is_playing = true;
}

static void parse_ta_time_to_range(lv_obj_t *ta, time_range_t *range)
{
    if (ta == NULL || !lv_obj_is_valid(ta) || range == NULL) {
        IM_LOGE("param is invalid\n");
        return;
    }

    memset(range, 0, sizeof(time_range_t));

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

static int compare_file_by_timestamp(const void *a, const void *b)
{
    const char *file_a = *(const char **)a;
    const char *file_b = *(const char **)b;

    long long ts_a = 0, ts_b = 0;
    parse_file_timestamp(file_a, &ts_a); // timestamp parsing for .pcm is skipped
    parse_file_timestamp(file_b, &ts_b);

    return (ts_a < ts_b) ? 1 : (ts_a > ts_b) ? -1 : 0;
}

static void search_btn_event_cb(lv_event_t *e)
{
    time_range_t start = {0};
    time_range_t end = {0};
    char audio_file_list[RECORD_FILE_COUNT][RECORD_FILE_PATH_LEN];

    parse_ta_time_to_range(start_time_ta, &start);
    parse_ta_time_to_range(end_time_ta, &end);
    int file_count = im_get_pcm_files_in_range(start, end, audio_file_list, RECORD_FILE_COUNT);

    if (file_list && lv_obj_is_valid(file_list)) {
        IM_LOGI("clean audio file list\n");
        lv_obj_clean(file_list);
    }

    if (file_count > 0) {
        IM_LOGI("found %d files:\n", file_count);
        const char *file_ptr_arr[RECORD_FILE_COUNT];
        for (int i = 0; i < file_count; i++) {
            file_ptr_arr[i] = audio_file_list[i];
        }
        qsort(file_ptr_arr, file_count, sizeof(char *), compare_file_by_timestamp);
        for (int i = 0; i < file_count; i++) {
            IM_LOGD("file name: %s\n", file_ptr_arr[i]);
            lv_obj_t *btn = lv_list_add_btn(file_list, NULL, file_ptr_arr[i]);
            lv_obj_add_event_cb(btn, file_name_click_event, LV_EVENT_CLICKED, NULL);
        }
    } else if (file_count == 0) {
        IM_LOGI("No files in time range\n");
    } else {
        IM_LOGE("Get files failed\n");
    }
    IM_LOGI("search range:%04d-%02d-%02d %02d ~ %04d-%02d-%02d %02d \n", start.year, start.month,
                start.day, start.hour, end.year, end.month, end.day, end.hour);
}

static void del_btn_event_cb(lv_event_t *e)
{
    time_range_t start = {0};
    time_range_t end = {0};

    parse_ta_time_to_range(start_time_ta, &start);
    parse_ta_time_to_range(end_time_ta, &end);
    int file_count = im_delete_pcm_files_in_range(start, end, 0);

    if (file_count > 0) {
        IM_LOGI("del %d files:\n", file_count);
        if (file_list && lv_obj_is_valid(file_list)) {
            IM_LOGI("clean audio file list\n");
            lv_obj_clean(file_list);
        }
    } else if (file_count == 0) {
        IM_LOGI("No files in time range\n");
    } else {
        IM_LOGE("del files failed\n");
    }
    IM_LOGI("search range:%04d-%02d-%02d %02d ~ %04d-%02d-%02d %02d \n", start.year, start.month,
                start.day, start.hour, end.year, end.month, end.day, end.hour);
}

static void ok_btn_event_cb(lv_event_t *e)
{
    lv_obj_t *btn = lv_event_get_target(e);
    roller_ctx_t *ctx = lv_obj_get_user_data(btn);
    im_audio_search_date_t *search_data = ctx->search_data;
    char year_str[5], month_str[3], day_str[3], hour_str[3];

    lv_roller_get_selected_str(search_data->year_roller, year_str, sizeof(year_str));
    lv_roller_get_selected_str(search_data->month_roller, month_str, sizeof(month_str));
    lv_roller_get_selected_str(search_data->day_roller, day_str, sizeof(day_str));
    lv_roller_get_selected_str(search_data->hour_roller, hour_str, sizeof(hour_str));

    char time_text[20];
    snprintf(time_text, sizeof(time_text), "%s-%s-%s-%s", year_str, month_str, day_str, hour_str);
    lv_textarea_set_text(ctx->ta, time_text);

    lv_mem_free(search_data);
    lv_obj_del(ctx->roller_box);
    lv_mem_free(ctx);
}

static void cancel_btn_event_cb(lv_event_t *e)
{
    lv_obj_t *btn = lv_event_get_target(e);
    roller_ctx_t *ctx = lv_obj_get_user_data(btn);
    if (ctx->search_data) {
        lv_mem_free(ctx->search_data);
    }
    lv_obj_del(ctx->roller_box);
    lv_mem_free(ctx);
}

static void ta_event_cb(lv_event_t *e)
{
    lv_obj_t *ta = lv_event_get_target(e);
    const char *text = lv_textarea_get_text(ta);
    time_range_t time_info = {0};
    if (text != NULL && strlen(text) > 0) {
        sscanf(text, "%d-%d-%d-%d", &time_info.year, &time_info.month, &time_info.day, &time_info.hour);

        if (time_info.month < 1 || time_info.month > 12)
            time_info.month = 0;
        if (time_info.day < 1 || time_info.day > 31)
            time_info.day = 0;
        if (time_info.hour < 0 || time_info.hour > 23)
            time_info.hour = 0;
    }

    lv_obj_t *roller_box = lv_obj_create(lv_layer_top());
    jz_lv_apply_style_by_name(roller_box, "ROLL_BOX", ui_audio_record_play_style_d,
                              JZ_LV_ARRAY_SIZE(ui_audio_record_play_style_d));
    lv_obj_set_flex_align(roller_box, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);

    lv_obj_t *time_roller = lv_obj_create(roller_box);
    jz_lv_apply_style_by_name(time_roller, "TIME_ROLL_BOX", ui_audio_record_play_style_d,
                              JZ_LV_ARRAY_SIZE(ui_audio_record_play_style_d));
    lv_obj_set_flex_align(time_roller, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    create_search_roller(time_roller, time_info);

    im_audio_search_date_t *search_data = lv_obj_get_user_data(time_roller);
    roller_ctx_t *ctx = lv_mem_alloc(sizeof(roller_ctx_t));
    ctx->ta = ta;
    ctx->roller_box = roller_box;
    ctx->search_data = search_data;

    lv_obj_t *time_btn_obj = lv_obj_create(roller_box);
    jz_lv_apply_style_by_name(time_btn_obj, "TIME_ROLL_BTN_CON", ui_audio_record_play_style_d,
                              JZ_LV_ARRAY_SIZE(ui_audio_record_play_style_d));
    lv_obj_set_flex_align(time_btn_obj, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_clear_flag(time_btn_obj, LV_OBJ_FLAG_SCROLLABLE);

    lv_obj_t *cancel_btn = lv_btn_create(time_btn_obj);
    jz_lv_apply_style_by_name(cancel_btn, "TIME_ROLL_BTN", ui_audio_record_play_style_d,
                              JZ_LV_ARRAY_SIZE(ui_audio_record_play_style_d));
    lv_obj_set_user_data(cancel_btn, ctx);
    lv_obj_add_event_cb(cancel_btn, cancel_btn_event_cb, LV_EVENT_CLICKED, NULL);

    lv_obj_t *cancel_label = lv_label_create(cancel_btn);
    lv_label_set_text(cancel_label, UI_GENERAL_BUTTON_CANCEL);
    lv_obj_set_style_text_font(cancel_label, &jz_ui_font_16, 0);
    lv_obj_center(cancel_label);

    lv_obj_t *ok_btn = lv_btn_create(time_btn_obj);
    jz_lv_apply_style_by_name(ok_btn, "TIME_ROLL_BTN", ui_audio_record_play_style_d,
                              JZ_LV_ARRAY_SIZE(ui_audio_record_play_style_d));
    lv_obj_set_user_data(ok_btn, ctx);
    lv_obj_add_event_cb(ok_btn, ok_btn_event_cb, LV_EVENT_CLICKED, NULL);

    lv_obj_t *ok_label = lv_label_create(ok_btn);
    lv_label_set_text(ok_label, UI_GENERAL_BUTTON_OK);
    lv_obj_set_style_text_font(ok_label, &jz_ui_font_16, 0);
    lv_obj_center(ok_label);
}

void record_play_search_create(lv_obj_t *parent)
{
    char time[64] = {0};
#ifdef CONFIG_TIME_SERVICE
    struct tm corrent_tm;
    im_time_get_local_tm(&corrent_tm);
    snprintf(time, sizeof(time), "%04d-%02d-%02d-%02d", corrent_tm.tm_year + 1900, corrent_tm.tm_mon + 1,
             corrent_tm.tm_mday, corrent_tm.tm_hour);
#endif
    search_container = lv_obj_create(parent);
    jz_lv_apply_style_by_name(search_container, "RECORD_PLAY_SER_CON", ui_audio_record_play_style_d,
                              JZ_LV_ARRAY_SIZE(ui_audio_record_play_style_d));
    lv_obj_set_flex_align(search_container, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER);
    lv_obj_clear_flag(search_container, LV_OBJ_FLAG_SCROLLABLE);

    lv_obj_t *start_container = lv_obj_create(search_container);
    jz_lv_apply_style_by_name(start_container, "SER_TIME_CONTAINER", ui_audio_record_play_style_d,
                              JZ_LV_ARRAY_SIZE(ui_audio_record_play_style_d));
    lv_obj_set_flex_align(start_container, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_clear_flag(start_container, LV_OBJ_FLAG_SCROLLABLE);

    lv_obj_t *start_label = lv_label_create(start_container);
    jz_lv_apply_style_by_name(start_label, "START_TIME_LABEL", ui_audio_record_play_style_d,
                              JZ_LV_ARRAY_SIZE(ui_audio_record_play_style_d));

    start_time_ta = lv_textarea_create(start_container);
    if (time[0] != '\0') {
        lv_textarea_set_text(start_time_ta, time);
    } else {
        lv_textarea_set_placeholder_text(start_time_ta, UI_RECORD_START_TIME);
    }
    jz_lv_apply_style_by_name(start_time_ta, "TIME_RANGE_TA", ui_audio_record_play_style_d,
                              JZ_LV_ARRAY_SIZE(ui_audio_record_play_style_d));
    lv_obj_add_event_cb(start_time_ta, ta_event_cb, LV_EVENT_CLICKED, NULL);

    lv_obj_t *end_container = lv_obj_create(search_container);
    jz_lv_apply_style_by_name(end_container, "SER_TIME_CONTAINER", ui_audio_record_play_style_d,
                              JZ_LV_ARRAY_SIZE(ui_audio_record_play_style_d));
    lv_obj_set_flex_align(end_container, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_clear_flag(end_container, LV_OBJ_FLAG_SCROLLABLE);

    lv_obj_t *end_label = lv_label_create(end_container);
    jz_lv_apply_style_by_name(end_label, "END_TIME_LABEL", ui_audio_record_play_style_d,
                              JZ_LV_ARRAY_SIZE(ui_audio_record_play_style_d));

    end_time_ta = lv_textarea_create(end_container);
    if (time[0] != '\0') {
        lv_textarea_set_text(end_time_ta, time);
    } else {
        lv_textarea_set_placeholder_text(end_time_ta, UI_RECORD_END_TIME);
    }
    jz_lv_apply_style_by_name(end_time_ta, "TIME_RANGE_TA", ui_audio_record_play_style_d,
                              JZ_LV_ARRAY_SIZE(ui_audio_record_play_style_d));
    lv_obj_add_event_cb(end_time_ta, ta_event_cb, LV_EVENT_CLICKED, NULL);

    lv_obj_t *search_btn_container = lv_obj_create(search_container);
    jz_lv_apply_style_by_name(search_btn_container, "SER_BTN_CONTAINER", ui_audio_record_play_style_d,
                              JZ_LV_ARRAY_SIZE(ui_audio_record_play_style_d));
    lv_obj_set_flex_align(search_btn_container, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_clear_flag(search_btn_container, LV_OBJ_FLAG_SCROLLABLE);

    lv_obj_t *del_btn = lv_btn_create(search_btn_container);
    jz_lv_apply_style_by_name(del_btn, "SER_BTN", ui_audio_record_play_style_d,
                              JZ_LV_ARRAY_SIZE(ui_audio_record_play_style_d));
    lv_obj_add_event_cb(del_btn, del_btn_event_cb, LV_EVENT_CLICKED, parent);

    lv_obj_t *del_label = lv_label_create(del_btn);
    jz_lv_apply_style_by_name(del_label, "DEL_LABEL", ui_audio_record_play_style_d,
                              JZ_LV_ARRAY_SIZE(ui_audio_record_play_style_d));
    lv_obj_center(del_label);

    lv_obj_t *search_btn = lv_btn_create(search_btn_container);
    jz_lv_apply_style_by_name(search_btn, "SER_BTN", ui_audio_record_play_style_d,
                              JZ_LV_ARRAY_SIZE(ui_audio_record_play_style_d));
    lv_obj_add_event_cb(search_btn, search_btn_event_cb, LV_EVENT_CLICKED, parent);

    lv_obj_t *search_label = lv_label_create(search_btn);
    jz_lv_apply_style_by_name(search_label, "SER_LABEL", ui_audio_record_play_style_d,
                              JZ_LV_ARRAY_SIZE(ui_audio_record_play_style_d));
    lv_obj_center(search_label);
}

lv_obj_t *create_record_play_tab(lv_obj_t *tabview)
{
    lv_obj_t *record_play_tab = lv_tabview_add_tab(tabview, UI_RECORD_PLAY_TAB_TITLE);
    jz_lv_apply_style_by_name(record_play_tab, "RECORD_PLAY_TAB", ui_audio_record_play_style_d,
                              JZ_LV_ARRAY_SIZE(ui_audio_record_play_style_d));
    lv_obj_set_flex_align(record_play_tab, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START);

    /* Add the time selection and search area */
    record_play_search_create(record_play_tab);

    lv_obj_t *file_list_section = lv_menu_section_create(record_play_tab);
    jz_lv_apply_style_by_name(file_list_section, "FILE_LIST_SECTION", ui_audio_record_play_style_d,
                              JZ_LV_ARRAY_SIZE(ui_audio_record_play_style_d));
    lv_obj_set_flex_align(file_list_section, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER);

    lv_obj_t *file_label = lv_label_create(file_list_section);
    jz_lv_apply_style_by_name(file_label, "FILE_LIST_LABEL", ui_audio_record_play_style_d,
                              JZ_LV_ARRAY_SIZE(ui_audio_record_play_style_d));

    file_list = lv_list_create(file_list_section);
    jz_lv_apply_style_by_name(file_list, "FILE_LIST", ui_audio_record_play_style_d,
                              JZ_LV_ARRAY_SIZE(ui_audio_record_play_style_d));

    return record_play_tab;
}

/* Create the recording page */
lv_obj_t *create_audio_record(lv_obj_t *parent)
{
    record_config = im_get_record_config();
    /* Create the root container */
    lv_obj_t *main_container = lv_obj_create(parent);
    jz_lv_apply_style_by_name(main_container, "MAIN_CONTAINER", ui_audio_record_style_d,
                              JZ_LV_ARRAY_SIZE(ui_audio_record_style_d));
    lv_obj_clear_flag(main_container, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_style_pad_row(main_container, 0, LV_STATE_DEFAULT);

    /* Create the top bar */
    lv_obj_t *top_bar = lv_obj_create(main_container);
    jz_lv_apply_style_by_name(top_bar, "TOP_BAR", ui_audio_record_style_d, JZ_LV_ARRAY_SIZE(ui_audio_record_style_d));
    lv_obj_clear_flag(top_bar, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_flex_align(top_bar, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);

    /* Create the back button */
    lv_obj_t *back_btn = lv_btn_create(top_bar);
    jz_lv_apply_style_by_name(back_btn, "TOP_BAR_BTN", ui_audio_record_style_d,
                              JZ_LV_ARRAY_SIZE(ui_audio_record_style_d));
    lv_obj_add_event_cb(back_btn, record_back_callback, LV_EVENT_CLICKED, parent);

    /* Back button icon */
    lv_obj_t *back_icon = lv_label_create(back_btn);
    jz_lv_apply_style_by_name(back_icon, "TOP_BAR_ICON", ui_audio_record_style_d,
                              JZ_LV_ARRAY_SIZE(ui_audio_record_style_d));
    lv_obj_center(back_icon);

    /* Create the "Recording" title */
    lv_obj_t *title_label = lv_label_create(top_bar);
    jz_lv_apply_style_by_name(title_label, "TOP_BAR_TITLE", ui_audio_record_style_d,
                              JZ_LV_ARRAY_SIZE(ui_audio_record_style_d));

    /* Create the tab view */
    lv_obj_t *tabview = lv_tabview_create(main_container, LV_DIR_TOP, 40);
    jz_lv_apply_style_by_name(tabview, "TABVIEW", ui_audio_record_style_d, JZ_LV_ARRAY_SIZE(ui_audio_record_style_d));

    /* Create the record-save page */
    create_record_save_tab(tabview);

    /* Create the record-playback page */
    create_record_play_tab(tabview);

    return main_container;
}

/**
 * @brief UI handler for record messages (dispatched by HMI, runs on the HMI thread)
 * @param msg HMI message: the command is in msg->cmd (values in im_record_cmd_t),
 *            the status is in msg->data
 */
static void im_ui_audio_record_msg_handler(const im_hmi_msg_t *msg)
{
    const im_record_message_t *payload = NULL;

    if (msg == NULL) {
        IM_LOGE("record msg is null\n");
        return;
    }

    if (msg->data != NULL && msg->len >= sizeof(im_record_message_t)) {
        payload = (const im_record_message_t *)msg->data;
    } else {
        IM_LOGE("record msg payload invalid, cmd: %d\n", msg->cmd);
        return;
    }

    lv_port_lvgl_mutex_lock();
    update_record_btn_status((im_record_cmd_t)msg->cmd, payload);
    lv_port_lvgl_mutex_unlock();
}

/**
 * @brief Register the record UI handler with HMI
 * @return 0 on success, -1 on failure
 */
int im_ui_audio_record_hmi_register(void)
{
    return im_hmi_register_ui_handler(IM_HMI_TYPE_AUDIO_RECORD, im_ui_audio_record_msg_handler, "ui_audio_record");
}
