#include <stdint.h>

#include "im_log.h"
#include "im_time.h"
#include "ui.h"
#include "ui_common.h"
#include "ui_config.h"
#include "ui_language_home.h"
#include "im_status_bar.h"
#include "jz_lvgl_common.h"
#include "jz_lvgl_font.h"
#include "jz_lvgl_style.h"

#if defined(CONFIG_APP_SMART_TRACK)
#include "ui_smart_track.h"
#endif
#if defined(CONFIG_APPLICATION_SETTING_PAGE)
#include "im_setting_ui.h"
#endif
#if defined(CONFIG_APP_FACE)
#include "ui_video.h"
#endif
#if defined(CONFIG_APP_TTS)
#include "im_tts_ui.h"
#endif
#if defined(CONFIG_APP_BT)
#include "bt_app_page.h"
#endif
#if defined(CONFIG_APP_AUDIO)
#include "ui_audio.h"
#endif

/* 声明图片数据。
 * The desktop is the LVGL-native .bin (TRUE_COLOR_ALPHA 480x854) instead of
 * the PNG: the built-in decoder streams it line by line, while the PNG
 * decoder needed a ~1.6 MB temporary buffer on every full refresh, which
 * fails once the detection pipeline has churned the heap and left the
 * wallpaper blank after returning to the home page. */
#define UI_HOME_BG_ICON "home/pic/desktop_480x854.bin"

#define UI_HOME_CAM_ICON "home/pic/video_100x100.png"
#define UI_HOME_AUDIO_ICON "home/pic/audio_100x100.png"
#define UI_HOME_SETTING_ICON "home/pic/setting_100x100.png"
#define UI_HOME_SMART_TRACK_ICON "home/pic/smart_track_det_100x100.png"
#define UI_HOME_SCANCODE_ICON "home/pic/scancode_100x100.png"
#define UI_HOME_TTS_ICON "home/pic/tts_100x100.png"
#define UI_HOME_BT_ICON "home/pic/bluetooth_100x100.png"

/* 声明字体 */
#define UI_FONT_12 "S:/common/ui/fonts/lv_font_HarmonyOS_12.bin"
#define UI_FONT_16 "S:/common/ui/fonts/lv_font_HarmonyOS_16.bin"
#define UI_FONT_20 "S:/common/ui/fonts/lv_font_HarmonyOS_20.bin"

LV_FONT_DECLARE(lv_font_montserrat_14);

lv_font_t jz_ui_font_12;
lv_font_t jz_ui_font_16;
lv_font_t jz_ui_font_20;

static lv_font_t *s_font_12;
static lv_font_t *s_font_16;
static lv_font_t *s_font_20;

static uint16_t screen_width = UI_LCD_WIDTH;
static uint16_t screen_height = UI_LCD_HEIGHT;
static lv_obj_t *pages[PAGE_COUNT] = {NULL};
static page_id_t current_page = PAGE_MAIN;

/* Entries shown on the home page.
 * Audio, scan code and Bluetooth use optional placeholder entries; the rest
 * are always created, so an application that is not compiled in opens the
 * unsupported page instead of disappearing from the home screen. */
