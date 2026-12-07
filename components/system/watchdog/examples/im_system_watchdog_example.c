/**
 * @file im_system_watchdog_example.c
 * @brief Minimal watchdog service application: arm it, then idle.
 *
 * The service feeds the WDT from its own thread. Nothing in the application
 * has to touch the watchdog again, so a hang anywhere in the image -- the
 * feeder thread included -- resets the SoC.
 */
#include "im_system_watchdog_example.h"

#include "im_log.h"
#include "im_system_watchdog.h"
#include "os/thread.h"

/* Four feed periods per timeout: a missed feed has to happen more than once
 * before the SoC resets. */
#define IM_WATCHDOG_EXAMPLE_TIMEOUT_MS 4000U
#define IM_WATCHDOG_EXAMPLE_FEED_MS    1000U
#define IM_WATCHDOG_EXAMPLE_REPORT_MS  5000U

int im_system_watchdog_example_start(void)
{
    im_system_watchdog_config_t config;
    error_code_t ret;

    config.timeout_ms = IM_WATCHDOG_EXAMPLE_TIMEOUT_MS;
    config.feed_period_ms = IM_WATCHDOG_EXAMPLE_FEED_MS;

    ret = im_system_watchdog_init(&config);
    if (ret != IM_OK) {
        IM_LOGE("watchdog example: start failed ret=%d", (int)ret);
        return -1;
    }

    IM_LOGI("watchdog example: armed, timeout %lu ms, feed period %lu ms",
            (unsigned long)config.timeout_ms,
            (unsigned long)config.feed_period_ms);

    /* Idle forever: the feeder thread keeps the SoC alive. If this thread is
     * the only one left running the watchdog still stays fed, which is the
     * documented behaviour of the service. */
    while (1) {
        os_msleep(IM_WATCHDOG_EXAMPLE_REPORT_MS);
        IM_LOGI("watchdog example: alive");
    }

    return 0;
}
