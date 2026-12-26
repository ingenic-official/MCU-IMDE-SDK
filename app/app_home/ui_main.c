#include <stdint.h>

#include "im_log.h"
#include "ui.h"
#include "ui_common.h"
#include "ui_config.h"
#include "ui_language_home.h"
#include "ui_theme_style.h"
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
#if defined(CONFIG_APP_CLOCK)
#include "im_clock.h"
#endif
#if defined(CONFIG_APP_WEATHER_TIME)
#include "ui_weather_time.h"
#endif
#ifdef CONFIG_APP_AUDIO
#include "ui_audio.h"
#include "ui_audio_event.h"
#endif
#ifdef CONFIG_APPLICATION_SERVICES_HMI
#include "hmi_service.h"
#endif
#ifdef CONFIG_APP_AI_ASSISTANT
#include <stdbool.h>
#include <stdatomic.h>
#include <string.h>

#include "ai_assistant.h"
#include "ai_assistant_audio_backend.h"
#include "lv_port_lvgl_mutex.h"
#include "os/thread.h"
#endif

/**
 * @brief Path to the 480x854 LVGL-native portrait wallpaper.
 * @note The native decoder reads one line at a time. The PNG decoder needed
 *       a roughly 1.6 MB temporary buffer per full refresh, which could fail
 *       after the detection pipeline fragmented the heap and leave the
 *       wallpaper blank on return to the home page.
 */
#define UI_HOME_BG_ICON "home/pic/desktop_480x854.bin"

#define UI_HOME_CAM_ICON "home/pic/video_100x100.png"
#define UI_HOME_AUDIO_ICON "home/pic/audio_100x100.png"
#define UI_HOME_SETTING_ICON "home/pic/setting_100x100.png"
#define UI_HOME_SMART_TRACK_ICON "home/pic/smart_track_det_100x100.png"
#define UI_HOME_SCANCODE_ICON "home/pic/scancode_100x100.png"
#define UI_HOME_TTS_ICON "home/pic/tts_100x100.png"
#define UI_HOME_BT_ICON "home/pic/bluetooth_100x100.png"

/**
 * @name Portrait home layout parameters
 * Percentages are relative to the dimensions specified for each parameter.
 * @note The horizontal gap between icons is derived from the remaining width:
 *       `(screen width - 2 * side margin - 3 * icon width) / 2`.
 * @{
 */
/** @brief Weather card height as a percentage of the parent content area's available height. */
#define UI_HOME_PORTRAIT_WEATHER_HEIGHT_PERCENT 21
/** @brief Vertical gap from the weather card to the first app row, as a percentage of screen height. */
#define UI_HOME_PORTRAIT_WEATHER_APP_GAP_PERCENT 9
/** @brief Left and right app grid margins, each as a percentage of screen width. */
#define UI_HOME_PORTRAIT_SIDE_MARGIN_PERCENT 8
/** @brief Square app tile size as a percentage of screen width. PNG icons are scaled to this size. */
#define UI_HOME_PORTRAIT_TILE_WIDTH_PERCENT 20
/** @brief Vertical gap between app rows as a percentage of screen height. */
#define UI_HOME_PORTRAIT_ROW_GAP_PERCENT 8
/** @brief Maximum apps per row. Additional apps wrap, and the final row is left-aligned. */
#define UI_HOME_PORTRAIT_MAX_COLUMNS 3U
/** @} */

/**
 * @name Home screen font asset paths
 * @{
 */
#define UI_FONT_12 "S:/common/ui/fonts/lv_font_HarmonyOS_12.bin"
#define UI_FONT_16 "S:/common/ui/fonts/lv_font_HarmonyOS_16.bin"
#define UI_FONT_20 "S:/common/ui/fonts/lv_font_HarmonyOS_20.bin"
/** @} */

LV_FONT_DECLARE(lv_font_montserrat_14);