static jz_obj_config_t home_btn_configs[] = {
    {PAGE_CAM, JZ_OBJ_TYPE_BUTTON, true, 0, 0, 100, 100, LV_OPA_0, 0, UI_BTN_DEF_COLOR, UI_HOME_CAM_ICON, NULL, NULL,
     NULL},
#if defined(CONFIG_APP_HOME_ENTRY_AUDIO)
    {PAGE_AUDIO, JZ_OBJ_TYPE_BUTTON, true, 0, 0, 100, 100, LV_OPA_0, 0, UI_BTN_DEF_COLOR, UI_HOME_AUDIO_ICON, NULL,
     NULL, NULL},
#endif
    {PAGE_SMART_TRACK_DET, JZ_OBJ_TYPE_BUTTON, true, 0, 0, 100, 100, LV_OPA_0, 0, UI_BTN_DEF_COLOR, UI_HOME_SMART_TRACK_ICON,
     NULL, NULL, NULL},
#if defined(CONFIG_APP_HOME_ENTRY_SCANCODE)
    {PAGE_SCANCODE, JZ_OBJ_TYPE_BUTTON, true, 0, 0, 100, 100, LV_OPA_0, 0, UI_BTN_DEF_COLOR, UI_HOME_SCANCODE_ICON, NULL,
     NULL, NULL},
#endif
    {PAGE_TTS, JZ_OBJ_TYPE_BUTTON, true, 0, 0, 100, 100, LV_OPA_0, 0, UI_BTN_DEF_COLOR, UI_HOME_TTS_ICON, NULL, NULL,
     NULL},
#if defined(CONFIG_APP_BT)
    {PAGE_BT, JZ_OBJ_TYPE_BUTTON, true, 0, 0, 100, 100, LV_OPA_0, 0, UI_BTN_DEF_COLOR, UI_HOME_BT_ICON, NULL, NULL,
     NULL},
#endif
    {PAGE_SETTING, JZ_OBJ_TYPE_BUTTON, true, 0, 0, 100, 100, LV_OPA_0, 0, UI_BTN_DEF_COLOR, UI_HOME_SETTING_ICON, NULL,
     NULL, NULL},
};

static uint8_t home_visible_count(void)
{
    return (uint8_t)(sizeof(home_btn_configs) / sizeof(home_btn_configs[0]));
}

uint16_t get_screen_width(void)
{
    return screen_width;
}

uint16_t get_screen_height(void)
{
    return screen_height;
}

page_id_t ui_get_current_page_id(void)
{
    return current_page;
}

lv_obj_t *ui_get_page(int page_id)
{
    if ((page_id < 0) || (page_id >= PAGE_COUNT)) {
        return NULL;
    }
    return pages[page_id];
}

int ui_set_page(lv_obj_t *page, int page_id)
{
    if ((page_id < 0) || (page_id >= PAGE_COUNT)) {
        return -1;
    }
    pages[page_id] = page;
    return 0;
}

static void home_button_event_handler(lv_event_t *e)
{
    const uint16_t *page_id = (const uint16_t *)lv_event_get_user_data(e);

    ui_switch_page((page_id_t)*page_id);
}

static const char *home_page_title(page_id_t page_id)
{
    switch (page_id) {
    case PAGE_CAM:
        return UI_APP_NAME_CAM;
    case PAGE_AUDIO:
        return UI_APP_NAME_AUDIO;
    case PAGE_SETTING:
        return UI_APP_NAME_SETTING;
    case PAGE_SMART_TRACK_DET:
        return UI_APP_NAME_SMART_TRACK;
    case PAGE_SCANCODE:
        return UI_APP_NAME_SCANCODE;
    case PAGE_TTS:
        return UI_APP_NAME_TTS;
    case PAGE_BT:
        return UI_APP_NAME_BT;
    default:
        return "";
    }
}

static void unsupported_back_event_handler(lv_event_t *e)
{
    page_id_t page_id = (page_id_t)(lv_uintptr_t)lv_event_get_user_data(e);

    ui_switch_page(PAGE_MAIN);
    ui_set_page(NULL, page_id);
}

