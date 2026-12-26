#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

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
#include "ui_panel_icons_landscape.h"
#include "ui_panel_paint_landscape.h"
#include "ui_panel_theme.h"

#if defined(CONFIG_TIME_SERVICE)
#include "im_time_service.h"
#endif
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
#include <stdatomic.h>

#include "ai_assistant.h"
#include "ai_assistant_audio_backend.h"
#include "lv_port_lvgl_mutex.h"
#include "os/thread.h"
#endif

#define UI_HOME_CAM_ICON "home/pic/video_100x100.png"
#define UI_HOME_AUDIO_ICON "home/pic/audio_100x100.png"
#define UI_HOME_SMART_TRACK_ICON "home/pic/smart_track_det_100x100.png"
#define UI_HOME_SCANCODE_ICON "home/pic/scancode_100x100.png"
#define UI_HOME_TTS_ICON "home/pic/tts_100x100.png"
#define UI_HOME_BT_ICON "home/pic/bluetooth_100x100.png"

/* 声明字体 */
#define UI_FONT_12 "S:/common/ui/fonts/lv_font_HarmonyOS_12.bin"
#define UI_FONT_16 "S:/common/ui/fonts/lv_font_HarmonyOS_16.bin"
#define UI_FONT_20 "S:/common/ui/fonts/lv_font_HarmonyOS_20.bin"

LV_FONT_DECLARE(lv_font_montserrat_14);
LV_FONT_DECLARE(ui_panel_font_cjk_20);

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
    /* HarmonyOS 20 has a smaller subset than the 16 px font. Keep the
     * original glyphs and use the embedded 20 px subset for missing ones. */
    jz_ui_font_20.fallback = &ui_panel_font_cjk_20;
    jz_lv_font_register_list(fonts, JZ_LV_ARRAY_SIZE(fonts));
}

static uint16_t screen_width = UI_LCD_WIDTH;
static uint16_t screen_height = UI_LCD_HEIGHT;
static lv_obj_t *pages[PAGE_COUNT] = {NULL};
static page_id_t current_page = PAGE_MAIN;

typedef struct {
    jz_obj_config_t icon;
    const char *name;
    const char *symbol;
    bool pinned;
} home_app_entry_t;

static void landscape_panel_create(lv_obj_t *page, const home_app_entry_t *apps, size_t count);
static void landscape_panel_create_all_apps(const home_app_entry_t *apps, size_t count);

#define UI_HOME_APP_ENTRY_FLAGS(page, title, glyph, path, opacity, pinned) \
    {{page, JZ_OBJ_TYPE_BUTTON, true, 0, 0, 100, 100, opacity, 0, UI_BTN_DEF_COLOR, path, NULL, NULL, NULL}, title, glyph, pinned}
#define UI_HOME_APP_ENTRY(page, title, glyph, path, opacity) \
    UI_HOME_APP_ENTRY_FLAGS(page, title, glyph, path, opacity, false)
#define UI_HOME_PANEL_PIN(page, title, glyph) \
    UI_HOME_APP_ENTRY_FLAGS(page, title, glyph, NULL, LV_OPA_COVER, true)

/* 横屏首页入口列表，与竖屏 ui_main.c 中的列表完全独立。 */
static const home_app_entry_t home_apps[] = {
#if defined(CONFIG_APP_CLOCK)
    UI_HOME_PANEL_PIN(PAGE_CLOCK, UI_APP_NAME_CLOCK, LV_SYMBOL_BELL),
#endif
#if defined(CONFIG_APP_WEATHER_TIME)
    UI_HOME_PANEL_PIN(PAGE_WEATHER_TIME, UI_HOME_WEATHER, LV_SYMBOL_GPS),
#endif
    UI_HOME_PANEL_PIN(PAGE_COUNT, UI_HOME_DASHBOARD, LV_SYMBOL_CHARGE),
#if defined(CONFIG_APPLICATION_SETTING_PAGE)
    UI_HOME_PANEL_PIN(PAGE_SETTING, UI_APP_NAME_SETTING, LV_SYMBOL_SETTINGS),
#endif
    UI_HOME_PANEL_PIN(PAGE_COUNT, UI_HOME_CALENDAR, LV_SYMBOL_LIST),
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

    lv_obj_set_size(page, get_screen_width(), get_screen_height());
    landscape_panel_create(page, home_apps, JZ_LV_ARRAY_SIZE(home_apps));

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
    case PAGE_ALL_APPS:
        landscape_panel_create_all_apps(home_apps, JZ_LV_ARRAY_SIZE(home_apps));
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
        /* 旧页面可能在切页之后才释放播放器，交给后台等到资源空闲再恢复。 */
        (void)im_ai_assistant_audio_backend_start();
    }
