#include "im_net_wifi_service.h"

#include <string.h>

#include "im_log.h"
#include "im_net_wifi.h"
#include "im_net_wifi_config.h"
#include "os/mutex.h"
#include "os/thread.h"
#include "os/thread_cond.h"

#define IM_NET_WIFI_MANUAL_CONNECT_MAX_RETRY 1
#define IM_NET_WIFI_RETRY_WORKER_STACK_SIZE (6 * 1024)
#define IM_NET_WIFI_CONNECT_TIMEOUT_MS 8000
#define IM_NET_WIFI_DISCONNECT_TIMEOUT_MS 2000
#define IM_NET_WIFI_DRV_EVENT_DEPTH 8
#define IM_NET_WIFI_RESULT_SUBS 6

typedef enum {
    IM_NET_WIFI_CONNECT_REASON_NONE = 0,
    IM_NET_WIFI_CONNECT_REASON_MANUAL,
    IM_NET_WIFI_CONNECT_REASON_AUTO_RECONNECT,
} im_net_wifi_connect_reason_t;

typedef enum {
    IM_NET_WIFI_CONNECT_STATE_IDLE = 0,
    IM_NET_WIFI_CONNECT_STATE_CONNECTING,
    IM_NET_WIFI_CONNECT_STATE_RETRY_WAIT,
    IM_NET_WIFI_CONNECT_STATE_CONNECTED,
} im_net_wifi_connect_state_t;

/* Normalised driver events: the middleware callback delivers a bitmask, the
 * service thread consumes one event at a time. */
typedef enum {
    IM_NET_WIFI_DRV_EVENT_SCAN_DONE = 0,
    IM_NET_WIFI_DRV_EVENT_CONNECT_SUCCESS,
    IM_NET_WIFI_DRV_EVENT_CONNECT_FAILED,
    IM_NET_WIFI_DRV_EVENT_DISCONNECTED,
    IM_NET_WIFI_DRV_EVENT_GOT_IPV4,
} im_net_wifi_drv_event_t;

/* Why the last attempt of a request ended, kept apart from the published
 * result so that a driver failure is never reported as a service timeout. */
typedef enum {
    IM_NET_WIFI_ATTEMPT_END_FAILED = 0,
    IM_NET_WIFI_ATTEMPT_END_TIMEOUT,
} im_net_wifi_attempt_end_t;

static char g_net_wifi_pending_ssid[IM_NET_WIFI_SSID_MAX_LEN];
static char g_net_wifi_pending_pwd[IM_NET_WIFI_PWD_MAX_LEN];
static bool g_net_wifi_pending_connect_valid;
static im_net_wifi_connect_reason_t g_net_wifi_pending_connect_reason;
static im_net_wifi_connect_state_t g_net_wifi_connect_state = IM_NET_WIFI_CONNECT_STATE_IDLE;
static int g_net_wifi_retry_count;
static unsigned int g_net_wifi_connect_generation;
static unsigned int g_net_wifi_join_generation;
static bool g_net_wifi_cancel_pending;
static bool g_net_wifi_disconnect_request_pending;
static bool g_net_wifi_auto_reconnect_paused_by_scan;
static uint8_t g_net_wifi_auto_profile_index;
static bool g_net_wifi_auto_profile_index_valid;
static bool g_net_wifi_initialized;
static bool g_net_wifi_ip_reported;

static im_net_wifi_result_cb_t g_net_wifi_result_subs[IM_NET_WIFI_RESULT_SUBS];

static DEFINE_MUTEX(g_net_wifi_connect_lock);
static DEFINE_THREADCOND(g_net_wifi_connect_cond);

static uint8_t g_net_wifi_drv_events[IM_NET_WIFI_DRV_EVENT_DEPTH];
static uint32_t g_net_wifi_drv_event_head;
static uint32_t g_net_wifi_drv_event_count;

static void im_net_wifi_connect_start(const char *ssid, const char *pwd,
                                  im_net_wifi_connect_reason_t reason);
static void im_net_wifi_connect_stop(void);
static void im_net_wifi_notify_result(im_net_wifi_connect_result_t result);

static bool im_net_wifi_auto_reconnect_enabled(void)
{
    im_net_wifi_config_view_t config;

    if (im_net_wifi_get_config(&config) != 0) {
        return false;
    }

    return config.enabled && config.profile_count > 0 &&
           config.active_profile < config.profile_count &&
           config.active_profile < IM_NET_WIFI_PROFILE_MAX &&
           config.ssid[config.active_profile][0] != '\0';
}

static int im_net_wifi_active_profile_index(void)
{
    im_net_wifi_config_view_t config;

    if (im_net_wifi_get_config(&config) != 0 || config.profile_count == 0) {
        return -1;
    }

    if (config.active_profile >= config.profile_count ||
        config.active_profile >= IM_NET_WIFI_PROFILE_MAX) {
        return 0;
    }

    return config.active_profile;
}