lv_obj_t *create_home_page(int page_id)
{
    lv_obj_t *page = lv_obj_create(NULL);

    if (page == NULL) {
        return NULL;
    }

    ui_set_page(page, page_id);

    lv_obj_set_size(page, get_screen_width(), get_screen_height());
    lv_obj_set_style_bg_opa(page, LV_OPA_COVER, LV_PART_MAIN);
    lv_obj_set_style_bg_color(page, lv_color_hex(UI_MAIN_BG_COLOR), LV_PART_MAIN);

    /* 背景图片（最底层） */
    lv_obj_t *bg_img = lv_img_create(page);
    lv_img_set_src(bg_img, GET_UI_PATH(UI_HOME_BG_ICON));
    lv_obj_set_size(bg_img, get_screen_width(), get_screen_height());
    lv_obj_align(bg_img, LV_ALIGN_CENTER, 0, 0);

    /* 状态栏（背景图之上） */
    im_status_bar_create(page);

    /* 应用按钮容器（状态栏下方、所有背景之上） */
    lv_obj_t *btn_container = lv_obj_create(page);
    lv_obj_set_size(btn_container, get_screen_width(),
                    get_screen_height() - UI_BTN_CONTAINER_START_HEIGHT);
    lv_obj_set_style_bg_opa(btn_container, LV_OPA_0, 0);
    lv_obj_set_style_border_opa(btn_container, LV_OPA_0, 0);
    lv_obj_align(btn_container, LV_ALIGN_TOP_MID, 0, UI_STATUS_BAR_HEIGHT);

    uint8_t cols = UI_MAIN_GRID_COLUMNS;
    uint8_t rows = UI_MAIN_GRID_ROWS;
    uint8_t visible_count = home_visible_count();

    /* 列描述符 */
    static lv_coord_t col_dsc[UI_MAIN_MAX_BUTTONS + 1];
    for (uint8_t i = 0; i < cols; i++) {
        col_dsc[i] = LV_GRID_FR(1);
    }
    col_dsc[cols] = LV_GRID_TEMPLATE_LAST;

    /* 行描述符 */
    static lv_coord_t row_dsc[UI_MAIN_MAX_BUTTONS + 1];
    for (uint8_t i = 0; i < rows; i++) {
        row_dsc[i] = LV_GRID_FR(1);
    }
    row_dsc[rows] = LV_GRID_TEMPLATE_LAST;

    /* 应用网格布局 */
    lv_obj_set_layout(btn_container, LV_LAYOUT_GRID);
    lv_obj_set_grid_dsc_array(btn_container, col_dsc, row_dsc);
    lv_obj_set_style_pad_row(btn_container, 10, 0);
    lv_obj_set_style_pad_column(btn_container, 10, 0);

    /* 创建可见按钮（最后创建，确保在最上层） */
    for (uint8_t i = 0; i < visible_count; i++) {
        lv_obj_t *btn = jz_create_obj(btn_container, &home_btn_configs[i]);
        if (btn == NULL) {
            continue;
        }
        lv_obj_add_event_cb(btn, home_button_event_handler, LV_EVENT_CLICKED, &home_btn_configs[i].id);
        lv_obj_set_grid_cell(btn, LV_GRID_ALIGN_CENTER, i % cols, 1, LV_GRID_ALIGN_CENTER, i / cols, 1);
    }

    return page;
}

lv_obj_t *create_unsupported_page(int page_id)
{
    lv_obj_t *page = lv_obj_create(NULL);

    if (page == NULL) {
        return NULL;
    }

    ui_set_page(page, page_id);

    lv_obj_set_size(page, get_screen_width(), get_screen_height());
    lv_obj_set_style_bg_opa(page, LV_OPA_COVER, 0);
    lv_obj_set_style_bg_color(page, lv_color_hex(0xf0f0f0), 0);

    im_status_bar_create(page);

    lv_obj_t *title = lv_label_create(page);
    lv_label_set_text(title, home_page_title((page_id_t)page_id));
    lv_obj_set_style_text_font(title, &jz_ui_font_16, 0);
    lv_obj_align(title, LV_ALIGN_TOP_MID, 0, UI_STATUS_BAR_HEIGHT + 20);

    lv_obj_t *content = lv_obj_create(page);
    lv_obj_set_size(content, get_screen_width() - 40, get_screen_height() - UI_STATUS_BAR_HEIGHT - 120);
    lv_obj_set_style_bg_color(content, lv_color_hex(0xffffff), 0);
    lv_obj_set_style_radius(content, 8, 0);
    lv_obj_align(content, LV_ALIGN_TOP_MID, 0, UI_STATUS_BAR_HEIGHT + 60);

    lv_obj_t *content_label = lv_label_create(content);
    lv_label_set_text(content_label, UI_GENERAL_UNSUPPORTED);
    lv_obj_set_style_text_font(content_label, &jz_ui_font_16, 0);
    lv_obj_align(content_label, LV_ALIGN_CENTER, 0, 0);

    lv_obj_t *back_btn = lv_btn_create(page);
    lv_obj_set_size(back_btn, 80, 40);
    lv_obj_set_style_radius(back_btn, 5, 0);
    lv_obj_set_style_bg_color(back_btn, lv_color_hex(0x3b72c8), 0);
    lv_obj_align(back_btn, LV_ALIGN_BOTTOM_MID, 0, -20);
    lv_obj_add_event_cb(back_btn, unsupported_back_event_handler, LV_EVENT_CLICKED, (void *)(lv_uintptr_t)page_id);

    lv_obj_t *back_label = lv_label_create(back_btn);
    lv_label_set_text(back_label, UI_GENERAL_BACK);
    lv_obj_set_style_text_font(back_label, &jz_ui_font_16, 0);
    lv_obj_set_style_text_color(back_label, lv_color_hex(0xffffff), 0);
    lv_obj_center(back_label);

    return page;
}

