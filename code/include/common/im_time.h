/**
 * @file im_time.h
 * @brief Common system time and delay APIs.
 */
#ifndef IM_TIME_H
#define IM_TIME_H

#include "im_error.h"
#include "im_types.h"

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief Initialize the SoC systick/timebase backend.
 * @return IM_OK on success, otherwise an error code.
 * @note The current V1 implementation uses CLINT mtime as the free-running
 *       time source and the TCU OST external IRQ as the one-shot systick
 *       event backend.
 */
error_code_t sys_time_init(void);

/**
 * @brief Check whether the systick backend has been initialized.
 * @return true when sys_time_init() has completed.
 */
bool sys_time_is_initialized(void);

/**
 * @brief Get monotonic time in microseconds.
 * @return Monotonic time in microseconds.
 */
uint64_t sys_time_get_us(void);

/**
 * @brief Get monotonic time in milliseconds.
 * @return Monotonic time in milliseconds.
 */
uint32_t sys_time_get_ms(void);

/**
 * @brief Busy-wait for the requested number of microseconds.
 * @param delay_us Delay duration in microseconds.
 */
void sys_time_delay_us(uint32_t delay_us);

/**
 * @brief Busy-wait for the requested number of milliseconds.
 * @param delay_ms Delay duration in milliseconds.
 */
void sys_time_delay_ms(uint32_t delay_ms);

#ifdef __cplusplus
}
#endif

#endif /* IM_TIME_H */