static void im_net_wifi_copy_pending(const char *ssid, const char *pwd)
{
    memset(g_net_wifi_pending_ssid, 0, sizeof(g_net_wifi_pending_ssid));
    if (ssid != NULL) {
        strncpy(g_net_wifi_pending_ssid, ssid, sizeof(g_net_wifi_pending_ssid) - 1);
    }

    memset(g_net_wifi_pending_pwd, 0, sizeof(g_net_wifi_pending_pwd));
    if (pwd != NULL) {
        strncpy(g_net_wifi_pending_pwd, pwd, sizeof(g_net_wifi_pending_pwd) - 1);
    }
}

static bool im_net_wifi_load_profile(uint8_t index)
{
    char ssid[IM_NET_WIFI_SSID_MAX_LEN];
    char pwd[IM_NET_WIFI_PWD_MAX_LEN];

    if (im_net_wifi_get_profile(index, ssid, sizeof(ssid), pwd,
                                   sizeof(pwd)) != 0 ||
        ssid[0] == '\0') {
        return false;
    }

    im_net_wifi_copy_pending(ssid, pwd);

    return true;
}

static bool im_net_wifi_select_next_auto_profile(void)
{
    uint8_t count = im_net_wifi_get_profile_count();
    uint8_t start;
    uint8_t i;

    if (count > IM_NET_WIFI_PROFILE_MAX) {
        count = IM_NET_WIFI_PROFILE_MAX;
    }
    if (count == 0) {
        g_net_wifi_auto_profile_index_valid = false;
        return false;
    }

    if (g_net_wifi_auto_profile_index_valid && g_net_wifi_auto_profile_index < count) {
        start = (uint8_t)((g_net_wifi_auto_profile_index + 1) % count);
    } else {
        int active_index = im_net_wifi_active_profile_index();

        start = active_index >= 0 ? (uint8_t)active_index : 0;
    }

    for (i = 0; i < count; i++) {
        uint8_t index = (uint8_t)((start + i) % count);

        if (!im_net_wifi_load_profile(index)) {
            continue;
        }

        g_net_wifi_auto_profile_index = index;
        g_net_wifi_auto_profile_index_valid = true;
        IM_LOGI("wifi auto reconnect switch profile:%d ssid:%s",
                index, g_net_wifi_pending_ssid);
        return true;
    }

    g_net_wifi_auto_profile_index_valid = false;
    return false;
}

static int im_net_wifi_retry_delay_ms(im_net_wifi_connect_reason_t reason,
                                  int retry_count)
{
    static const int auto_retry_delays[] = {
        1000, 3000, 5000, 10000, 30000, 60000
    };
    const int delay_count =
        (int)(sizeof(auto_retry_delays) / sizeof(auto_retry_delays[0]));

    if (reason == IM_NET_WIFI_CONNECT_REASON_AUTO_RECONNECT) {
        int index = retry_count;

        if (index < 0) {
            index = 0;
        }
        if (index >= delay_count) {
            index = delay_count - 1;
        }

        return auto_retry_delays[index];
    }

    return 1000;
}

static bool im_net_wifi_retry_limit_reached(im_net_wifi_connect_reason_t reason,
                                        int retry_count)
{
    if (reason == IM_NET_WIFI_CONNECT_REASON_AUTO_RECONNECT) {
        return false;
    }

    return retry_count >= IM_NET_WIFI_MANUAL_CONNECT_MAX_RETRY;
}

static bool im_net_wifi_connect_is_active(void)
{
    bool active;

    os_mutex_lock(&g_net_wifi_connect_lock);
    active = g_net_wifi_pending_connect_valid;
    os_mutex_unlock(&g_net_wifi_connect_lock);

    return active;
}

static bool im_net_wifi_link_is_down(void)
{
    im_net_wifi_link_info_t info;

    if (im_net_wifi_link_state_get(&info) != IM_OK) {
        return false;
    }

    return !info.associated;
}

static void im_net_wifi_do_join(const char *ssid, const char *pwd)
{
    error_code_t ret;

    if (ssid == NULL || ssid[0] == '\0') {
        IM_LOGW("wifi join skipped, empty ssid");
        return;
    }

    (void)im_net_wifi_mode_set(IM_WIRELESS_MODE_STA);
    ret = im_net_wifi_connect(ssid, pwd, 0);
    if (ret != IM_OK) {
        /* im_net_wifi_connect() reports the failure through the event callback
         * before it returns, so the service thread will pick it up. */
        IM_LOGW("wifi join request failed ret=%d", (int)ret);
    }
}

static void im_net_wifi_connect_start(const char *ssid, const char *pwd,
                                  im_net_wifi_connect_reason_t reason)
{
    if (ssid == NULL || ssid[0] == '\0') {
        return;
    }

    os_mutex_lock(&g_net_wifi_connect_lock);
    im_net_wifi_copy_pending(ssid, pwd);
    g_net_wifi_pending_connect_valid = true;
    g_net_wifi_pending_connect_reason = reason;
    g_net_wifi_connect_state = IM_NET_WIFI_CONNECT_STATE_CONNECTING;
    g_net_wifi_retry_count = 0;
    g_net_wifi_auto_reconnect_paused_by_scan = false;
    if (reason != IM_NET_WIFI_CONNECT_REASON_AUTO_RECONNECT) {
        g_net_wifi_auto_profile_index_valid = false;
    } else {
        int active_index = im_net_wifi_active_profile_index();

        g_net_wifi_auto_profile_index = (active_index >= 0) ? (uint8_t)active_index : 0;
        g_net_wifi_auto_profile_index_valid = (active_index >= 0);
    }
    g_net_wifi_connect_generation++;
    os_thread_cond_broadcast(&g_net_wifi_connect_cond);
    os_mutex_unlock(&g_net_wifi_connect_lock);

    IM_LOGI("wifi connect start, reason:%d ssid:%s", (int)reason, ssid);
}

