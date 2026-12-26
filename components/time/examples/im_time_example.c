/**
 * @file im_time_example.c
 * @brief How an application gets the current time from the time service.
 *
 * One flow, one purpose, the way a connected product starts up:
 *
 *   1. bring the board radio up and join the configured Wi-Fi network
 *   2. wait (bounded) for the join; the Wi-Fi service keeps retrying anyway
 *   3. im_time_service_init(NULL): load the settings and apply the saved zone
 *   4. set the timezone and the NTP server the example runs with
 *   5. subscribe to the "clock updated" notification
 *   6. im_time_service_start(): query NTP now; the worker then retries every 5 s
 *      after a failure (backing off to 30 min after repeated failures) and syncs
 *      once a day after a success -- the service owns the retry policy
 *   7. print UTC and local time once a minute; before the first success the
 *      clock is invalid and the line says so
 */

#include <stdbool.h>
#include <stddef.h>
#include <stdio.h>
#include <time.h>

#include "board_wifi.h"
#include "im_log.h"
#include "im_net_wifi_config.h"
#include "im_net_wifi_service.h"
#include "os/thread.h"

#include "im_time_example.h"
#include "im_time_service.h"

/* Bench-run settings: the network the example joins, the NTP server and the
 * timezone to apply. Edit these macros for a bench run. */
#define IM_TIME_EXAMPLE_WIFI_SSID "wifi_test"
#define IM_TIME_EXAMPLE_WIFI_PASSWORD "12345678"
#define IM_TIME_EXAMPLE_NTP_SERVER "ntp.aliyun.com"
#define IM_TIME_EXAMPLE_TIME_ZONE "Etc/GMT-8"

#define IM_TIME_EXAMPLE_STACK_BYTES (16U * 1024U)
#define IM_TIME_EXAMPLE_REPORT_PERIOD_MS (60U * 1000U)
#define IM_TIME_EXAMPLE_WIFI_WAIT_MS (30U * 1000U)
#define IM_TIME_EXAMPLE_POLL_MS 100U

static bool g_time_example_started;
static volatile bool g_time_example_wifi_connected;

/* Render the offset as the label an application shows: UTC+8, UTC-5:30. */
static void im_time_example_format_offset(int offset, char *out, size_t size)
{
    int magnitude = offset < 0 ? -offset : offset;

    (void)snprintf(out, size, "UTC%c%d:%02d", offset < 0 ? '-' : '+',
                   magnitude / 3600, (magnitude % 3600) / 60);
}

/* The two views an application displays: UTC for protocol work, local time
 * for the user. im_time_get_local_tm() applies the configured fixed offset;
 * there is no DST. */
static void im_time_example_log_time(const char *step)
{
    struct timespec now;
    struct tm utc_tm;
    struct tm local_tm;
    char utc_text[32];
    char local_text[32];
    char offset_text[16];

    if (im_time_gettimeofday(&now) != IM_OK) {
        IM_LOGW("example: %s: the clock is not valid yet (waiting for NTP)",
                step);
        return;
    }

    if (gmtime_r(&now.tv_sec, &utc_tm) == NULL) {
        IM_LOGW("example: %s: the UTC breakdown failed", step);
        return;
    }

    if (im_time_get_local_tm(&local_tm) != IM_OK) {
        IM_LOGW("example: %s: the local time is unavailable", step);
        return;
    }

    (void)strftime(utc_text, sizeof(utc_text), "%Y-%m-%d %H:%M:%S", &utc_tm);
    (void)strftime(local_text, sizeof(local_text), "%Y-%m-%d %H:%M:%S",
                   &local_tm);
    im_time_example_format_offset(im_time_get_timezone_offset(),
                                  offset_text, sizeof(offset_text));

    IM_LOGI("example: %s: UTC %s | local %s (%s)", step, utc_text, local_text,
            offset_text);
}

/* The service calls this from whichever thread completed the sync: the worker
 * for an automatic one. It must stay short -- print and return. */
static void im_time_example_time_updated(void)
{
    IM_LOGI("example: clock updated by the time service");
    im_time_example_log_time("after the NTP sync");
}

/* The Wi-Fi service calls this on its own thread: one line per join attempt,
 * plus one more when the join gets an IPv4 address. GOT_IP is not an attempt
 * outcome and must not clear the connected flag. */
static void im_time_example_wifi_result_cb(im_net_wifi_connect_result_t result)
{
    switch (result) {
    case IM_NET_WIFI_CONNECT_RESULT_CONNECTED:
        g_time_example_wifi_connected = true;
        IM_LOGI("example: Wi-Fi connected");
        break;
    case IM_NET_WIFI_CONNECT_RESULT_GOT_IP:
        IM_LOGI("example: Wi-Fi got an IP address");
        break;
    case IM_NET_WIFI_CONNECT_RESULT_FAILED:
        g_time_example_wifi_connected = false;
        IM_LOGW("example: Wi-Fi join failed (check the SSID and password)");
        break;
    case IM_NET_WIFI_CONNECT_RESULT_TIMEOUT:
        g_time_example_wifi_connected = false;
        IM_LOGW("example: Wi-Fi join timed out; the service keeps retrying");
        break;
    case IM_NET_WIFI_CONNECT_RESULT_CANCELLED:
    default:
        g_time_example_wifi_connected = false;
        IM_LOGW("example: Wi-Fi join cancelled");
        break;
    }
}