#endif
    return true;
}

#ifdef CONFIG_APP_AI_ASSISTANT
/* 非 NULL 表示有交接请求，目标页随定时器传递。 */
static lv_timer_t *s_audio_handoff_timer;
/* 0 = 交接中，1 = 后台已写入结果。发布结果后后台不再操作资源。 */
static atomic_bool s_audio_handoff_done;
static int s_audio_handoff_result;

static void ui_audio_handoff_worker(void *arg)
{
    int ret;

    os_thread_detach(NULL);
#if defined(CONFIG_APP_AUDIO)
    page_id_t page = (page_id_t)(uintptr_t)arg;
    if (page == PAGE_AUDIO) {
        ret = im_ai_assistant_audio_acquire_for_page();
    } else {
        /* 首页没有活动的 Audio 页；收回可能遗留的预申请引用。 */
        ret = im_ai_assistant_audio_release_for_page();
        if (ret == 0 && page != PAGE_MAIN) {
            ret = im_ai_assistant_audio_backend_stop();
        }
    }
#else
    (void)arg;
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
    /* PAGE_MAIN 是回滚任务：只归还预申请的 Audio 引用，不切页。 */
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

    /* 不从 App 内直接切页：那样会跳过其返回按钮的退出清理。 */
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

    /* HMI 只投递；实际切页可能停止云后端，交给 LVGL 线程执行。 */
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
    /* Audio 页只能经返回按钮退出，先停止自己的录音和背景播放。 */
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
/* HMI 对每个消息类型只保留一个 UI handler，在应用层按 cmd 分发。 */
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

/* Retain only the selected page number across navigation. */
static unsigned int s_home_index;
static struct {
    lv_obj_t *view, *previous, *next, *label;
    lv_coord_t width;
    unsigned int count;
} s_pager;
static struct {
    lv_obj_t *time, *date, *alarm;
    lv_timer_t *timer;
} s_clock;

static lv_coord_t panel_margin(void)
{
    return LV_CLAMP(10, get_screen_width() / 32, 32);
}

static lv_coord_t panel_columns(lv_coord_t width, lv_coord_t gap)
{
    return LV_CLAMP(1, (width + gap) / (130 + gap), 4);
}

static void panel_root(lv_obj_t *root)
{
    lv_obj_remove_style_all(root);
    lv_obj_clear_flag(root, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_style_bg_opa(root, LV_OPA_COVER, 0);
    lv_obj_set_style_bg_color(root, lv_color_hex(ui_panel_palette()->bg), 0);
    ui_panel_paint(root, UI_PANEL_PAINT_PAGE);
    im_status_bar_create_panel(root);
}

static void panel_navigate(lv_event_t *event)
{
    ui_switch_page((page_id_t)(uintptr_t)lv_event_get_user_data(event));
}

static lv_obj_t *panel_button(lv_obj_t *parent, const char *text, const lv_font_t *font,
                              lv_coord_t width, lv_coord_t height)
{
    const ui_panel_palette_t *p = ui_panel_palette();
    lv_obj_t *obj = lv_btn_create(parent);
    lv_obj_remove_style_all(obj);
    lv_obj_set_size(obj, width, height);
    ui_panel_surface(obj, p->action, p->line);
    lv_obj_set_style_bg_color(obj, lv_color_hex(p->pressed), LV_STATE_PRESSED);
    lv_obj_set_style_opa(obj, LV_OPA_50, LV_STATE_DISABLED);
    lv_obj_center(ui_panel_label(obj, text, font, p->ink));
    return obj;
}

static ui_panel_icon_t panel_entry_icon(const home_app_entry_t *entry)
{
    switch (entry->icon.id) {
    case PAGE_CLOCK: return UI_PANEL_ICON_ALARM;
    case PAGE_WEATHER_TIME: return UI_PANEL_ICON_WEATHER;
    case PAGE_SETTING: return UI_PANEL_ICON_SETTINGS;
    case PAGE_COUNT:
        if (strcmp(entry->symbol, LV_SYMBOL_CHARGE) == 0) return UI_PANEL_ICON_GAUGE;
        if (strcmp(entry->symbol, LV_SYMBOL_LIST) == 0) return UI_PANEL_ICON_CALENDAR;
        if (strcmp(entry->symbol, LV_SYMBOL_LOOP) == 0) return UI_PANEL_ICON_TIMER;
        break;
    default: break;
    }
    return UI_PANEL_ICON_NONE;
}

static const char *panel_entry_description(ui_panel_icon_t icon)
{
    switch (icon) {
    case UI_PANEL_ICON_ALARM: return UI_HOME_DESC_ALARM;
    case UI_PANEL_ICON_WEATHER: return UI_HOME_DESC_WEATHER;
    case UI_PANEL_ICON_SETTINGS: return UI_HOME_DESC_SETTINGS;
    default: return NULL;
    }
}

static lv_obj_t *panel_tile(lv_obj_t *parent, const home_app_entry_t *entry,
                            lv_coord_t width, lv_coord_t height)
{
    const ui_panel_palette_t *p = ui_panel_palette();
    const bool navigable = entry->icon.id != PAGE_COUNT;
    const ui_panel_icon_t icon = panel_entry_icon(entry);
    const char *description = (height >= 133) ? panel_entry_description(icon) : NULL;
    const bool compact = height < 70;
    const lv_coord_t pad = height >= 110 ? 16 : 8;
    const lv_coord_t badge_size = height >= 110 ? 47 : height >= 80 ? 34 : 27;
    lv_obj_t *tile = ui_panel_box(parent);
    lv_obj_add_flag(tile, LV_OBJ_FLAG_SCROLL_CHAIN_HOR | LV_OBJ_FLAG_SCROLL_CHAIN_VER);
    lv_obj_set_size(tile, width, height);
    ui_panel_surface(tile, p->surface, p->line);
    /* App tiles scroll; keep their paint on LVGL's native fast gradient path. */
    static const uint32_t ends[] = {0x0c1822, 0x151f30, 0xfaf7ef, 0xf9f2fb};
    lv_obj_set_style_bg_color(tile, lv_color_hex(p->card), 0);
    lv_obj_set_style_bg_grad_color(tile, lv_color_hex(ends[ui_panel_theme_get()]), 0);
    lv_obj_set_style_bg_grad_dir(tile, LV_GRAD_DIR_VER, 0);
    if (ui_panel_theme_get() == UI_PANEL_NEON) {
        lv_obj_set_style_radius(tile, 11, 0);
    }
    lv_obj_t *badge;
    if (icon != UI_PANEL_ICON_NONE) {
        badge = ui_panel_badge(tile, icon, badge_size, badge_size >= 47 ? 27 : 20);
    } else {
        badge = ui_panel_box(tile);
        ui_panel_surface(badge, p->raised, p->line);
        lv_obj_set_size(badge, badge_size, badge_size);
        lv_obj_center(ui_panel_label(badge, entry->symbol, &lv_font_montserrat_16, p->accent));
    }
    lv_obj_align(badge, compact ? LV_ALIGN_LEFT_MID : LV_ALIGN_TOP_LEFT, pad, compact ? 0 : pad);
    lv_obj_t *label = ui_panel_label(tile, entry->name, height >= 125 ? &jz_ui_font_20 : &jz_ui_font_16, p->ink);
    lv_obj_set_width(label, compact ? width - badge_size - 3 * pad - (navigable ? 13 : 0) :
                                      width - 2 * pad - 4);
    lv_label_set_long_mode(label, LV_LABEL_LONG_DOT);
    lv_obj_align(label, compact ? LV_ALIGN_LEFT_MID : height >= 125 ? LV_ALIGN_TOP_LEFT : LV_ALIGN_BOTTOM_LEFT,
                 compact ? 2 * pad + badge_size : pad, compact ? 0 : height >= 125 ? pad + badge_size + 11 : -pad);
    if (description != NULL) {
        lv_obj_t *detail = ui_panel_label(tile, description, &jz_ui_font_16, p->muted);
        lv_obj_set_width(detail, width - 2 * pad);
        lv_label_set_long_mode(detail, LV_LABEL_LONG_DOT);
        lv_obj_align_to(detail, label, LV_ALIGN_OUT_BOTTOM_LEFT, 0, 2);
    }
    if (navigable) {
        lv_obj_add_flag(tile, LV_OBJ_FLAG_CLICKABLE);
        lv_obj_set_style_bg_color(tile, lv_color_hex(p->pressed), LV_STATE_PRESSED);
        lv_obj_align(ui_panel_icon(tile, UI_PANEL_ICON_CHEV, ui_panel_arrow_color(), 18),
                     compact ? LV_ALIGN_RIGHT_MID : LV_ALIGN_TOP_RIGHT, -pad, compact ? 0 : pad);
        lv_obj_add_event_cb(tile, panel_navigate, LV_EVENT_SHORT_CLICKED,
                            (void *)(uintptr_t)entry->icon.id);
    }
    return tile;
}

static void panel_set_text(lv_obj_t *label, const char *text)
{
    if (label != NULL && strcmp(lv_label_get_text(label), text) != 0) {
        lv_label_set_text(label, text);
    }
}

static void panel_clock_tick(lv_timer_t *timer)
{
    (void)timer;
#if defined(CONFIG_TIME_SERVICE)
    static const char *const days[] = {
        UI_HOME_WEEKDAY_SUN, UI_HOME_WEEKDAY_MON, UI_HOME_WEEKDAY_TUE,
        UI_HOME_WEEKDAY_WED, UI_HOME_WEEKDAY_THU, UI_HOME_WEEKDAY_FRI,
        UI_HOME_WEEKDAY_SAT,
    };
    struct tm now;
    char text[64];
    const bool clock_calibrated = im_time_clock_is_valid();
    if (im_time_get_local_tm(&now) == IM_OK &&
        (unsigned int)now.tm_wday < 7U) {
        snprintf(text, sizeof(text), "%02d:%02d", now.tm_hour, now.tm_min);
        panel_set_text(s_clock.time, text);
        snprintf(text, sizeof(text), UI_HOME_DATE_FORMAT,
                 now.tm_mon + 1, now.tm_mday, days[now.tm_wday]);
        panel_set_text(s_clock.date, text);
#if defined(CONFIG_APP_CLOCK)
        unsigned int hour, minute, days_away;
        if (clock_calibrated && s_clock.alarm != NULL &&
            im_clock_next_alarm(&now, &hour, &minute, &days_away)) {
            const char *day = days_away == 0U ? UI_HOME_TODAY :
                              days_away == 1U ? UI_HOME_TOMORROW :
                              days[(now.tm_wday + days_away) % 7U];
            snprintf(text, sizeof(text), UI_HOME_NEXT_ALARM_FORMAT,
                     day, hour, minute);
            panel_set_text(s_clock.alarm, text);
        } else {
            panel_set_text(s_clock.alarm, UI_HOME_NO_UPCOMING_ALARM);
        }
#endif
        return;
    }
#endif
    panel_set_text(s_clock.time, "--:--");
    panel_set_text(s_clock.date, UI_HOME_SET_SYSTEM_TIME);
    panel_set_text(s_clock.alarm, "");
}

static void panel_clock_deleted(lv_event_t *event)
{
    (void)event;
    if (s_clock.timer != NULL) {
        lv_timer_del(s_clock.timer);
    }
    memset(&s_clock, 0, sizeof(s_clock));
}

static void panel_clock_grid(lv_event_t *event)
{
    lv_draw_ctx_t *ctx = lv_event_get_draw_ctx(event);
    lv_obj_t *obj = lv_event_get_target(event);
    lv_area_t area;
    lv_obj_get_coords(obj, &area);
#if LV_DRAW_COMPLEX
    lv_draw_mask_radius_param_t round;
    int16_t mask = -1;
    const lv_coord_t radius = lv_obj_get_style_radius(obj, 0);
    if (radius != 0 && !_lv_area_is_in(ctx->clip_area, &area, radius)) {
        lv_draw_mask_radius_init(&round, &area, radius, false);
        mask = lv_draw_mask_add(&round, NULL);
    }
#endif
    lv_draw_rect_dsc_t dsc;
    lv_draw_rect_dsc_init(&dsc);
    dsc.bg_color = lv_color_hex(0x69ddc8);
    dsc.bg_opa = 8;
    for (lv_coord_t x = area.x1 + 1; x < area.x2; x += 27) {
        const lv_area_t line = {x, area.y1 + 1, x, area.y2 - 1};
        lv_draw_rect(ctx, &dsc, &line);
    }
    for (lv_coord_t y = area.y1 + 1; y < area.y2; y += 27) {
        const lv_area_t line = {area.x1 + 1, y, area.x2 - 1, y};
        lv_draw_rect(ctx, &dsc, &line);
    }
#if LV_DRAW_COMPLEX
    if (mask >= 0) {
        lv_draw_mask_remove_id(mask);
        lv_draw_mask_free_param(&round);
    }
#endif
}

static void panel_clock_create(lv_obj_t *parent, lv_coord_t x, lv_coord_t y,
                               lv_coord_t width, lv_coord_t height)
{
    const ui_panel_palette_t *p = ui_panel_palette();
    const bool neon = ui_panel_theme_get() == UI_PANEL_NEON;
    const bool roomy = height >= 166 && width >= 190;
    const bool full = height >= 215 && width >= 315;
    const lv_coord_t pad = roomy ? 24 : 9;
    lv_obj_t *card = ui_panel_box(parent);
    lv_obj_set_size(card, width, height);
    lv_obj_set_pos(card, x, y);
    ui_panel_surface(card, p->card, neon ? 0x345b64 : p->line);
    ui_panel_paint(card, UI_PANEL_PAINT_CLOCK);
    if (neon) {
        lv_obj_add_event_cb(card, panel_clock_grid, LV_EVENT_DRAW_MAIN, NULL);
    }
    lv_obj_t *body = ui_panel_box(card);
    lv_obj_set_size(body, width - 2 * pad - 2, LV_SIZE_CONTENT);
    lv_obj_set_flex_flow(body, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_style_pad_row(body, roomy ? 12 : 3, 0);
    lv_obj_align(body, LV_ALIGN_LEFT_MID, pad, 0);
    if (height >= 102) {
        ui_panel_label(body, UI_HOME_LOCAL_TIME, &jz_ui_font_16, p->muted);
    }
    s_clock.time = ui_panel_label(body, "--:--", full ? &ui_panel_font_82 :
                                  roomy ? &lv_font_montserrat_48 : &lv_font_montserrat_24,
                                  neon ? 0x92f5df : p->ink);
    if (full) {
        lv_obj_set_style_text_letter_space(s_clock.time, -4, 0);
    }
    s_clock.date = ui_panel_label(body, "", &jz_ui_font_16, p->muted);
    lv_obj_set_width(s_clock.date, LV_PCT(100));
    lv_label_set_long_mode(s_clock.date, LV_LABEL_LONG_DOT);
#if defined(CONFIG_APP_CLOCK)
    if (height >= 83 && width >= 102) {
        lv_obj_t *row = ui_panel_box(body);
        lv_obj_set_size(row, LV_PCT(100), roomy ? 28 : 22);
        lv_obj_set_style_border_side(row, LV_BORDER_SIDE_TOP, 0);
        lv_obj_set_style_border_width(row, 1, 0);
        lv_obj_set_style_border_color(row, lv_color_hex(neon ? 0x32505f : p->line), 0);
        lv_obj_align(ui_panel_icon(row, UI_PANEL_ICON_ALARM, p->accent, 18), LV_ALIGN_LEFT_MID, 0, 0);
        s_clock.alarm = ui_panel_label(row, "", &jz_ui_font_16, p->muted);
        lv_obj_set_width(s_clock.alarm, width - 2 * pad - 26);
        lv_obj_align(s_clock.alarm, LV_ALIGN_LEFT_MID, 24, 0);
        lv_label_set_long_mode(s_clock.alarm, LV_LABEL_LONG_DOT);
    }
#endif
    if (neon) {
        lv_obj_t *light = ui_panel_box(card);
        lv_obj_set_size(light, LV_MIN(48, width - 2 * pad), 1);
        lv_obj_align(light, LV_ALIGN_TOP_LEFT, pad - 1, 0);
        lv_obj_set_style_bg_opa(light, LV_OPA_COVER, 0);
        lv_obj_set_style_bg_color(light, lv_color_hex(0x7be5d2), 0);
        lv_obj_set_style_shadow_width(light, 10, 0);
        lv_obj_set_style_shadow_opa(light, 0x7a, 0);
        lv_obj_set_style_shadow_color(light, lv_color_hex(0x78f2d5), 0);
        if (roomy) {
            lv_obj_t *tag = ui_panel_box(card);
            ui_panel_surface(tag, 0x14262d, 0x3b6268);
            lv_obj_set_style_radius(tag, 5, 0);
            lv_obj_set_size(tag, 39, 22);
            lv_obj_align(tag, LV_ALIGN_TOP_RIGHT, -20, 17);
            lv_obj_center(ui_panel_label(tag, UI_HOME_CLOCK_24H, &lv_font_montserrat_12, 0x9fcac8));
        }
    }
    lv_obj_add_event_cb(card, panel_clock_deleted, LV_EVENT_DELETE, NULL);
    panel_clock_tick(NULL);
    s_clock.timer = lv_timer_create(panel_clock_tick, 1000, NULL);
}

static void panel_pager_update(void)
{
    if (s_pager.label == NULL) {
        return;
    }
    lv_label_set_text_fmt(s_pager.label, "%u / %u", s_home_index + 1, s_pager.count);
    if (s_home_index == 0) {
        lv_obj_add_state(s_pager.previous, LV_STATE_DISABLED);
    } else {
        lv_obj_clear_state(s_pager.previous, LV_STATE_DISABLED);
    }
    if (s_home_index + 1 >= s_pager.count) {
        lv_obj_add_state(s_pager.next, LV_STATE_DISABLED);
    } else {
        lv_obj_clear_state(s_pager.next, LV_STATE_DISABLED);
    }
}

static void panel_pager_scrolled(lv_event_t *event)
{
    const lv_coord_t x = lv_obj_get_scroll_x(s_pager.view);
    if (lv_event_get_param(event) != NULL) {
        /* LVGL first reports the end of pointer scrolling, then the end
         * of the snap animation. Let a deliberate drag advance without
         * requiring the user to cross half the width of a wide panel. */
        const lv_coord_t delta = x - (lv_coord_t)s_home_index * s_pager.width;
        const lv_coord_t threshold = LV_CLAMP(36, s_pager.width / 6, 144);
        const int target = (int)s_home_index + (delta > 0 ? 1 : -1);
        if (LV_ABS(delta) >= threshold && target >= 0 && target < (int)s_pager.count) {
            lv_obj_scroll_to_x(s_pager.view, target * s_pager.width, LV_ANIM_ON);
        }
        if (x % s_pager.width != 0) {
            return;
        }
    }
    const int page = (x + s_pager.width / 2) / s_pager.width;
    s_home_index = (unsigned int)LV_CLAMP(0, page, (int)s_pager.count - 1);
    panel_pager_update();
}

static void panel_pager_step(lv_event_t *event)
{
    const bool forward = lv_event_get_target(event) == s_pager.next;
    const int page = (int)s_home_index + (forward ? 1 : -1);
    if (page >= 0 && page < (int)s_pager.count) {
        s_home_index = (unsigned int)page;
        lv_obj_scroll_to_x(s_pager.view, page * s_pager.width, LV_ANIM_OFF);
        panel_pager_update();
    }
}

static void panel_shortcuts(lv_obj_t *root, lv_coord_t margin, lv_coord_t top,
                             lv_coord_t width, lv_coord_t height,
                             const home_app_entry_t *apps, size_t count)
{
    const ui_panel_palette_t *p = ui_panel_palette();
    const lv_coord_t gap = LV_CLAMP(6, width / 60, 16);
    const lv_coord_t columns = panel_columns(width, gap);
    const lv_coord_t tile_width = (width - (columns - 1) * gap) / columns;
    const lv_coord_t heading_height = height < 110 ? 32 : 44;
    const lv_coord_t tile_height = LV_MAX(46, height - heading_height - 6);
    unsigned int pinned = 0;

    memset(&s_pager, 0, sizeof(s_pager));
    for (size_t i = 0; i < count; i++) {
        pinned += apps[i].pinned;
    }
    s_pager.count = LV_MAX(1, (pinned + columns - 1) / columns);
    s_home_index = LV_MIN(s_home_index, s_pager.count - 1);
    s_pager.width = width;

    lv_obj_t *heading = ui_panel_box(root);
    lv_obj_set_size(heading, width, heading_height);
    lv_obj_set_pos(heading, margin, top);
    lv_obj_align(ui_panel_label(heading, UI_HOME_FAVORITES, &jz_ui_font_20, p->ink),
                 LV_ALIGN_LEFT_MID, 0, 0);
    const lv_coord_t all_width = width < 450 ? 90 : 126;
    lv_obj_t *all = panel_button(heading, UI_GENERAL_ALL_APPS, &jz_ui_font_16, all_width, heading_height);
    if (width >= 450) {
        lv_obj_align(ui_panel_icon(all, UI_PANEL_ICON_GRID, ui_panel_arrow_color(), 18),
                     LV_ALIGN_LEFT_MID, 9, 0);
        lv_obj_align(ui_panel_icon(all, UI_PANEL_ICON_CHEV, ui_panel_arrow_color(), 18),
                     LV_ALIGN_RIGHT_MID, -9, 0);
    }
    lv_obj_align(all, LV_ALIGN_RIGHT_MID, 0, 0);
    lv_obj_add_event_cb(all, panel_navigate, LV_EVENT_SHORT_CLICKED, (void *)(uintptr_t)PAGE_ALL_APPS);
    if (s_pager.count > 1) {
        const lv_coord_t button_width = width < 450 ? 28 : 44;
        const lv_coord_t label_gap = 46;
        const lv_coord_t x = all_width + (width < 450 ? 6 : 16);
        s_pager.next = panel_button(heading, LV_SYMBOL_RIGHT, &lv_font_montserrat_14,
                                    button_width, heading_height);
        lv_obj_align(s_pager.next, LV_ALIGN_RIGHT_MID, -x, 0);
        s_pager.label = ui_panel_label(heading, "", &lv_font_montserrat_16, p->muted);
        lv_obj_align(s_pager.label, LV_ALIGN_RIGHT_MID, -x - button_width - 6, 0);
        s_pager.previous = panel_button(heading, LV_SYMBOL_LEFT, &lv_font_montserrat_14,
                                        button_width, heading_height);
        lv_obj_align(s_pager.previous, LV_ALIGN_RIGHT_MID, -x - button_width - label_gap - 12, 0);
        lv_obj_add_event_cb(s_pager.previous, panel_pager_step, LV_EVENT_SHORT_CLICKED, NULL);
        lv_obj_add_event_cb(s_pager.next, panel_pager_step, LV_EVENT_SHORT_CLICKED, NULL);
    }

    s_pager.view = ui_panel_box(root);
    lv_obj_set_size(s_pager.view, width, tile_height);
    lv_obj_set_pos(s_pager.view, margin, top + heading_height + 6);
    if (s_pager.count > 1) {
        lv_obj_add_flag(s_pager.view, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE | LV_OBJ_FLAG_SCROLL_ONE);
        lv_obj_set_scroll_dir(s_pager.view, LV_DIR_HOR);
        lv_obj_set_scroll_snap_x(s_pager.view, LV_SCROLL_SNAP_START);
        lv_obj_set_scrollbar_mode(s_pager.view, LV_SCROLLBAR_MODE_OFF);
    }
    size_t entry = 0;
    for (unsigned int i = 0; i < s_pager.count; i++) {
        lv_obj_t *group = ui_panel_box(s_pager.view);
        lv_obj_set_size(group, width, tile_height);
        lv_obj_set_pos(group, i * width, 0);
        lv_obj_add_flag(group, LV_OBJ_FLAG_SNAPPABLE | LV_OBJ_FLAG_SCROLL_CHAIN_HOR);
        for (lv_coord_t col = 0; col < columns; col++) {
            while (entry < count && !apps[entry].pinned) {
                entry++;
            }
            if (entry == count) {
                break;
            }
            lv_obj_t *tile = panel_tile(group, &apps[entry++], tile_width, tile_height);
            lv_obj_set_pos(tile, col * (tile_width + gap), 0);
        }
    }
    if (s_pager.count > 1) {
        lv_obj_update_layout(root);
        lv_obj_scroll_to_x(s_pager.view, s_home_index * width, LV_ANIM_OFF);
        lv_obj_add_event_cb(s_pager.view, panel_pager_scrolled, LV_EVENT_SCROLL_END, NULL);
        panel_pager_update();
    }
}

static void landscape_panel_create(lv_obj_t *page, const home_app_entry_t *apps, size_t count)
{
    const lv_coord_t screen_h = get_screen_height();
    const lv_coord_t margin = panel_margin();
    const lv_coord_t width = get_screen_width() - 2 * margin;
    const lv_coord_t top = im_status_bar_home_height() + LV_CLAMP(6, screen_h * 19 / 600, 19);
    const lv_coord_t card_height = screen_h * 242 / 600;
    const lv_coord_t shortcuts_top = top + card_height + LV_CLAMP(8, screen_h * 35 / 600, 35);
    const lv_coord_t shortcuts_h = LV_MIN(screen_h - shortcuts_top - 4, screen_h * 197 / 600);

    panel_root(page);
#if defined(CONFIG_APP_WEATHER_TIME)
    const lv_coord_t gap = LV_CLAMP(6, width * 18 / 960, 18);
    const lv_coord_t clock_width = (width - gap) * 40 / 100;
    const lv_coord_t weather_width = width - gap - clock_width;
    panel_clock_create(page, margin, top, clock_width, card_height);
    lv_obj_t *weather = ui_weather_time_panel_card_create(page, weather_width, card_height);
    lv_obj_set_pos(weather, margin + clock_width + gap, top);
#else
    panel_clock_create(page, margin, top, width, card_height);
#endif
    panel_shortcuts(page, margin, shortcuts_top, width, shortcuts_h, apps, count);
}

static void landscape_panel_create_all_apps(const home_app_entry_t *apps, size_t count)
{
    const ui_panel_palette_t *p = ui_panel_palette();
    const lv_coord_t margin = panel_margin();
    const lv_coord_t width = get_screen_width() - 2 * margin;
    const lv_coord_t top = UI_STATUS_BAR_HEIGHT + 12;
    const lv_coord_t list_top = top + 55;
    const lv_coord_t gap = LV_CLAMP(6, width / 60, 16);
    const lv_coord_t columns = panel_columns(width - 8, gap);
    const lv_coord_t tile_width = (width - 8 - (columns - 1) * gap) / columns;
    const lv_coord_t tile_height = LV_CLAMP(62, get_screen_height() / 5, 120);
    lv_obj_t *page = lv_obj_create(NULL);
    if (page == NULL) {
        return;
    }
    panel_root(page);
    ui_set_page(page, PAGE_ALL_APPS);
    lv_obj_t *back = panel_button(page, "", &lv_font_montserrat_20, 52, 46);
    lv_obj_t *home_icon = ui_panel_icon(back, UI_PANEL_ICON_HOME, ui_panel_arrow_color(), 17);
    lv_obj_center(home_icon);
    lv_obj_set_pos(back, margin, top);
    lv_obj_add_event_cb(back, panel_navigate, LV_EVENT_SHORT_CLICKED, (void *)(uintptr_t)PAGE_MAIN);
    lv_coord_t title_x = margin + 64;
    if (width >= 380) {
        lv_obj_set_pos(ui_panel_badge(page, UI_PANEL_ICON_GRID, 34, 21), title_x, top + 4);
        title_x += 44;
    }
    lv_obj_set_pos(ui_panel_label(page, UI_GENERAL_ALL_APPS, &jz_ui_font_20, p->ink),
                   title_x, top + 10);
    lv_obj_t *list = ui_panel_box(page);
    lv_obj_set_size(list, width, get_screen_height() - list_top - 12);
    lv_obj_set_pos(list, margin, list_top);
    lv_obj_add_flag(list, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_scroll_dir(list, LV_DIR_VER);
    lv_obj_set_scrollbar_mode(list, LV_SCROLLBAR_MODE_AUTO);
    lv_obj_set_style_width(list, 3, LV_PART_SCROLLBAR);
    lv_obj_set_style_bg_color(list, lv_color_hex(p->line), LV_PART_SCROLLBAR);
    lv_obj_set_style_bg_opa(list, LV_OPA_COVER, LV_PART_SCROLLBAR);
    for (size_t i = 0; i < count; i++) {
        lv_obj_t *tile = panel_tile(list, &apps[i], tile_width, tile_height);
        lv_obj_set_pos(tile, (i % columns) * (tile_width + gap), (i / columns) * (tile_height + gap));
    }
}