static void im_net_wifi_connect_start_saved_auto(void)
{
    char ssid[IM_NET_WIFI_SSID_MAX_LEN];
    char pwd[IM_NET_WIFI_PWD_MAX_LEN];
    bool held;
    int index;

    /* im_net_wifi_service_set_reconnect_hold() promises that no new attempt is
     * started while the radio is lent out (a UI scan, for example). The
     * link-down event reaches this function directly, so the flag has to be
     * checked here and not only when the hold is set. */
    os_mutex_lock(&g_net_wifi_connect_lock);
    held = g_net_wifi_auto_reconnect_paused_by_scan;
    os_mutex_unlock(&g_net_wifi_connect_lock);
    if (held) {
        IM_LOGI("wifi auto reconnect held");
        return;
    }

    if (!im_net_wifi_auto_reconnect_enabled()) {
        return;
    }

    index = im_net_wifi_active_profile_index();
    if (index < 0 ||
        im_net_wifi_get_profile((uint8_t)index, ssid, sizeof(ssid), pwd,
                                   sizeof(pwd)) != 0 ||
        ssid[0] == '\0') {
        return;
    }

    im_net_wifi_connect_start(ssid, pwd, IM_NET_WIFI_CONNECT_REASON_AUTO_RECONNECT);
}

static void im_net_wifi_connect_stop(void)
{
    os_mutex_lock(&g_net_wifi_connect_lock);
    /* Nothing else will report this attempt's outcome: the service has just
     * stopped watching it, and no newer request takes its place. The service
     * thread publishes it, so that callbacks keep running on that thread even
     * when this is called from the application thread. */
    if (g_net_wifi_pending_connect_valid) {
        g_net_wifi_cancel_pending = true;
    }
    g_net_wifi_pending_connect_valid = false;
    g_net_wifi_pending_connect_reason = IM_NET_WIFI_CONNECT_REASON_NONE;
    g_net_wifi_connect_state = IM_NET_WIFI_CONNECT_STATE_IDLE;
    g_net_wifi_retry_count = 0;
    g_net_wifi_auto_reconnect_paused_by_scan = false;
    g_net_wifi_auto_profile_index_valid = false;
    g_net_wifi_connect_generation++;
    os_thread_cond_broadcast(&g_net_wifi_connect_cond);
    os_mutex_unlock(&g_net_wifi_connect_lock);
}

static void im_net_wifi_publish_pending_cancel(void)
{
    bool pending;

    os_mutex_lock(&g_net_wifi_connect_lock);
    pending = g_net_wifi_cancel_pending;
    g_net_wifi_cancel_pending = false;
    os_mutex_unlock(&g_net_wifi_connect_lock);

    if (pending) {
        im_net_wifi_notify_result(IM_NET_WIFI_CONNECT_RESULT_CANCELLED);
    }
}

static void im_net_wifi_notify_result(im_net_wifi_connect_result_t result)
{
    im_net_wifi_result_cb_t cbs[IM_NET_WIFI_RESULT_SUBS];
    int i;

    os_mutex_lock(&g_net_wifi_connect_lock);
    memcpy(cbs, g_net_wifi_result_subs, sizeof(cbs));
    os_mutex_unlock(&g_net_wifi_connect_lock);

    for (i = 0; i < IM_NET_WIFI_RESULT_SUBS; i++) {
        if (cbs[i] != NULL) {
            cbs[i](result);
        }
    }
}

static void im_net_wifi_publish_ip_state(void)
{
    bool available =
        (im_net_wifi_service_get_status() == IM_NET_WIFI_STATUS_AVAILABLE);

    if (available && !g_net_wifi_ip_reported) {
        g_net_wifi_ip_reported = true;
        im_net_wifi_notify_result(IM_NET_WIFI_CONNECT_RESULT_GOT_IP);
    } else if (!available) {
        g_net_wifi_ip_reported = false;
    }
}

static void im_net_wifi_handle_connect_success(void)
{
    os_mutex_lock(&g_net_wifi_connect_lock);
    g_net_wifi_connect_state = IM_NET_WIFI_CONNECT_STATE_CONNECTED;
    g_net_wifi_pending_connect_valid = false;
    g_net_wifi_pending_connect_reason = IM_NET_WIFI_CONNECT_REASON_NONE;
    g_net_wifi_retry_count = 0;
    g_net_wifi_auto_reconnect_paused_by_scan = false;
    g_net_wifi_auto_profile_index_valid = false;
    g_net_wifi_ip_reported = false;
    g_net_wifi_connect_generation++;
    os_thread_cond_broadcast(&g_net_wifi_connect_cond);
    os_mutex_unlock(&g_net_wifi_connect_lock);

    im_net_wifi_notify_result(IM_NET_WIFI_CONNECT_RESULT_CONNECTED);
    im_net_wifi_publish_ip_state();
}

