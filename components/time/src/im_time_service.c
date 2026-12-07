/**
 * @file im_time_service.c
 * @brief Service life cycle and NTP synchronisation worker.
 *
 * The software clock, timezone and local-time facade are in im_time.c; the NTP
 * wire format is in im_time_ntp.c. This file owns init()/start() and the
 * thread that runs the automatic queries, applies their result and notifies
 * the clock-updated subscribers.
 */

#include "im_time_service.h"
#include "im_time_internal.h"

#include <stdbool.h>
#include <stdint.h>
#include <string.h>
#include <time.h>

#include "im_log.h"
#include "im_time_config.h"
#include "os/mutex.h"
#include "os/thread.h"

#if defined(CONFIG_NET_WIFI_SERVICE)
#include "im_net_wifi.h"
#endif

/* ------------------------------------------------------------ sync worker */

/*
 * The synchronisation worker owns the automatic schedule: it runs the blocking
 * NTP query at the retry/back-off cadence and applies its result, so the
 * application layer gets the clock moved notification without ever touching the
 * network itself. A manual sync (im_time_service_sync_now()) runs the same
 * query on the caller's thread and leaves this schedule alone.
 */

/* Delays the worker puts between attempts, in milliseconds: they are handed to
 * os_msleep(). */
#define IM_TIME_SYNC_RETRY_PERIOD_MS (5 * 1000)                    /* 5 s */
#define IM_TIME_SYNC_FAIL_PERIOD_MS (30 * 60 * 1000)               /* 30 min */
#define IM_TIME_SYNC_SUCCESS_PERIOD_MS (24 * 60 * 60 * 1000)       /* 1 day */
/* Give up after this many consecutive failures and back off. */
#define IM_TIME_SYNC_MAX_RETRIES 50
/* Upper bound on one NTP query: the socket receive timeout in the service. */
#define IM_TIME_SYNC_TIMEOUT_MS 5000
#define IM_TIME_SYNC_THREAD_STACK_SIZE (8 * 1024)
/* How often a worker whose automatic sync is switched off re-reads the switch,
 * so turning it back on does not wait for the daily period. */
#define IM_TIME_AUTO_DISABLED_POLL_MS (60 * 1000)

/* Guards the subscriber table and the started flag: registration, notification
 * and start() may all run on different threads. The worker is permanent once
 * started and never needs this lock. */
static DEFINE_MUTEX(g_time_lock);
static bool g_time_started;

/* Set once im_time_service_init() has completed; gates start(). */
static bool g_time_service_initialized;

/* The app's view of the clock having moved. Runs on the thread that completed
 * the sync. Same subscription shape as the Wi-Fi service: a small table, no
 * unsubscribe. */
#define IM_TIME_UPDATED_SUBS 3
static im_time_updated_cb_t g_time_updated_subs[IM_TIME_UPDATED_SUBS];

/*
 * Ask the Wi-Fi middleware whether the link is up before every attempt. This
 * SDK exposes that through the Wi-Fi netif adapter, which is present only when
 * the network service component is built. Without it (an Ethernet-only image,
 * for example) the query is attempted directly.
 */
#if defined(CONFIG_NET_WIFI_SERVICE)
static bool im_time_network_is_up(void)
{
    im_net_wifi_link_info_t info;

    if (im_net_wifi_link_state_get(&info) != IM_OK) {
        return false;
    }

    return info.associated;
}
#else
static bool im_time_network_is_up(void)
{
    return true;
}
#endif

error_code_t im_time_service_subscribe_time_updated(im_time_updated_cb_t cb)
{
    int i;

    if (cb == NULL) {
        return IM_ERR_INVALID_PARAM;
    }

    os_mutex_lock(&g_time_lock);
    for (i = 0; i < IM_TIME_UPDATED_SUBS; i++) {
        if (g_time_updated_subs[i] == cb) {
            os_mutex_unlock(&g_time_lock);
            return IM_OK;
        }
    }
    for (i = 0; i < IM_TIME_UPDATED_SUBS; i++) {
        if (g_time_updated_subs[i] == NULL) {
            g_time_updated_subs[i] = cb;
            os_mutex_unlock(&g_time_lock);
            return IM_OK;
        }
    }
    os_mutex_unlock(&g_time_lock);

    IM_LOGE("no room for another clock-updated subscriber");

    return IM_ERR_NO_MEMORY;
}

static void im_time_notify_time_updated(void)
{
    im_time_updated_cb_t cbs[IM_TIME_UPDATED_SUBS];
    int i;

    os_mutex_lock(&g_time_lock);
    memcpy(cbs, g_time_updated_subs, sizeof(cbs));
    os_mutex_unlock(&g_time_lock);

    for (i = 0; i < IM_TIME_UPDATED_SUBS; i++) {
        if (cbs[i] != NULL) {
            cbs[i]();
        }
    }
}

/* See auto_time_enable in im_time_config.h for the contract. An unreadable
 * configuration keeps the previous behaviour and syncs. */