static bool im_time_example_wait_wifi(uint32_t timeout_ms)
{
    uint32_t waited_ms;

    for (waited_ms = 0; waited_ms < timeout_ms;
         waited_ms += IM_TIME_EXAMPLE_POLL_MS) {
        if (g_time_example_wifi_connected) {
            return true;
        }
        os_msleep(IM_TIME_EXAMPLE_POLL_MS);
    }

    return g_time_example_wifi_connected;
}

/* Board bring-up, then save the configured network and ask the service to join
 * it. Saving is what makes the network the active one; a failed write is only
 * logged, the network is still usable for this boot. */
static int im_time_example_wifi_start(void)
{
    if (board_wifi_init() != IM_OK) {
        IM_LOGE("example: board Wi-Fi bring-up failed");
        return -1;
    }

    if (im_net_wifi_config_init(NULL) != IM_OK) {
        IM_LOGE("example: Wi-Fi configuration init failed");
        return -1;
    }

    if (im_net_wifi_set_profile(IM_TIME_EXAMPLE_WIFI_SSID,
                                       IM_TIME_EXAMPLE_WIFI_PASSWORD) !=
        IM_OK) {
        IM_LOGE("example: saving Wi-Fi network \"%s\" failed",
                IM_TIME_EXAMPLE_WIFI_SSID);
        return -1;
    }

    if (im_net_wifi_set_enabled(true) != IM_OK) {
        IM_LOGW("example: could not enable the Wi-Fi reconnection");
    }

    if (im_net_wifi_save_config() != IM_OK) {
        IM_LOGW("example: Wi-Fi network not persisted (no writable filesystem)");
    }

    if (im_net_wifi_service_init() != IM_OK) {
        IM_LOGE("example: Wi-Fi service init failed");
        return -1;
    }

    /* Subscribe before the join request, so the first result cannot be
     * missed. */
    if (im_net_wifi_service_subscribe_result(im_time_example_wifi_result_cb) !=
        IM_OK) {
        IM_LOGW("example: could not subscribe to the Wi-Fi join result");
    }

    if (im_net_wifi_service_reconnect() != IM_OK) {
        IM_LOGW("example: Wi-Fi join request rejected");
    }

    return 0;
}

static void im_time_example_thread(void *data)
{
    char offset_text[16];
    int ret;

    (void)data;

    /* 1. Wi-Fi first: the NTP query can only leave the board once the link is
     *    up. The Wi-Fi service owns the join retries from here on. */
    if (im_time_example_wifi_start() != 0) {
        return;
    }
    IM_LOGI("example: joining Wi-Fi \"%s\"",
            IM_TIME_EXAMPLE_WIFI_SSID);

    if (!im_time_example_wait_wifi(IM_TIME_EXAMPLE_WIFI_WAIT_MS)) {
        IM_LOGW("example: Wi-Fi not connected yet; the time worker keeps "
                "retrying");
    }

    /* 2. Time service: only the zone is applied here, the clock stays invalid
     *    until the first NTP result is written. */
    if (im_time_service_init(NULL) != IM_OK) {
        IM_LOGE("example: time service init failed");
        return;
    }

    ret = im_time_set_timezone(IM_TIME_EXAMPLE_TIME_ZONE);
    im_time_example_format_offset(im_time_get_timezone_offset(),
                                  offset_text, sizeof(offset_text));
    IM_LOGI("example: timezone \"%s\" applied (%s), save ret=%d",
            IM_TIME_EXAMPLE_TIME_ZONE, offset_text, ret);

    ret = im_time_ntp_set_server(IM_TIME_EXAMPLE_NTP_SERVER);
    IM_LOGI("example: NTP server \"%s\" applied ret=%d",
            IM_TIME_EXAMPLE_NTP_SERVER, ret);

    /* Subscribe before start(): the worker syncs immediately and the first
     * notification would otherwise be missed. */
    if (im_time_service_subscribe_time_updated(im_time_example_time_updated) !=
        IM_OK) {
        IM_LOGW("example: could not subscribe to the clock-updated notification");
    }

    /* The worker queries now; on failure it retries on its own. */
    if (im_time_service_start() != IM_OK) {
        IM_LOGE("example: time service start failed");
        return;
    }
    IM_LOGI("example: NTP sync started; failures are retried by the service");

    im_time_example_log_time("at start-up");

    /* The clock keeps running on its own; show it once a minute. The loop
     * ends when im_time_example_stop() clears the flag. */
    while (g_time_example_started) {
        os_msleep(IM_TIME_EXAMPLE_REPORT_PERIOD_MS);
        if (!g_time_example_started) {
            break;
        }
        im_time_example_log_time("periodic report");
    }
}

int im_time_example_start(void)
{
    thread_ptr_t thread;

    if (g_time_example_started) {
        return 0;
    }

    /* Set before the thread starts, so its report loop sees it. */
    g_time_example_started = true;

    thread = os_thread_create("time_example", IM_TIME_EXAMPLE_STACK_BYTES,
                              im_time_example_thread, NULL);
    if (thread == NULL) {
        g_time_example_started = false;
        IM_LOGE("example: failed to create the time example thread");
        return -1;
    }

    return 0;
}

void im_time_example_stop(void)
{
    /* Clear the flag and the report loop returns on its next wake-up (at most
     * one report period). The Wi-Fi service and the time worker are permanent
     * and keep running. */
    g_time_example_started = false;
}
