/**
 * @file im_system_watchdog_reboot.c
 * @brief Reset the SoC through the system watchdog.
 *
 * Kept apart from the supervision thread: a reset request is a one-shot WDT
 * action, not something the feeder owns. The armed flag in
 * im_system_watchdog_internal.h is owned by the supervision lifecycle; this
 * file only reads it.
 */
#include "im_system_watchdog.h"

#include <stdbool.h>

#include "im_log.h"
#include "im_system_watchdog_internal.h"
#include "im_wdt.h"

error_code_t im_system_reboot(void)
{
    im_wdt_config_t config;
    bool initialized;
    error_code_t ret;

    initialized = im_system_watchdog_get_state();
    if (initialized) {
        /* The running service already armed the WDT; it only needs the
         * shortest legal reset. The feeder stops on its next feed, which the
         * middleware rejects while the reset is pending. */
        ret = im_wdt_restart();
    } else {
        /* The service never armed the WDT (or was stopped): configure the
         * same default watchdog for a one-shot reset so every reboot path
         * behaves identically. */
        ret = im_wdt_config_default(&config);
        if (ret == IM_OK) {
            ret = im_wdt_init(&config);
        }
        if (ret == IM_OK) {
            ret = im_wdt_restart();
        }
    }

    if (ret != IM_OK) {
        IM_LOGE("system watchdog: reset request failed: %d", (int)ret);
    }

    return ret;
}
