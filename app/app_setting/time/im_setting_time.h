/**
 * @file im_setting_time.h
 * @brief App-side time HMI glue: manual clock set, status-bar refresh and NTP sync.
 */

#ifndef IM_SETTING_TIME_H
#define IM_SETTING_TIME_H

#include <stdint.h>

/**
 * @brief Start the service and the status bar refresh
 *
 * Initialises the time service, registers the status bar refresh as its
 * "time updated" callback, creates the one-minute fallback LVGL timer and
 * starts the service worker (which owns the NTP query, retry and back-off
 * policy). Call it once at start-up, before the settings page can be opened.
 */
void im_setting_time_init(void);

/**
 * @brief Write the RTC time and refresh the status bar
 *
 * @param hour 0-23
 * @param min  0-59
 */
void im_setting_time_set_clock(uint8_t hour, uint8_t min);

/**
 * @brief Write the RTC date and refresh the status bar
 *
 * @param year Full year
 * @param mon  Month, 1-12
 * @param mday Day of month
 */
void im_setting_time_set_date(uint16_t year, uint8_t mon, uint8_t mday);

#endif /* IM_SETTING_TIME_H */