static void im_net_wifi_handle_connect_final_fail(im_net_wifi_attempt_end_t end)
{
    bool reason_is_manual;

    os_mutex_lock(&g_net_wifi_connect_lock);
    reason_is_manual =
        (g_net_wifi_pending_connect_reason == IM_NET_WIFI_CONNECT_REASON_MANUAL);
    g_net_wifi_pending_connect_valid = false;
    g_net_wifi_pending_connect_reason = IM_NET_WIFI_CONNECT_REASON_NONE;
    g_net_wifi_connect_state = IM_NET_WIFI_CONNECT_STATE_IDLE;
    g_net_wifi_retry_count = 0;
    g_net_wifi_auto_reconnect_paused_by_scan = false;
    g_net_wifi_auto_profile_index_valid = false;
    g_net_wifi_connect_generation++;
    os_thread_cond_broadcast(&g_net_wifi_connect_cond);
    os_mutex_unlock(&g_net_wifi_connect_lock);

    im_net_wifi_notify_result(end == IM_NET_WIFI_ATTEMPT_END_TIMEOUT
                                  ? IM_NET_WIFI_CONNECT_RESULT_TIMEOUT
                                  : IM_NET_WIFI_CONNECT_RESULT_FAILED);

    if (reason_is_manual && im_net_wifi_auto_reconnect_enabled()) {
        im_net_wifi_connect_start_saved_auto();
    }
}

static void im_net_wifi_schedule_retry_or_fail(im_net_wifi_attempt_end_t end)
{
    bool final_fail = false;
    im_net_wifi_connect_reason_t reason;
    int retry_count;

    os_mutex_lock(&g_net_wifi_connect_lock);
    if (!g_net_wifi_pending_connect_valid ||
        g_net_wifi_connect_state != IM_NET_WIFI_CONNECT_STATE_CONNECTING) {
        os_mutex_unlock(&g_net_wifi_connect_lock);
        return;
    }

    reason = g_net_wifi_pending_connect_reason;
    retry_count = g_net_wifi_retry_count;
    if (im_net_wifi_retry_limit_reached(reason, retry_count)) {
        final_fail = true;
    } else {
        g_net_wifi_retry_count++;
        if (reason == IM_NET_WIFI_CONNECT_REASON_AUTO_RECONNECT) {
            if (!im_net_wifi_select_next_auto_profile()) {
                final_fail = true;
            }
        }
        if (!final_fail) {
            g_net_wifi_connect_state = IM_NET_WIFI_CONNECT_STATE_RETRY_WAIT;
            g_net_wifi_connect_generation++;
            IM_LOGI("wifi retry scheduled, reason:%d retry:%d",
                    (int)reason, g_net_wifi_retry_count);
            os_thread_cond_broadcast(&g_net_wifi_connect_cond);
        }
    }
    os_mutex_unlock(&g_net_wifi_connect_lock);

    if (final_fail) {
        im_net_wifi_handle_connect_final_fail(end);
    }
}

static void im_net_wifi_drv_event_push(im_net_wifi_drv_event_t event)
{
    if (g_net_wifi_drv_event_count < IM_NET_WIFI_DRV_EVENT_DEPTH) {
        g_net_wifi_drv_events[(g_net_wifi_drv_event_head + g_net_wifi_drv_event_count) %
                     IM_NET_WIFI_DRV_EVENT_DEPTH] = (uint8_t)event;
        g_net_wifi_drv_event_count++;
    } else {
        IM_LOGE("wifi driver event queue full, event:%d dropped", (int)event);
    }
}

static void im_net_wifi_driver_event_cb(im_net_wifi_t *wifi, uint32_t events,
                                    void *user_data)
{
    (void)wifi;
    (void)user_data;

    os_mutex_lock(&g_net_wifi_connect_lock);
    if ((events & IM_NET_WIFI_EVENT_SCAN_DONE) != 0U) {
        im_net_wifi_drv_event_push(IM_NET_WIFI_DRV_EVENT_SCAN_DONE);
    }
    if ((events & IM_NET_WIFI_EVENT_CONNECT_SUCCESS) != 0U) {
        im_net_wifi_drv_event_push(IM_NET_WIFI_DRV_EVENT_CONNECT_SUCCESS);
    }
    if ((events & IM_NET_WIFI_EVENT_CONNECT_FAILED) != 0U) {
        im_net_wifi_drv_event_push(IM_NET_WIFI_DRV_EVENT_CONNECT_FAILED);
    }
    if ((events & IM_NET_WIFI_EVENT_DISCONNECTED) != 0U) {
        im_net_wifi_drv_event_push(IM_NET_WIFI_DRV_EVENT_DISCONNECTED);
    }
    if ((events & IM_NET_EVENT_GOT_IPV4) != 0U) {
        im_net_wifi_drv_event_push(IM_NET_WIFI_DRV_EVENT_GOT_IPV4);
    }
    os_thread_cond_broadcast(&g_net_wifi_connect_cond);
    os_mutex_unlock(&g_net_wifi_connect_lock);
}

