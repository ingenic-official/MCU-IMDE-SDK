/**
 * @file im_system_watchdog.c
 * @brief System watchdog service: arms the WDT and feeds it from a thread.
 */
#include "im_system_watchdog.h"

#include <stdbool.h>
#include <stddef.h>

#include "im_log.h"
#include "im_system_watchdog_internal.h"
#include "im_wdt.h"
#include "os/mutex.h"
#include "os/thread.h"

#define IM_SYSTEM_WATCHDOG_THREAD_NAME     "im_sys_wdt"
#define IM_SYSTEM_WATCHDOG_THREAD_STACK    2048U
#define IM_SYSTEM_WATCHDOG_FEED_DIVISOR    4U
#define IM_SYSTEM_WATCHDOG_MIN_PERIOD_MS   10U

static thread_ptr_t s_thread;
static uint32_t s_feed_period_ms;
static bool s_running;
static DEFINE_MUTEX(s_supervision_lock);

static uint32_t im_system_watchdog_period_from_timeout(uint32_t timeout_ms)
{
    uint32_t period_ms = timeout_ms / IM_SYSTEM_WATCHDOG_FEED_DIVISOR;

    if (period_ms < IM_SYSTEM_WATCHDOG_MIN_PERIOD_MS) {
        period_ms = IM_SYSTEM_WATCHDOG_MIN_PERIOD_MS;
    }

    return period_ms;
}

static void im_system_watchdog_feed_thread(void *data)
{
    (void)data;

    while (1) {
        uint32_t period_ms;
        bool running;
        error_code_t ret;

        os_mutex_lock(&s_supervision_lock);
        running = s_running;
        period_ms = s_feed_period_ms;
        os_mutex_unlock(&s_supervision_lock);

        if (!running) {
            break;
        }

        ret = im_wdt_feed();
        /* While a reset is pending the WDT middleware rejects every feed. Leave
         * the loop instead of retrying so the feeder stays quiet until the chip
         * resets. */
        if (ret == IM_ERR_BUSY) {
            break;
        }
        if (ret != IM_OK) {
            IM_LOGW("system watchdog: feed failed: %d", (int)ret);
        }

        os_msleep(period_ms);
    }
}

error_code_t im_system_watchdog_init(const im_system_watchdog_config_t *config)
{
    im_wdt_config_t wdt_config;
    uint32_t timeout_ms;
    error_code_t ret;

    os_mutex_lock(&s_supervision_lock);
    if (s_running) {
        os_mutex_unlock(&s_supervision_lock);
        return IM_OK;
    }

    ret = im_wdt_config_default(&wdt_config);
    if (ret != IM_OK) {
        os_mutex_unlock(&s_supervision_lock);
        IM_LOGE("system watchdog: default config failed: %d", (int)ret);
        return ret;
    }
    if ((config != NULL) && (config->timeout_ms != 0U)) {
        wdt_config.timeout_ms = config->timeout_ms;
    }
    timeout_ms = wdt_config.timeout_ms;

    ret = im_wdt_init(&wdt_config);
    if (ret == IM_OK) {
        ret = im_wdt_start();
    }
    if (ret != IM_OK) {
        os_mutex_unlock(&s_supervision_lock);
        IM_LOGE("system watchdog: start failed: %d", (int)ret);
        return ret;
    }

    s_feed_period_ms = (config != NULL) && (config->feed_period_ms != 0U) ?
        config->feed_period_ms : im_system_watchdog_period_from_timeout(timeout_ms);
    if (s_feed_period_ms >= timeout_ms) {
        s_feed_period_ms = im_system_watchdog_period_from_timeout(timeout_ms);
    }
    im_system_watchdog_set_state(true);
    s_running = true;
    s_thread = os_thread_create(IM_SYSTEM_WATCHDOG_THREAD_NAME,
                                IM_SYSTEM_WATCHDOG_THREAD_STACK,
                                im_system_watchdog_feed_thread, NULL);
    if (s_thread == NULL) {
        im_system_watchdog_set_state(false);
        s_running = false;
        os_mutex_unlock(&s_supervision_lock);
        (void)im_wdt_stop();
        IM_LOGE("system watchdog: feeder thread create failed");
        return IM_ERR_NO_MEMORY;
    }
    os_mutex_unlock(&s_supervision_lock);

    IM_LOGI("system watchdog: armed, timeout %lu ms, feed period %lu ms",
            (unsigned long)timeout_ms,
            (unsigned long)s_feed_period_ms);

    return IM_OK;
}

error_code_t im_system_watchdog_deinit(void)
{
    thread_ptr_t thread;

    os_mutex_lock(&s_supervision_lock);
    thread = s_thread;
    s_thread = NULL;
    s_running = false;
    os_mutex_unlock(&s_supervision_lock);

    im_system_watchdog_set_state(false);

    if (thread != NULL) {
        (void)os_thread_join(thread, NULL);
    }

    return im_wdt_stop();
}
