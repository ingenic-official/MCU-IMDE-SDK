/**
 * @file im_system_watchdog_example.h
 * @brief Entry point of the watchdog service example application.
 */
#ifndef IM_SYSTEM_WATCHDOG_EXAMPLE_H
#define IM_SYSTEM_WATCHDOG_EXAMPLE_H

/**
 * @brief Start the watchdog service and idle
 *
 * @return 0 when the example completed (it does not return on success),
 *         otherwise the startup error
 */
int im_system_watchdog_example_start(void);

#endif /* IM_SYSTEM_WATCHDOG_EXAMPLE_H */