static bool im_net_wifi_drv_event_pop(uint8_t *out)
{
    if (g_net_wifi_drv_event_count == 0) {
        return false;
    }

    *out = g_net_wifi_drv_events[g_net_wifi_drv_event_head];
    g_net_wifi_drv_event_head = (g_net_wifi_drv_event_head + 1) % IM_NET_WIFI_DRV_EVENT_DEPTH;
    g_net_wifi_drv_event_count--;

    return true;
}

static void im_net_wifi_drv_event_handle(uint8_t event)
{
    switch (event) {
    case IM_NET_WIFI_DRV_EVENT_SCAN_DONE:
        break;

    case IM_NET_WIFI_DRV_EVENT_CONNECT_SUCCESS:
        im_net_wifi_handle_connect_success();
        break;

    case IM_NET_WIFI_DRV_EVENT_CONNECT_FAILED:
        im_net_wifi_schedule_retry_or_fail(IM_NET_WIFI_ATTEMPT_END_FAILED);
        break;

    case IM_NET_WIFI_DRV_EVENT_GOT_IPV4:
        im_net_wifi_publish_ip_state();
        break;

    case IM_NET_WIFI_DRV_EVENT_DISCONNECTED:
    {
        bool disconnect_request_pending;

        g_net_wifi_ip_reported = false;
        os_mutex_lock(&g_net_wifi_connect_lock);
        disconnect_request_pending = g_net_wifi_disconnect_request_pending;
        g_net_wifi_disconnect_request_pending = false;
        if (disconnect_request_pending) {
            os_thread_cond_broadcast(&g_net_wifi_connect_cond);
        }
        os_mutex_unlock(&g_net_wifi_connect_lock);

        if (disconnect_request_pending) {
            break;
        }
        if (im_net_wifi_connect_is_active()) {
            im_net_wifi_schedule_retry_or_fail(IM_NET_WIFI_ATTEMPT_END_FAILED);
            break;
        }
        if (im_net_wifi_auto_reconnect_enabled()) {
            im_net_wifi_connect_start_saved_auto();
        }
        break;
    }

    default:
        IM_LOGD("wifi unknown driver event:%d", (int)event);
        break;
    }
}

static bool im_net_wifi_connect_work_pending(void)
{
    return g_net_wifi_pending_connect_valid &&
           (g_net_wifi_connect_state == IM_NET_WIFI_CONNECT_STATE_RETRY_WAIT ||
            g_net_wifi_connect_state == IM_NET_WIFI_CONNECT_STATE_CONNECTING);
}

static bool im_net_wifi_wait_for_work(void)
{
    bool work;

    os_mutex_lock(&g_net_wifi_connect_lock);
    while (g_net_wifi_drv_event_count == 0 && !im_net_wifi_connect_work_pending()) {
        os_thread_cond_wait(&g_net_wifi_connect_cond, &g_net_wifi_connect_lock);
    }
    work = (g_net_wifi_drv_event_count == 0);
    os_mutex_unlock(&g_net_wifi_connect_lock);

    return work;
}

/*
 * The step this thread is running is still the one that asked for the wait:
 * nothing cancelled the request, the state machine is still where it parked,
 * and no other transition bumped the generation. Caller holds g_net_wifi_connect_lock.
 */
static bool im_net_wifi_step_valid(im_net_wifi_connect_state_t state,
                                      unsigned int generation)
{
    return g_net_wifi_pending_connect_valid && g_net_wifi_connect_state == state &&
           generation == g_net_wifi_connect_generation;
}