static bool im_time_auto_sync_enabled(void)
{
    im_time_config_t config;

    if (im_time_get_config(&config) != IM_OK) {
        return true;
    }

    return config.auto_time_enable;
}

/* One sync: query, set the clock and tell the app it moved. */
static error_code_t im_time_sync_once(void)
{
    uint32_t utc_epoch = 0;
    struct timespec ts;
    error_code_t ret;

    ret = im_time_ntp_query(IM_TIME_SYNC_TIMEOUT_MS, &utc_epoch);
    if (ret != IM_OK) {
        return ret;
    }

    ts.tv_sec = (time_t)utc_epoch;
    ts.tv_nsec = 0;
    ret = im_time_settimeofday(&ts);
    if (ret != IM_OK) {
        IM_LOGE("write the software clock failed");
        return ret;
    }

    im_time_notify_time_updated();

    return IM_OK;
}

error_code_t im_time_service_sync_now(void)
{
    /* Runs on the caller's thread; the worker keeps only the automatic
     * schedule. The NTP query lock still admits one query at a time, so a call
     * that races a worker attempt reports IM_ERR_BUSY. */
    if (!g_time_service_initialized) {
        return IM_ERR_NOT_READY;
    }

    return im_time_sync_once();
}

static void im_time_sync_thread(void *user_data)
{
    int retry_times = 0;
    /* Delay before the next attempt. Zero on the first pass, so start-up still
     * syncs straight away. */
    uint32_t wait_ms = 0;
    /* The retry loop runs every 5 s, so warn once per outage instead of once
     * per attempt. */
    bool network_down = false;

    (void)user_data;

    while(1) {
        if (wait_ms != 0) {
            os_msleep(wait_ms);
        }

        if (!im_time_auto_sync_enabled()) {
            /* Nothing scheduled: sleep, but come back often enough to notice
             * the switch being turned back on. The failure streak starts over
             * when it does. */
            retry_times = 0;
            wait_ms = IM_TIME_AUTO_DISABLED_POLL_MS;
            continue;
        }

        if (retry_times > IM_TIME_SYNC_MAX_RETRIES) {
            retry_times = 0;
            IM_LOGE("time synchronization failed, check the network");
            wait_ms = IM_TIME_SYNC_FAIL_PERIOD_MS;
            continue;
        }

        if (!im_time_network_is_up()) {
            retry_times++;
            if (!network_down) {
                network_down = true;
                IM_LOGW("network is down, retrying NTP later");
            }
            wait_ms = IM_TIME_SYNC_RETRY_PERIOD_MS;
            continue;
        }
        network_down = false;

        if (im_time_sync_once() != IM_OK) {
            retry_times++;
            wait_ms = IM_TIME_SYNC_RETRY_PERIOD_MS;
            continue;
        }

        /* Clean up and wait for the next sync (once a day) */
        retry_times = 0;
        wait_ms = IM_TIME_SYNC_SUCCESS_PERIOD_MS;
    }
}

/* --------------------------------------------------------------- life cycle */

static bool im_time_service_get_initialized(void)
{
    return g_time_service_initialized;
}

error_code_t im_time_service_init(const im_time_config_t *config)
{
    if (g_time_service_initialized) {
        return IM_OK;
    }

    im_time_ntp_init();

    if (config != NULL) {
        /* Imported configuration: RAM only, the caller owns any file behind
         * it. A NULL config keeps the persisted/default path below. */
        if (im_time_update_config(config) != IM_OK) {
            IM_LOGE("import time config failed");
            return IM_ERR_INVALID_PARAM;
        }
    } else if (im_time_config_init(NULL) != 0) {
        /* Non-fatal: the default zone below applies and the NTP server keeps
         * its built-in value, so the layer is fully usable. The log line is
         * the only report, exactly like the Wi-Fi service's configuration. */
        IM_LOGE("init time config failed");
    }

    /* Only the zone is applied here; the clock stays invalid until an NTP
     * result is written. */
    im_time_timezone_init();

    g_time_service_initialized = true;

    return IM_OK;
}

error_code_t im_time_service_start(void)
{
    if (!im_time_service_get_initialized()) {
        return IM_ERR_NOT_READY;
    }

    os_mutex_lock(&g_time_lock);
    if (g_time_started) {
        os_mutex_unlock(&g_time_lock);
        return IM_OK;
    }
    /* Creating the thread under the lock keeps two concurrent starts from
     * producing two workers. The worker runs for the life of the program. */
    if (os_thread_create("im_time_worker", IM_TIME_SYNC_THREAD_STACK_SIZE,
                         im_time_sync_thread, NULL) == NULL) {
        os_mutex_unlock(&g_time_lock);
        IM_LOGE("create time sync worker failed");
        return IM_ERR_NO_MEMORY;
    }
    g_time_started = true;
    os_mutex_unlock(&g_time_lock);

    return IM_OK;
}
