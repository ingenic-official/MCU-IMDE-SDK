/**
 * @file im_system_watchdog.h
 * @brief System watchdog service: supervision thread plus reset on request.
 */
#ifndef IM_SYSTEM_WATCHDOG_H
#define IM_SYSTEM_WATCHDOG_H

#include <stdint.h>

#include "im_error.h"

#ifdef __cplusplus
extern "C" {
#endif

/** @brief Service configuration; pass NULL to im_system_watchdog_init(). */
typedef struct {
    /** WDT timeout in milliseconds; 0 selects the SDK default (1000 ms). */
    uint32_t timeout_ms;
    /** Feeder period in milliseconds; 0 selects timeout_ms / 4. */
    uint32_t feed_period_ms;
} im_system_watchdog_config_t;

/**
 * @brief Initialize the watchdog service
 *
 * Configures the HP watchdog for a direct reset, arms it and starts the feeder
 * thread, which feeds it once per period. If the feeder thread stops being
 * scheduled for longer than the timeout, the WDT resets the SoC.
 *
 * Calling it while the service is already initialized returns IM_OK and leaves
 * the running configuration untouched.
 *
 * @return IM_OK on success, otherwise the WDT middleware or thread error
 */
error_code_t im_system_watchdog_init(const im_system_watchdog_config_t *config);

/**
 * @brief Deinitialize the service and disable the watchdog
 *
 * Stops the feeder thread and releases the watchdog. The caller must not rely
 * on the watchdog afterwards.
 *
 * @return IM_OK on success, otherwise the WDT middleware error
 */
error_code_t im_system_watchdog_deinit(void);

/**
 * @brief Restart the SoC through the watchdog
 *
 * Stops feeding and arms the watchdog for an immediate reset. The WDT
 * middleware returns once the counter is running, so this function may return
 * just before the chip resets; callers must not rely on any code after it
 * running.
 *
 * Works with or without a running service: when the service was never
 * initialized, the one-shot path configures the WDT itself, so the reset
 * policy stays the same everywhere.
 *
 * @return IM_OK when the reset was armed, otherwise the WDT middleware error
 */
error_code_t im_system_reboot(void);

#ifdef __cplusplus
}
#endif

#endif /* IM_SYSTEM_WATCHDOG_H */