static void im_net_wifi_connect_step(void)
{
    char ssid[IM_NET_WIFI_SSID_MAX_LEN];
    char pwd[IM_NET_WIFI_PWD_MAX_LEN];
    im_net_wifi_connect_reason_t reason;
    unsigned int generation;
    int delay_ms;
    int wait_ret;

    os_mutex_lock(&g_net_wifi_connect_lock);

    reason = g_net_wifi_pending_connect_reason;
    generation = g_net_wifi_connect_generation;

    if (g_net_wifi_connect_state == IM_NET_WIFI_CONNECT_STATE_CONNECTING) {
        if (g_net_wifi_join_generation != generation) {
            g_net_wifi_join_generation = generation;
            strncpy(ssid, g_net_wifi_pending_ssid, sizeof(ssid) - 1);
            ssid[sizeof(ssid) - 1] = '\0';
            strncpy(pwd, g_net_wifi_pending_pwd, sizeof(pwd) - 1);
            pwd[sizeof(pwd) - 1] = '\0';
            os_mutex_unlock(&g_net_wifi_connect_lock);

            im_net_wifi_do_join(ssid, pwd);

            os_mutex_lock(&g_net_wifi_connect_lock);
            if (!im_net_wifi_step_valid(IM_NET_WIFI_CONNECT_STATE_CONNECTING,
                                           generation)) {
                os_mutex_unlock(&g_net_wifi_connect_lock);
                return;
            }
        }

        if (g_net_wifi_drv_event_count > 0) {
            os_mutex_unlock(&g_net_wifi_connect_lock);
            return;
        }

        wait_ret = os_thread_cond_wait_timeout(&g_net_wifi_connect_cond, &g_net_wifi_connect_lock,
                                            IM_NET_WIFI_CONNECT_TIMEOUT_MS);
        if (wait_ret == 0) {
            os_mutex_unlock(&g_net_wifi_connect_lock);
            return;
        }

        if (!im_net_wifi_step_valid(IM_NET_WIFI_CONNECT_STATE_CONNECTING,
                                       generation)) {
            os_mutex_unlock(&g_net_wifi_connect_lock);
            return;
        }

        os_mutex_unlock(&g_net_wifi_connect_lock);
        IM_LOGW("wifi connect timeout, reason:%d", (int)reason);
        im_net_wifi_schedule_retry_or_fail(IM_NET_WIFI_ATTEMPT_END_TIMEOUT);
        return;
    }

    if (g_net_wifi_drv_event_count > 0) {
        os_mutex_unlock(&g_net_wifi_connect_lock);
        return;
    }

    delay_ms = im_net_wifi_retry_delay_ms(reason, g_net_wifi_retry_count - 1);
    wait_ret = os_thread_cond_wait_timeout(&g_net_wifi_connect_cond, &g_net_wifi_connect_lock,
                                        (uint32_t)delay_ms);
    if (wait_ret == 0) {
        os_mutex_unlock(&g_net_wifi_connect_lock);
        return;
    }

    if (!im_net_wifi_step_valid(IM_NET_WIFI_CONNECT_STATE_RETRY_WAIT,
                                   generation)) {
        os_mutex_unlock(&g_net_wifi_connect_lock);
        return;
    }

    g_net_wifi_connect_state = IM_NET_WIFI_CONNECT_STATE_CONNECTING;
    g_net_wifi_connect_generation++;
    os_mutex_unlock(&g_net_wifi_connect_lock);

    IM_LOGI("wifi retry join, reason:%d ssid:%s",
            (int)reason, g_net_wifi_pending_ssid);
}

/* Move the queued driver events out under one lock, then run the handlers with
 * the lock released: each handler takes g_net_wifi_connect_lock itself for the part it
 * needs. Events that arrive meanwhile are picked up by the next pass. */
static void im_net_wifi_process_driver_events(void)
{
    uint8_t events[IM_NET_WIFI_DRV_EVENT_DEPTH];
    uint32_t count = 0;
    uint32_t i;

    os_mutex_lock(&g_net_wifi_connect_lock);
    while (count < IM_NET_WIFI_DRV_EVENT_DEPTH &&
           im_net_wifi_drv_event_pop(&events[count])) {
        count++;
    }
    os_mutex_unlock(&g_net_wifi_connect_lock);

    for (i = 0; i < count; i++) {
        im_net_wifi_drv_event_handle(events[i]);
    }
}

static void im_net_wifi_service_thread(void *arg)
{
    (void)arg;

    while(1) {
        im_net_wifi_publish_pending_cancel();
        im_net_wifi_process_driver_events();
        if (im_net_wifi_wait_for_work()) {
            im_net_wifi_connect_step();
        }
    }
}

error_code_t im_net_wifi_service_reconnect(void)
{
    char ssid[IM_NET_WIFI_SSID_MAX_LEN];
    char pwd[IM_NET_WIFI_PWD_MAX_LEN];
    int index;

    if (im_net_wifi_init_status_get() == 0) {
        IM_LOGW("wifi reconnect rejected: driver not ready");
        return IM_ERR_NOT_READY;
    }

    os_mutex_lock(&g_net_wifi_connect_lock);
    if (!g_net_wifi_initialized) {
        os_mutex_unlock(&g_net_wifi_connect_lock);
        IM_LOGE("wifi service not initialised");
        return IM_ERR_NOT_READY;
    }
    os_mutex_unlock(&g_net_wifi_connect_lock);

    index = im_net_wifi_active_profile_index();
    if (index < 0 ||
        im_net_wifi_get_profile((uint8_t)index, ssid, sizeof(ssid), pwd,
                                   sizeof(pwd)) != 0 ||
        ssid[0] == '\0') {
        IM_LOGW("wifi reconnect rejected: no saved network");
        return IM_ERR_NOT_FOUND;
    }

    im_net_wifi_connect_start(ssid, pwd, IM_NET_WIFI_CONNECT_REASON_MANUAL);

    return IM_OK;
}

