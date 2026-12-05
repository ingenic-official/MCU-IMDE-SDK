/**
 * @file im_setting_time.c
 * @brief App-side time HMI glue: manual clock set, status bar refresh and sync.
 */

#include "im_setting_time.h"

#include <stdbool.h>
#include <string.h>
#include <time.h>

#include "hmi_service.h"
#include "im_log.h"
#include "im_time_service.h"
#include "lv_port_lvgl_mutex.h"
#include "lvgl.h"
#include "im_status_bar.h"

/* The status bar is refreshed once a minute even without a sync, so a missed
 * event or a busy UI thread can never leave the clock stale for long. */
#define IM_SETTING_TIME_STATUS_BAR_PERIOD_MS 60000

/* The software clock is invalid until the first NTP result. A manual set must
 * still work offline, so it starts from this date instead of refusing. */
#define IM_SETTING_TIME_DEFAULT_YEAR 2026
#define IM_SETTING_TIME_DEFAULT_MONTH 1
#define IM_SETTING_TIME_DEFAULT_DAY 1

static bool s_inited;
static lv_timer_t *s_status_bar_timer;

/* --------------------------------------------------------------- status bar */

/* Called on the LVGL thread: it already holds the LVGL mutex. */
static void im_setting_time_status_bar_update(void)
{
    im_status_bar_update_time(NULL);
}

/* Registered with the service, so it runs on the sync worker: the LVGL mutex is
 * required off the LVGL thread. */
static void im_setting_time_status_bar_update_safe(void)
{
    lv_port_lvgl_mutex_lock();
    im_status_bar_update_time(NULL);
    lv_port_lvgl_mutex_unlock();
}

/* The manual sync button runs the service handler on the HMI thread: the NTP
 * query blocks, so it must not run in an LVGL event callback. */
static void im_setting_time_sync_handler(const im_hmi_msg_t *msg)
{
    error_code_t ret;

    (void)msg;

    ret = im_time_service_sync_now();
    if (ret != IM_OK) {
        IM_LOGE("time sync failed: %d", (int)ret);
    }
}

/* ------------------------------------------------------------------- public */

void im_setting_time_init(void)
{
    error_code_t ret;
    int hmi_ret;

    if (s_inited) {
        return;
    }

    ret = im_time_service_init(NULL);
    if (ret != IM_OK) {
        IM_LOGE("init time service failed: %d", (int)ret);
        return;
    }

    ret = im_time_service_subscribe_time_updated(
        im_setting_time_status_bar_update_safe);
    if (ret != IM_OK) {
        IM_LOGE("subscribe time update failed: %d", (int)ret);
    }

    hmi_ret = im_hmi_register_service_handler(IM_HMI_TYPE_TIME_SYNC,
                                              im_setting_time_sync_handler,
                                              "im_setting_time");
    if (hmi_ret != 0) {
        IM_LOGE("register time service handler failed: %d", hmi_ret);
    }

    /* The LVGL thread is already running when the launcher reaches here, so
     * the timer list must be touched under the port mutex. */
    lv_port_lvgl_mutex_lock();
    s_status_bar_timer = lv_timer_create(im_status_bar_update_time,
                                         IM_SETTING_TIME_STATUS_BAR_PERIOD_MS,
                                         NULL);
    lv_port_lvgl_mutex_unlock();

    if (s_status_bar_timer == NULL) {
        IM_LOGW("create time status bar timer failed");
    }

    /* Starts the worker that owns the NTP query, retry and back-off policy. */
    ret = im_time_service_start();
    if (ret != IM_OK) {
        IM_LOGE("start time service failed: %d", (int)ret);
    }

    s_inited = true;
}

void im_setting_time_set_clock(uint8_t hour, uint8_t min)
{
    struct tm tm;
    error_code_t ret;

    memset(&tm, 0, sizeof(tm));

    ret = im_time_get_local_tm(&tm);
    if (ret == IM_ERR_NOT_READY) {
        /* No sync yet: apply the new time to the default date. */
        memset(&tm, 0, sizeof(tm));
        tm.tm_year = IM_SETTING_TIME_DEFAULT_YEAR - 1900;
        tm.tm_mon = IM_SETTING_TIME_DEFAULT_MONTH - 1;
        tm.tm_mday = IM_SETTING_TIME_DEFAULT_DAY;
    } else if (ret != IM_OK) {
        IM_LOGE("read local time failed: %d", (int)ret);
        return;
    }

    tm.tm_hour = hour;
    tm.tm_min = min;
    tm.tm_sec = 0;

    ret = im_time_set_local_tm(&tm);
    if (ret != IM_OK) {
        IM_LOGE("set local time failed: %d", (int)ret);
        return;
    }

    im_setting_time_status_bar_update();
}

void im_setting_time_set_date(uint16_t year, uint8_t mon, uint8_t mday)
{
    struct tm tm;
    error_code_t ret;

    memset(&tm, 0, sizeof(tm));

    ret = im_time_get_local_tm(&tm);
    if (ret == IM_ERR_NOT_READY) {
        /* No sync yet: apply the new date at 00:00:00. */
        memset(&tm, 0, sizeof(tm));
    } else if (ret != IM_OK) {
        IM_LOGE("read local date failed: %d", (int)ret);
        return;
    }

    tm.tm_year = (int)year - 1900;
    tm.tm_mon = (int)mon - 1;
    tm.tm_mday = mday;

    ret = im_time_set_local_tm(&tm);
    if (ret != IM_OK) {
        IM_LOGE("set local date failed: %d", (int)ret);
        return;
    }

    im_setting_time_status_bar_update();
}
