#include "im_config.h"
#include "launcher.h"

#include "app_board.h"

#ifdef CONFIG_APP_AI_ASSISTANT
#include "ai_assistant_audio_backend.h"
#endif

#if defined(CONFIG_APPLICATION_MICROPYTHON)
#include "micropython_app.h"
#endif

#if defined(CONFIG_APP_UVC_UAC)
#include "uvc_uac_app.h"
#endif

#if defined(CONFIG_DEBUG_TOOLS_TIME_STATS)
#include "time_statistics.h"
#endif

#if defined(CONFIG_APPLICATION_LAUNCHER)
#include <stdint.h>

#include <os/thread.h>

#include "im_log.h"
#include "im_time.h"

#include "lv_port_lvgl_mutex.h"
#include "lvgl.h"
#include "lv_port_disp.h"
#include "lv_port_indev.h"

#include "ui.h"

#ifdef CONFIG_APPLICATION_SERVICES_HMI
#include "hmi_service.h"
#endif

#ifdef CONFIG_APPLICATION_SETTING
#include "im_setting_app.h"
#endif

#ifdef CONFIG_APP_WEATHER_TIME
#include "ui_weather_time.h"
#endif

#define APP_LVGL_PERIOD_US 10000U

static void im_lvgl_thread(void *user_data)
{
    uint64_t last;

    (void)user_data;

    last = sys_time_get_us();

    for (;;) {
        uint64_t now;

        lv_port_lvgl_mutex_lock();
        lv_timer_handler();
        lv_port_lvgl_mutex_unlock();

        now = sys_time_get_us();
        if (now - last < APP_LVGL_PERIOD_US) {
            uint32_t remain_us = (uint32_t)(APP_LVGL_PERIOD_US - (now - last));
            os_msleep((remain_us + 999U) / 1000U);
        } else {
            /* The frame overran, so the pacing sleep is skipped. Sleep one tick
             * anyway: immediately re-locking would win the handover against a
             * thread that is waiting for the LVGL mutex, starving it for as
             * long as the frames keep overrunning (slower while the Wi-Fi
             * driver is busy). */
            os_msleep(1);
        }

        now = sys_time_get_us();
        lv_tick_inc((uint32_t)((now - last) / 1000U));
        last = now;
    }
}

static bool im_ui_init(void)
{
    error_code_t ret;

    lv_init();

    /* Start LVGL display port with the board's panel. */
    ret = lv_port_disp_init(app_board_lcd_panel());
    if (ret != IM_OK) {
        IM_LOGE("launcher: display port init failed ret=%d, UI disabled", (int)ret);
        return ret;
    }

    /* Touch shares LCD_3V3 and can only start after the display is enabled. */
    ret = app_board_touch_register();
    if (ret != IM_OK) {
        IM_LOGE("launcher: touch register failed ret=%d", (int)ret);
        return ret;
    }

    /* Start LVGL touch port with the board's panel and configuration. */
    ret = lv_port_indev_init(app_board_touch_panel(), app_board_touch_config());
    if (ret != IM_OK) {
        IM_LOGE("launcher: touch port init failed ret=%d", (int)ret);
        return ret;
    }

    ui_main();
    return ret;
}

static void im_lvgl_thread_start(void)
{
    if (os_thread_create("im_lvgl_thread", 32 * 1024, im_lvgl_thread, NULL) == NULL) {
        IM_LOGE("launcher: LVGL thread create failed");
    }
}

#endif /* CONFIG_APPLICATION_LAUNCHER */

int im_launcher(void)
{
    error_code_t board_ret = app_board_init();

    if (board_ret != IM_OK) {
        return (int)board_ret;
    }

#if defined(CONFIG_APPLICATION_MICROPYTHON)
    return app_micropython();
#endif

#if defined(CONFIG_APP_UVC_UAC)
    return uvc_uac_app_init();
#endif

#if defined(CONFIG_DEBUG_TOOLS_TIME_STATS)
    im_time_stats_init();
#endif

#if defined(CONFIG_APPLICATION_SERVICES_HMI)
    im_hmi_service_init();
#endif

#ifdef CONFIG_APPLICATION_LAUNCHER
    /* Initialize LVGL and build the home screen before starting the UI thread. */
    im_ui_init();

#ifdef CONFIG_APPLICATION_SETTING
    /* Settings creates timers, so LVGL must already be initialized. */
    im_setting_app_init();
#endif

#ifdef CONFIG_APP_WEATHER_TIME

    /* Must run after im_setting_app_init() initializes the Wi-Fi service. */
    weather_time_background_start();

#endif

#ifdef CONFIG_APP_AI_ASSISTANT
    /* Queue assistant startup without waiting for the backend to be ready. */
    int ret = im_ai_assistant_audio_backend_start();
    if (ret != 0) {
        IM_LOGE("launcher: assistant start request failed, ret=%d", ret);
    }
#endif

    /* Start processing UI refreshes, touch input, and timer callbacks. */
    im_lvgl_thread_start();

#endif /* CONFIG_APPLICATION_LAUNCHER */

    return 0;
}