error_code_t im_net_wifi_service_disconnect(void)
{
    error_code_t ret;
    bool link_was_up;
    bool disconnect_event_timed_out = false;
    int wait_ret;

    os_mutex_lock(&g_net_wifi_connect_lock);
    if (!g_net_wifi_initialized) {
        os_mutex_unlock(&g_net_wifi_connect_lock);
        return IM_ERR_NOT_READY;
    }
    os_mutex_unlock(&g_net_wifi_connect_lock);

    link_was_up = !im_net_wifi_link_is_down();
    os_mutex_lock(&g_net_wifi_connect_lock);
    g_net_wifi_disconnect_request_pending = link_was_up;
    os_mutex_unlock(&g_net_wifi_connect_lock);

    im_net_wifi_connect_stop();
    ret = im_net_wifi_disconnect();
    if (link_was_up) {
        os_mutex_lock(&g_net_wifi_connect_lock);
        while (g_net_wifi_disconnect_request_pending) {
            wait_ret = os_thread_cond_wait_timeout(&g_net_wifi_connect_cond,
                                                   &g_net_wifi_connect_lock,
                                                   IM_NET_WIFI_DISCONNECT_TIMEOUT_MS);
            if (wait_ret != 0) {
                break;
            }
        }
        if (g_net_wifi_disconnect_request_pending) {
            g_net_wifi_disconnect_request_pending = false;
            disconnect_event_timed_out = true;
        }
        os_mutex_unlock(&g_net_wifi_connect_lock);

        if (disconnect_event_timed_out) {
            IM_LOGW("wifi disconnect event timed out");
            if (ret == IM_OK) {
                ret = IM_ERR_TIMEOUT;
            }
        }
    }

    if (ret != IM_OK) {
        IM_LOGW("adapter disconnect failed ret=%d", (int)ret);
    }

    return ret;
}

error_code_t im_net_wifi_service_set_reconnect_hold(bool hold)
{
    bool paused = false;

    os_mutex_lock(&g_net_wifi_connect_lock);
    if (!g_net_wifi_initialized) {
        os_mutex_unlock(&g_net_wifi_connect_lock);
        return IM_ERR_NOT_READY;
    }
    if (hold) {
        g_net_wifi_auto_reconnect_paused_by_scan = true;
        if (g_net_wifi_pending_connect_valid &&
            g_net_wifi_pending_connect_reason == IM_NET_WIFI_CONNECT_REASON_AUTO_RECONNECT) {
            g_net_wifi_pending_connect_valid = false;
            g_net_wifi_pending_connect_reason = IM_NET_WIFI_CONNECT_REASON_NONE;
            g_net_wifi_connect_state = IM_NET_WIFI_CONNECT_STATE_IDLE;
            g_net_wifi_retry_count = 0;
            g_net_wifi_auto_profile_index_valid = false;
            g_net_wifi_connect_generation++;
            os_thread_cond_broadcast(&g_net_wifi_connect_cond);
            IM_LOGI("wifi auto reconnect paused by UI scan");
        }
    } else {
        paused = g_net_wifi_auto_reconnect_paused_by_scan;
        g_net_wifi_auto_reconnect_paused_by_scan = false;
    }
    os_mutex_unlock(&g_net_wifi_connect_lock);

    if (paused && im_net_wifi_link_is_down()) {
        if (im_net_wifi_auto_reconnect_enabled()) {
            im_net_wifi_connect_start_saved_auto();
        }
    }

    return IM_OK;
}

error_code_t im_net_wifi_service_subscribe_result(im_net_wifi_result_cb_t cb)
{
    int i;

    if (cb == NULL) {
        return IM_ERR_INVALID_PARAM;
    }

    os_mutex_lock(&g_net_wifi_connect_lock);
    for (i = 0; i < IM_NET_WIFI_RESULT_SUBS; i++) {
        if (g_net_wifi_result_subs[i] == cb) {
            os_mutex_unlock(&g_net_wifi_connect_lock);
            return IM_OK;
        }
    }
    for (i = 0; i < IM_NET_WIFI_RESULT_SUBS; i++) {
        if (g_net_wifi_result_subs[i] == NULL) {
            g_net_wifi_result_subs[i] = cb;
            os_mutex_unlock(&g_net_wifi_connect_lock);
            return IM_OK;
        }
    }
    os_mutex_unlock(&g_net_wifi_connect_lock);

    IM_LOGE("no room for another connect result subscriber");

    return IM_ERR_NO_MEMORY;
}

