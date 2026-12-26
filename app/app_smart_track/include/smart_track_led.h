/**
 * @file smart_track_led.h
 * @brief Gimbal front-panel LED indication for the smart-track application.
 *
 * Drives the two SoC-controlled LEDs on the CZQ7 gimbal:
 *   - green FACE_CHECK_PC00: tracking status; solid while a target is tracked,
 *     1 Hz slow blink otherwise, off during a low battery.
 *   - red BAT_UV_PC01: battery warning; off normally, 4 Hz fast blink on a low
 *     battery, solid on a critical battery.
 *
 * The charger LEDs (red BAT_CHG / green BAT_FULL) are driven by the ETA4776
 * and are not touched here.
 * This module is built for product mode when CONFIG_SMART_TRACK_LED is enabled.
 */
#ifndef SMART_TRACK_LED_H
#define SMART_TRACK_LED_H

#include "im_error.h"

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief Start the LED indication thread.
 *
 * Reads the tracking state from smart_track_motor. With CONFIG_SMART_TRACK_BATTERY
 * enabled, also reads smart_track_battery for battery warnings. Start after
 * the relevant modules are initialized.
 *
 * @return IM_OK on success, IM_ERR_NO_MEMORY if the thread cannot be created.
 */
error_code_t smart_track_led_start(void);

/**
 * @brief Stop the LED thread and turn both LEDs off.
 *
 * Waits up to 1 s for the thread to exit.
 */
void smart_track_led_stop(void);

#ifdef __cplusplus
}
#endif

#endif /* SMART_TRACK_LED_H */