lv_font_t jz_ui_font_12;
lv_font_t jz_ui_font_16;
lv_font_t jz_ui_font_20;

static lv_font_t *s_font_12;
static lv_font_t *s_font_16;
static lv_font_t *s_font_20;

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

    ui_font_load_or_default(UI_FONT_12, &s_font_12);
    ui_font_load_or_default(UI_FONT_16, &s_font_16);
    ui_font_load_or_default(UI_FONT_20, &s_font_20);

    jz_ui_font_12 = *s_font_12;
    jz_ui_font_16 = *s_font_16;
    jz_ui_font_20 = *s_font_20;
    jz_lv_font_register_list(fonts, JZ_LV_ARRAY_SIZE(fonts));
}

static uint16_t screen_width = UI_LCD_WIDTH;
static uint16_t screen_height = UI_LCD_HEIGHT;
static lv_obj_t *pages[PAGE_COUNT] = {NULL};
static page_id_t current_page = PAGE_MAIN;

#define UI_HOME_APP_ENTRY_FLAGS(page, title, glyph, path, opacity, pinned) \
    {{page, JZ_OBJ_TYPE_BUTTON, true, 0, 0, 100, 100, opacity, 0, UI_BTN_DEF_COLOR, path, NULL, NULL, NULL}, title, glyph, pinned}
#define UI_HOME_APP_ENTRY(page, title, glyph, path, opacity) \
    UI_HOME_APP_ENTRY_FLAGS(page, title, glyph, path, opacity, false)

typedef struct {
    jz_obj_config_t icon;
    const char *name;
    const char *symbol;
    bool pinned;
} home_app_entry_t;