error_code_t im_net_wifi_service_get_ssid(char *out, size_t out_size)
{
    im_net_wifi_config_view_t config;
    im_net_wifi_link_info_t link;
    const char *ssid;
    size_t length;
    bool pending;

    if (out == NULL || out_size == 0) {
        return IM_ERR_INVALID_PARAM;
    }

    memset(out, 0, out_size);

    os_mutex_lock(&g_net_wifi_connect_lock);
    pending = g_net_wifi_pending_connect_valid;
    if (pending) {
        length = strlen(g_net_wifi_pending_ssid);
        /* Report a short buffer instead of handing back a cut-down name that
         * the caller would show as if it were the real one. */
        if (length >= out_size) {
            os_mutex_unlock(&g_net_wifi_connect_lock);
            return IM_ERR_INVALID_PARAM;
        }
        memcpy(out, g_net_wifi_pending_ssid, length + 1U);
    }
    os_mutex_unlock(&g_net_wifi_connect_lock);

    if (pending) {
        return IM_OK;
    }

    /* active_profile is the user's preferred network and may intentionally
     * differ from the network currently connected after an automatic
     * failover. Report the associated link for status/UI, not the preference. */
    memset(&link, 0, sizeof(link));
    if (im_net_wifi_link_state_get(&link) == IM_OK && link.associated &&
        link.ssid[0] != '\0') {
        ssid = link.ssid;
        length = strlen(ssid);
        if (length >= out_size) {
            return IM_ERR_INVALID_PARAM;
        }
        memcpy(out, ssid, length + 1U);
        return IM_OK;
    }

    if (im_net_wifi_get_config(&config) != 0 || config.profile_count == 0 ||
        config.active_profile >= config.profile_count ||
        config.active_profile >= IM_NET_WIFI_PROFILE_MAX ||
        config.ssid[config.active_profile][0] == '\0') {
        return IM_ERR_NOT_FOUND;
    }

    ssid = config.ssid[config.active_profile];
    length = strlen(ssid);
    if (length >= out_size) {
        return IM_ERR_INVALID_PARAM;
    }

    memcpy(out, ssid, length + 1U);

    return IM_OK;
}

im_net_wifi_status_t im_net_wifi_service_get_status(void)
{
    im_net_wifi_link_info_t link;
    im_net_ipv4_addr_t ip;

    if (im_net_wifi_link_state_get(&link) != IM_OK) {
        return IM_NET_WIFI_STATUS_UNINIT;
    }

    if (!link.associated) {
        /* RESET means no netif exists yet, which is the old status getter's
         * UNINIT; an added but down link is LINK_DOWN. */
        if (link.state == IM_NET_LINK_STATE_RESET) {
            return IM_NET_WIFI_STATUS_UNINIT;
        }
        return IM_NET_WIFI_STATUS_LINK_DOWN;
    }

    if ((im_net_wifi_ip_get(&ip) == IM_OK) && (ip.addr != 0U)) {
        return IM_NET_WIFI_STATUS_AVAILABLE;
    }

    return IM_NET_WIFI_STATUS_LINK_UP;
}

error_code_t im_net_wifi_service_init(void)
{
    thread_ptr_t thread;
    error_code_t ret;

    os_mutex_lock(&g_net_wifi_connect_lock);
    if (g_net_wifi_initialized) {
        os_mutex_unlock(&g_net_wifi_connect_lock);
        return IM_OK;
    }

    memset(g_net_wifi_pending_ssid, 0, sizeof(g_net_wifi_pending_ssid));
    memset(g_net_wifi_pending_pwd, 0, sizeof(g_net_wifi_pending_pwd));
    g_net_wifi_pending_connect_valid = false;
    g_net_wifi_pending_connect_reason = IM_NET_WIFI_CONNECT_REASON_NONE;
    g_net_wifi_connect_state = IM_NET_WIFI_CONNECT_STATE_IDLE;
    g_net_wifi_retry_count = 0;
    g_net_wifi_connect_generation = 0;
    g_net_wifi_join_generation = 0;
    g_net_wifi_cancel_pending = false;
    g_net_wifi_disconnect_request_pending = false;
    g_net_wifi_auto_reconnect_paused_by_scan = false;
    g_net_wifi_auto_profile_index = 0;
    g_net_wifi_auto_profile_index_valid = false;
    g_net_wifi_ip_reported = false;
    memset(g_net_wifi_result_subs, 0, sizeof(g_net_wifi_result_subs));
    g_net_wifi_drv_event_head = 0;
    g_net_wifi_drv_event_count = 0;
    os_mutex_unlock(&g_net_wifi_connect_lock);

    if (im_net_wifi_config_init(NULL) != 0) {
        IM_LOGE("init wifi config failed");
    }

    /* The application is expected to have run the board bring-up (power GPIO
     * and SDIO controller registration) before this call. */
    if (im_net_wifi_init_status_get() == 0) {
        ret = im_net_wifi_init();
        if (ret != IM_OK) {
            IM_LOGE("wifi netif init failed ret=%d", (int)ret);
            return ret;
        }
        ret = im_net_wifi_start();
        if (ret != IM_OK) {
            IM_LOGE("wifi netif start failed ret=%d", (int)ret);
            return ret;
        }
    }

    ret = im_net_wifi_register_callback(im_net_wifi_driver_event_cb, NULL);
    if (ret != IM_OK) {
        IM_LOGE("register wifi events failed");
        return ret;
    }

    thread = os_thread_create("wifi_reconnect", IM_NET_WIFI_RETRY_WORKER_STACK_SIZE,
                           im_net_wifi_service_thread, NULL);
    if (thread == NULL) {
        (void)im_net_wifi_register_callback(NULL, NULL);
        IM_LOGE("create wifi service thread failed");
        return IM_ERR_NO_MEMORY;
    }

    os_mutex_lock(&g_net_wifi_connect_lock);
    g_net_wifi_initialized = true;
    os_mutex_unlock(&g_net_wifi_connect_lock);

    im_net_wifi_connect_start_saved_auto();

    IM_LOGI("wifi service started");

    return IM_OK;
}
