/**
 * @file smart_track_battery.h
 * @brief CZQ7 smart-track product battery monitor (ADC_BAT_PC15 -> ADC1 channel 7).
 *
 * Samples the VSYS divider once per second, applies hysteresis to the
 * low-battery warning and detects a critical battery that should shut the
 * board down. The thresholds are in millivolts at the battery, i.e. before the
 * R16/R19 1:2 divider.
 *
 * Enabled by CONFIG_SMART_TRACK_BATTERY. The USB-only debug setup has no
 * battery; the monitor still runs and reads the charger output.
 */
#ifndef SMART_TRACK_BATTERY_H
#define SMART_TRACK_BATTERY_H

#include <stdbool.h>
#include <stdint.h>

#include "im_error.h"

#ifdef __cplusplus
extern "C" {
#endif

/** Low-battery warning: enter below this level. */
#define SMART_TRACK_BATTERY_LOW_ENTER_MV         3500U
/** Low-battery warning: clear above this level. */
#define SMART_TRACK_BATTERY_LOW_RECOVER_MV       3650U
/** Critical level; must stay below SMART_TRACK_BATTERY_LOW_ENTER_MV. */
#define SMART_TRACK_BATTERY_CRITICAL_MV          3300U
/** Critical state clears above this level (only used if power stayed on). */
#define SMART_TRACK_BATTERY_CRITICAL_RECOVER_MV  3400U
/** Refuse to power on below this level. */
#define SMART_TRACK_BATTERY_POWER_ON_MIN_MV      3400U
/** Conversions averaged per published sample. */
#define SMART_TRACK_BATTERY_SAMPLE_COUNT         8U
/** Delay between sample bursts: one minute, far faster than a single-cell
 * pack can discharge. */
#define SMART_TRACK_BATTERY_SAMPLE_INTERVAL_MS   60000U
/** Samples below SMART_TRACK_BATTERY_CRITICAL_MV needed to confirm a critical
 * battery; two one-minute samples confirm within two minutes. */
#define SMART_TRACK_BATTERY_CRITICAL_WINDOW      2U
/** A rise above this from the oldest sample cancels the critical check. */
#define SMART_TRACK_BATTERY_CRITICAL_RISE_MV     10U

/**
 * @brief Start the battery monitor thread (one sample burst per minute).
 *
 * The thread owns ADC instance 1. Do not call smart_track_battery_read_once() after
 * this function returns: the ADC object is busy and the call returns
 * IM_ERR_BUSY.
 *
 * @return IM_OK on success, IM_ERR_NO_MEMORY if the thread cannot be created.
 */
error_code_t smart_track_battery_start(void);

/**
 * @brief Stop the monitor and release ADC instance 1.
 *
 * Waits up to 2 s for the thread to exit, then deletes it.
 */
void smart_track_battery_stop(void);

/**
 * @brief Read the battery voltage once, without starting the thread.
 *
 * The value is averaged over SMART_TRACK_BATTERY_SAMPLE_COUNT conversions, the
 * same burst the monitor thread uses.
 *
 * @param mv_out Non-NULL output receiving the battery voltage in millivolts.
 * @return IM_OK on success, IM_ERR_BUSY while the monitor is running,
 *         otherwise the ADC error.
 * @note Call before smart_track_battery_start(), for example from the power-on check.
 */
error_code_t smart_track_battery_read_once(uint32_t *mv_out);

/** @return true while the low-battery warning is active. */
bool smart_track_battery_is_low(void);

/** @return true while the critical-battery condition is active. */
bool smart_track_battery_is_critical(void);

/** @return Latest averaged battery voltage in millivolts, or 0 before the
 *          first successful sample. */
uint32_t smart_track_battery_get_mv(void);

#ifdef __cplusplus
}
#endif

#endif /* SMART_TRACK_BATTERY_H */
