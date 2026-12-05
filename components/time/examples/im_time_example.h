/**
 * @file im_time_example.h
 * @brief Entry point of the time service example.
 *
 * The example is a complete firmware application built by its defconfig.
 */
#ifndef IM_TIME_EXAMPLE_H
#define IM_TIME_EXAMPLE_H

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief Start the time service example
 *
 * Brings the board radio up, joins the configured Wi-Fi network, then
 * initialises the time service, applies the configured timezone and NTP
 * server, subscribes to the clock-updated notification and starts the sync
 * worker. The worker queries NTP immediately and retries on its own after a
 * failure. Prints the UTC and local time once a minute; before the first sync
 * the clock is invalid and the line says so.
 *
 * @return 0 on success, a negative value on failure
 */
int im_time_example_start(void);

/** @brief Stop the example's report loop (the services keep running) */
void im_time_example_stop(void);

#ifdef __cplusplus
}
#endif

#endif /* IM_TIME_EXAMPLE_H */