/* Page factories for the applications enabled in this firmware. */
static void ui_create_page(page_id_t page_id)
{
    switch (page_id) {
    case PAGE_MAIN:
        (void)create_home_page(page_id);
        break;
#if defined(CONFIG_APP_FACE)
    case PAGE_CAM:
        create_video_page(page_id);
        break;
#endif
#if defined(CONFIG_APP_SMART_TRACK)
    case PAGE_SMART_TRACK_DET:
        create_smart_track_page(page_id);
        break;
#endif
#if defined(CONFIG_APPLICATION_SETTING_PAGE)
    case PAGE_SETTING:
        im_setting_ui_create_page(page_id);
        break;
#endif
#if defined(CONFIG_APP_TTS)
    case PAGE_TTS:
        (void)im_tts_ui_create_page(page_id);
        break;
#endif
#if defined(CONFIG_APP_BT)
    case PAGE_BT:
        im_bt_app_ui_create_page(page_id);
        break;
#endif
#if defined(CONFIG_APP_AUDIO)
    case PAGE_AUDIO:
        create_audio_page(page_id);
        break;
#endif
    default:
        (void)create_unsupported_page(page_id);
        break;
    }
}

void ui_switch_page(page_id_t page_id)
{
    if (page_id >= PAGE_COUNT) {
        return;
    }

    if (pages[page_id] == NULL) {
        ui_create_page(page_id);
    }

    if (pages[page_id] == NULL) {
        return;
    }

    lv_scr_load(pages[page_id]);
    lv_obj_invalidate(pages[page_id]);

    if ((current_page != page_id) && (pages[current_page] != NULL)) {
        /* A page may be reused as the screen of another page (the smart_track
         * page repurposes the active screen), so never delete the page that is
         * being shown now. */
        if (pages[current_page] != pages[page_id]) {
            lv_obj_del(pages[current_page]);
        }
        pages[current_page] = NULL;
    }
    current_page = page_id;
}

static lv_font_t *ui_font_load_or_default(const char *path, lv_font_t **slot)
{
    lv_font_t *font = lv_font_load(path);

    if (font == NULL) {
        font = (lv_font_t *)&lv_font_montserrat_14;
    }
    *slot = font;
    return font;
}

void ui_fonts_init(void)
{
    const jz_lv_font_entry_t fonts[] = {
        {12, &jz_ui_font_12},
        {16, &jz_ui_font_16},
        {20, &jz_ui_font_20},
    };
    uint64_t start_us = sys_time_get_us();

    ui_font_load_or_default(UI_FONT_12, &s_font_12);
    ui_font_load_or_default(UI_FONT_16, &s_font_16);
    ui_font_load_or_default(UI_FONT_20, &s_font_20);

    jz_ui_font_12 = *s_font_12;
    jz_ui_font_16 = *s_font_16;
    jz_ui_font_20 = *s_font_20;
    jz_lv_font_register_list(fonts, JZ_LV_ARRAY_SIZE(fonts));

    IM_LOGI("UI fonts: loaded in %u ms",
            (unsigned int)((sys_time_get_us() - start_us) / 1000U));
}

/* Launcher entry point: load fonts from the flash filesystem, then open the
 * home page. Must run before the LVGL task starts. */
void ui_main(void)
{
    ui_fonts_init();
    ui_switch_page(PAGE_MAIN);
}
