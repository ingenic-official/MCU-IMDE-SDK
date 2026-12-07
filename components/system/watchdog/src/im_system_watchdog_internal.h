/**
 * @file im_system_watchdog_internal.h
 * @brief State shared by the supervision and reboot parts of the service.
 */
#ifndef IM_SYSTEM_WATCHDOG_INTERNAL_H
#define IM_SYSTEM_WATCHDOG_INTERNAL_H

#include <stdbool.h>

/**
 * @brief Report whether this service has armed the WDT.
 *
 * The supervision service owns the flag: im_system_watchdog_init() sets it
 * once im_wdt_start() succeeded, im_system_watchdog_deinit() clears it. The
 * reboot entry only reads it, to decide between reusing the armed WDT and
 * configuring a one-shot one.
 *
 * @return true while the WDT is armed by this service.
 */
bool im_system_watchdog_get_state(void);

/**
 * @brief Update the armed flag.
 *
 * @param initialized true once the WDT is armed, false once it is released.
 */
void im_system_watchdog_set_state(bool initialized);

#endif /* IM_SYSTEM_WATCHDOG_INTERNAL_H */