/* App availability is independent of screen layout. */
static const home_app_entry_t home_apps[] = {
#if defined(CONFIG_APP_FACE) || defined(CONFIG_APP_HOME_SHOW_UNAVAILABLE)
    UI_HOME_APP_ENTRY(PAGE_CAM, UI_APP_NAME_CAM, LV_SYMBOL_VIDEO, UI_HOME_CAM_ICON, LV_OPA_0),
#endif
#if defined(CONFIG_APP_AUDIO)
    UI_HOME_APP_ENTRY(PAGE_AUDIO, UI_APP_NAME_AUDIO, LV_SYMBOL_AUDIO, UI_HOME_AUDIO_ICON, LV_OPA_0),
#endif
#if defined(CONFIG_APP_SMART_TRACK) || defined(CONFIG_APP_HOME_SHOW_UNAVAILABLE)
    UI_HOME_APP_ENTRY(PAGE_SMART_TRACK_DET, UI_APP_NAME_SMART_TRACK, LV_SYMBOL_EYE_OPEN, UI_HOME_SMART_TRACK_ICON, LV_OPA_0),
#endif
#if defined(CONFIG_APP_HOME_ENTRY_SCANCODE)
    UI_HOME_APP_ENTRY(PAGE_SCANCODE, UI_APP_NAME_SCANCODE, LV_SYMBOL_IMAGE, UI_HOME_SCANCODE_ICON, LV_OPA_0),
#endif
#if defined(CONFIG_APP_TTS) || defined(CONFIG_APP_HOME_SHOW_UNAVAILABLE)
    UI_HOME_APP_ENTRY(PAGE_TTS, UI_APP_NAME_TTS, LV_SYMBOL_VOLUME_MAX, UI_HOME_TTS_ICON, LV_OPA_0),
#endif
#if defined(CONFIG_APP_BT)
    UI_HOME_APP_ENTRY(PAGE_BT, UI_APP_NAME_BT, LV_SYMBOL_BLUETOOTH, UI_HOME_BT_ICON, LV_OPA_0),
#endif
#if defined(CONFIG_APP_CLOCK)
    UI_HOME_APP_ENTRY(PAGE_CLOCK, UI_APP_NAME_CLOCK, LV_SYMBOL_BELL, NULL, LV_OPA_0),
#endif
    UI_HOME_APP_ENTRY(PAGE_SETTING, UI_APP_NAME_SETTING, LV_SYMBOL_SETTINGS, UI_HOME_SETTING_ICON, LV_OPA_0),
};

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
    ui_switch_page((page_id_t)(uintptr_t)lv_event_get_user_data(e));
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

    lv_obj_set_style_bg_opa(page, LV_OPA_COVER, LV_PART_MAIN);
    lv_obj_set_style_bg_color(page, lv_color_hex(UI_MAIN_BG_COLOR), LV_PART_MAIN);

    lv_obj_set_style_pad_all(page, 0, 0);
    lv_obj_set_style_border_width(page, 0, 0);
    lv_obj_clear_flag(page, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_flex_flow(page, LV_FLEX_FLOW_COLUMN);

    /* The existing wallpaper is only sized for the portrait home screen. */
    lv_obj_t *bg_img = lv_img_create(page);
    lv_obj_add_flag(bg_img, LV_OBJ_FLAG_IGNORE_LAYOUT);
    lv_img_set_src(bg_img, GET_UI_PATH(UI_HOME_BG_ICON));
    lv_obj_set_size(bg_img, LV_PCT(100), LV_PCT(100));
    lv_obj_align(bg_img, LV_ALIGN_CENTER, 0, 0);

    lv_obj_t *status_bar = im_status_bar_create(page);
    if (status_bar != NULL) {
        lv_obj_set_width(status_bar, LV_PCT(100));
    }

    /** Fill the available height below the status bar. */
    lv_obj_t *content = lv_obj_create(page);
    lv_obj_remove_style_all(content);
    lv_obj_set_width(content, LV_PCT(100));
    lv_obj_set_flex_grow(content, 1);
    lv_obj_set_flex_flow(content, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_align(content, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_START);
    lv_obj_set_style_pad_ver(content, 16, 0);
    lv_obj_set_style_pad_row(content,
                             get_screen_height() *
                             UI_HOME_PORTRAIT_WEATHER_APP_GAP_PERCENT / 100,
                             0);
    lv_obj_clear_flag(content, LV_OBJ_FLAG_SCROLLABLE);
#if defined(CONFIG_APP_WEATHER_TIME)
    ui_weather_time_home_card_create(content, LV_PCT(UI_HOME_PORTRAIT_WEATHER_HEIGHT_PERCENT));
#endif

    /**
     * Display at most three app tiles per row and wrap additional tiles.
     * Scale tile width and horizontal spacing with the available screen width.
     */
    lv_obj_t *btn_container = lv_obj_create(content);
    lv_obj_remove_style_all(btn_container);
    lv_obj_set_width(btn_container, LV_PCT(100));
    lv_obj_set_flex_grow(btn_container, 1);
    lv_obj_set_flex_flow(btn_container, LV_FLEX_FLOW_ROW_WRAP);
    lv_obj_set_flex_align(btn_container, LV_FLEX_ALIGN_START,
                          LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START);
    lv_obj_set_scroll_dir(btn_container, LV_DIR_VER);
    /** Divide the width left after side margins and three tiles between the two column gaps. */
    const lv_coord_t screen_width = get_screen_width();
    const lv_coord_t screen_height = get_screen_height();
    const lv_coord_t side_margin = screen_width *
                                   UI_HOME_PORTRAIT_SIDE_MARGIN_PERCENT / 100;
    const lv_coord_t tile_width = screen_width *
                                  UI_HOME_PORTRAIT_TILE_WIDTH_PERCENT / 100;
    const lv_coord_t available_width = screen_width - 2 * side_margin;
    lv_coord_t tile_gap = (available_width - 3 * tile_width) / 2;
    if (tile_gap < 0) {
        tile_gap = 0;
    }
    const lv_coord_t row_gap = screen_height *
                               UI_HOME_PORTRAIT_ROW_GAP_PERCENT / 100;
    lv_obj_set_style_pad_left(btn_container, side_margin, 0);
    lv_obj_set_style_pad_right(btn_container, side_margin, 0);
    lv_obj_set_style_pad_row(btn_container, row_gap, 0);
    lv_obj_set_style_pad_column(btn_container, tile_gap, 0);

    size_t column = 0U;
    for (size_t i = 0; i < JZ_LV_ARRAY_SIZE(home_apps); i++) {
        const jz_obj_config_t *app = &home_apps[i].icon;
        lv_obj_t *btn = jz_create_obj(btn_container, app);
        if (btn == NULL) {
            continue;
        }
        lv_obj_set_size(btn, tile_width, tile_width);
        if (column == UI_HOME_PORTRAIT_MAX_COLUMNS) {
            lv_obj_add_flag(btn, LV_OBJ_FLAG_FLEX_IN_NEW_TRACK);
            column = 0U;
        }
        column++;
        lv_obj_clear_flag(btn, LV_OBJ_FLAG_SCROLLABLE);
        if (app->bg_img_path != NULL) {
            lv_obj_t *icon = lv_obj_get_child(btn, 0);
            const uint16_t zoom = (uint16_t)((tile_width * LV_IMG_ZOOM_NONE) / app->width);
            lv_img_set_zoom(icon, zoom);
            lv_obj_center(icon);
        }
#if defined(CONFIG_APP_CLOCK)
        if (app->id == PAGE_CLOCK) {
            im_clock_home_icon_create(btn);
        }
#endif
        lv_obj_add_event_cb(btn, home_button_event_handler, LV_EVENT_CLICKED, (void *)(uintptr_t)app->id);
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
#if defined(CONFIG_APP_CLOCK)
    case PAGE_CLOCK:
        im_clock_create_page(page_id);
        break;
#endif
#if defined(CONFIG_APP_WEATHER_TIME)
    case PAGE_WEATHER_TIME:
        ui_weather_time_create_page(page_id);
        break;
#endif
    default:
        (void)create_unsupported_page(page_id);
        break;
    }
}

static bool ui_apply_page(page_id_t page_id)
{
#ifdef CONFIG_APP_AI_ASSISTANT
    /* The launcher already owns its audio while showing either of its pages. */
    const bool from_app = current_page != PAGE_MAIN && current_page != PAGE_ALL_APPS;
#endif

    if (pages[page_id] == NULL) {
        ui_create_page(page_id);
    }

    if (pages[page_id] == NULL) {
        return false;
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

#ifdef CONFIG_APP_AI_ASSISTANT
    if (page_id == PAGE_MAIN && from_app) {
        /** Let the backend wait for the previous page to release the player before resuming. */
        (void)im_ai_assistant_audio_backend_start();
    }
#endif
    return true;
}

#ifdef CONFIG_APP_AI_ASSISTANT
/** @brief Active audio handoff timer, or NULL when idle. Its user data holds the target page. */
static lv_timer_t *s_audio_handoff_timer;
/**
 * @brief True once the worker has published the handoff result; false while the handoff is pending.
 * @note The worker stops accessing audio resources before publishing the result.
 */
static atomic_bool s_audio_handoff_done;
static int s_audio_handoff_result;

static void ui_audio_handoff_worker(void *arg)
{
    page_id_t page = (page_id_t)(uintptr_t)arg;
    int ret;

    os_thread_detach(NULL);
#if defined(CONFIG_APP_AUDIO)
    if (page == PAGE_AUDIO) {
        ret = im_ai_assistant_audio_acquire_for_page();
    } else {
        /** Release any audio reference reserved for a page that did not open. */
        ret = im_ai_assistant_audio_release_for_page();
        if (ret == 0 && page != PAGE_MAIN) {
            ret = im_ai_assistant_audio_backend_stop();
        }
    }
#else
    ret = im_ai_assistant_audio_backend_stop();
#endif
    s_audio_handoff_result = ret;
    atomic_store(&s_audio_handoff_done, true);
}

static void ui_audio_handoff_failed(page_id_t page, int ret)
{
    IM_LOGE("ui: audio handoff for page %d failed, ret=%d", (int)page, ret);
#if LV_USE_MSGBOX
    lv_obj_t *box = lv_msgbox_create(NULL, NULL, UI_HOME_PAGE_OPEN_FAILED, NULL, true);
    if (box != NULL) {
        lv_obj_set_style_text_font(box, &jz_ui_font_16, 0);
        lv_obj_center(box);
    }
#endif
}

static void ui_audio_handoff_start(page_id_t page);

static void ui_audio_handoff_check(lv_timer_t *timer)
{
    page_id_t page = (page_id_t)(uintptr_t)timer->user_data;
    int ret;

    if (!atomic_load(&s_audio_handoff_done)) {
        return;
    }
    ret = s_audio_handoff_result;
    lv_timer_del(timer);
    s_audio_handoff_timer = NULL;

    if (ret != 0) {
        ui_audio_handoff_failed(page, ret);
        return;
    }
    /** Treat PAGE_MAIN as a rollback: release the reserved audio reference without switching pages. */
    if (page != PAGE_MAIN) {
        if (ui_apply_page(page)) {
            return;
        }
        ui_audio_handoff_failed(page, -1);
#if defined(CONFIG_APP_AUDIO)
        if (page == PAGE_AUDIO) {
            ui_audio_handoff_start(PAGE_MAIN);
            return;
        }
#endif
    }
    (void)im_ai_assistant_audio_backend_start();
}

static void ui_audio_handoff_start(page_id_t page)
{
    void *target = (void *)(uintptr_t)page;

    atomic_store(&s_audio_handoff_done, false);
    s_audio_handoff_timer = lv_timer_create(ui_audio_handoff_check, 50U, target);
    if (s_audio_handoff_timer != NULL) {
        if (os_thread_create("ui_audio_handoff", 12 * 1024, ui_audio_handoff_worker, target) != NULL) {
            return;
        }
        lv_timer_del(s_audio_handoff_timer);
        s_audio_handoff_timer = NULL;
    }
    ui_audio_handoff_failed(page, -1);
}

static bool im_home_resolve_voice_app(uint32_t app_id, page_id_t *page)
{
    if (page == NULL) {
        return false;
    }

    switch ((va_hmi_app_id_t)app_id) {
#ifdef CONFIG_APP_FACE
    case VA_HMI_APP_ID_CAMERA:
        *page = PAGE_CAM;
        return true;
#endif
#ifdef CONFIG_APP_AUDIO
    case VA_HMI_APP_ID_AUDIO:
        *page = PAGE_AUDIO;
        return true;
#endif
#ifdef CONFIG_APPLICATION_SETTING_PAGE
    case VA_HMI_APP_ID_SETTINGS:
        *page = PAGE_SETTING;
        return true;
#endif
#ifdef CONFIG_APP_SMART_TRACK
    case VA_HMI_APP_ID_SMART_TRACK:
        *page = PAGE_SMART_TRACK_DET;
        return true;
#endif
#ifdef CONFIG_APP_TTS
    case VA_HMI_APP_ID_TTS:
        *page = PAGE_TTS;
        return true;
#endif
#ifdef CONFIG_APP_BT
    case VA_HMI_APP_ID_BLUETOOTH:
        *page = PAGE_BT;
        return true;
#endif
#ifdef CONFIG_APP_CLOCK
    case VA_HMI_APP_ID_CLOCK:
        *page = PAGE_CLOCK;
        return true;
#endif
#ifdef CONFIG_APP_WEATHER_TIME
    case VA_HMI_APP_ID_WEATHER_TIME:
        *page = PAGE_WEATHER_TIME;
        return true;
#endif
    default:
        return false;
    }
}

static void im_home_open_app_async(void *arg)
{
    page_id_t page = (page_id_t)(uintptr_t)arg;

    /** Switch only from home so the active app can run its Back button cleanup. */
    if (current_page == PAGE_MAIN) {
        ui_switch_page(page);
    }
}

static void im_home_open_app_handler(uint32_t app_id)
{
    page_id_t page;

    if (!im_home_resolve_voice_app(app_id, &page)) {
        IM_LOGW("voice assistant: unknown app id %u", (unsigned)app_id);
        return;
    }

    /** Queue the page switch on the LVGL thread because it may stop the cloud backend. */
    lv_port_lvgl_mutex_lock();
    if (current_page == PAGE_MAIN &&
        lv_async_call(im_home_open_app_async, (void *)(uintptr_t)page) != LV_RES_OK) {
        IM_LOGW("voice assistant: cannot schedule page %u", (unsigned)page);
    }
    lv_port_lvgl_mutex_unlock();
}
#endif

void ui_switch_page(page_id_t page_id)
{
    if (page_id >= PAGE_COUNT) {
        return;
    }
#ifdef CONFIG_APP_AI_ASSISTANT
    if (s_audio_handoff_timer != NULL) {
        return;
    }
    /** Block direct switches to other apps so the Audio page can stop recording and playback on exit. */
    if (current_page == PAGE_AUDIO && page_id != PAGE_MAIN && page_id != PAGE_AUDIO) {
        return;
    }
    /* Opening the directory itself does not hand off audio. Starting an app
     * from the directory follows the same rules as starting it from home. */
    if ((current_page == PAGE_MAIN || current_page == PAGE_ALL_APPS) &&
        page_id != PAGE_MAIN && page_id != PAGE_ALL_APPS &&
        page_id != PAGE_SETTING && page_id != PAGE_CLOCK && page_id != PAGE_WEATHER_TIME) {
        ui_audio_handoff_start(page_id);
        return;
    }
#endif
    (void)ui_apply_page(page_id);
}

#if defined(CONFIG_APP_AI_ASSISTANT) || defined(CONFIG_APP_AUDIO)
/**
 * @brief Dispatch voice-assistant HMI messages by command.
 * @note HMI supports only one UI handler per message type.
 */
static void im_home_voice_ui_handler(const im_hmi_msg_t *msg)
{
#ifdef CONFIG_APP_AI_ASSISTANT
    if (msg->cmd == VA_HMI_UI_CMD_STATUS_CHANGED) {
        im_status_bar_update_assistant();
        return;
    }
    if (msg->cmd == VA_HMI_UI_CMD_OPEN_APP) {
        va_hmi_open_app_payload_t payload;

        if (msg->data == NULL || msg->len != sizeof(payload)) {
            IM_LOGW("voice assistant: invalid open-app payload len=%u",
                    (unsigned)msg->len);
            return;
        }
        memcpy(&payload, msg->data, sizeof(payload));
        im_home_open_app_handler(payload.app_id);
        return;
    }
#endif
#ifdef CONFIG_APP_AUDIO
    im_audio_hmi_event_handler(msg);
#endif
}
#endif

/* Launcher entry point: load fonts from the flash filesystem, then open the
 * home page. Must run before the LVGL task starts. */
void ui_main(void)
{
    lv_disp_t *display = lv_disp_get_default();

    if (display != NULL) {
        screen_width = lv_disp_get_hor_res(display);
        screen_height = lv_disp_get_ver_res(display);
    }
    ui_fonts_init();
#if defined(CONFIG_APP_CLOCK)
    im_clock_init();
#endif
    ui_switch_page(PAGE_MAIN);
#if defined(CONFIG_APP_AI_ASSISTANT) || defined(CONFIG_APP_AUDIO)
    im_hmi_register_ui_handler(IM_HMI_TYPE_VOICE_ASSISTANT,
                               im_home_voice_ui_handler, "voice_ui");
#endif
}
