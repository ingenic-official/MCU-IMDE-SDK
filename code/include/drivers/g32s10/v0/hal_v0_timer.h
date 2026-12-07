/**
 * @file hal_v0_timer.h
 * @brief V0 CLINT timer HAL.
 */
#ifndef HAL_V0_TIMER_H
#define HAL_V0_TIMER_H

#include <stdbool.h>
#include <stdint.h>

#include "im_error.h"
#include "im_types.h"

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief Initialize the V0 timer HAL.
 *
 * @return IM_OK on success, or an error code from interrupt registration or
 *         timer interrupt enable.
 * @note V0-side boot/task context only. Call before other hal_v0_timer_* APIs.
 *       The function is idempotent, but it is not intended for interrupt
 *       context or concurrent initialization from multiple contexts.
 */
error_code_t hal_v0_timer_init(void);

/**
 * @brief Check whether the V0 timer HAL has been initialized.
 *
 * @return true after hal_v0_timer_init() has completed successfully.
 * @note Non-blocking and safe for status checks from normal or interrupt
 *       context.
 */
bool hal_v0_timer_is_initialized(void);

/**
 * @brief Read the raw V0 CLINT timer count.
 *
 * @param[out] count_out Raw timer count output. Must not be NULL.
 * @return IM_OK on success, IM_ERR_INVALID_PARAM when @p count_out is NULL,
 *         IM_ERR_NOT_READY before timer initialization.
 * @note Non-blocking V0-side API.
 */
error_code_t hal_v0_timer_get_count(uint64_t *count_out);

/**
 * @brief Get monotonic V0 time in microseconds.
 *
 * @param[out] time_us_out Time output in microseconds. Must not be NULL.
 * @return IM_OK on success, IM_ERR_INVALID_PARAM when @p time_us_out is NULL,
 *         IM_ERR_NOT_READY before timer initialization.
 * @note Non-blocking V0-side API.
 */
error_code_t hal_v0_timer_get_time_us(uint64_t *time_us_out);

/**
 * @brief Get monotonic V0 time in milliseconds.
 *
 * @param[out] time_ms_out Time output in milliseconds. Must not be NULL.
 * @return IM_OK on success, IM_ERR_INVALID_PARAM when @p time_ms_out is NULL,
 *         IM_ERR_NOT_READY before timer initialization.
 * @note Non-blocking V0-side API. The value is truncated to 32 bits.
 */
error_code_t hal_v0_timer_get_time_ms(uint32_t *time_ms_out);

/**
 * @brief Busy-wait for the requested number of microseconds.
 *
 * @param delay_us Delay duration in microseconds.
 * @return IM_OK on success, IM_ERR_NOT_READY before timer initialization.
 * @note This function spins until the delay expires. Do not call it from
 *       interrupt context or other latency-sensitive paths.
 */
error_code_t hal_v0_timer_delay_us(uint32_t delay_us);

/**
 * @brief Busy-wait for the requested number of milliseconds.
 *
 * @param delay_ms Delay duration in milliseconds.
 * @return IM_OK on success, IM_ERR_INVALID_PARAM if the millisecond-to-
 *         microsecond conversion would overflow, IM_ERR_NOT_READY before timer
 *         initialization.
 * @note This function spins until the delay expires. Do not call it from
 *       interrupt context or other latency-sensitive paths.
 */
error_code_t hal_v0_timer_delay_ms(uint32_t delay_ms);

/**
 * @brief Set a V0 timer compare deadline in microseconds.
 *
 * @param deadline_us Absolute deadline in microseconds.
 * @return IM_OK on success, IM_ERR_NOT_READY before timer initialization.
 * @note V0-side API. This programs the single V0 timer compare deadline;
 *       callers must serialize multiple logical users of the deadline source.
 */
error_code_t hal_v0_timer_set_deadline_us(uint64_t deadline_us);

/**
 * @brief Disable the V0 timer compare deadline.
 *
 * @return IM_OK on success, IM_ERR_NOT_READY before timer initialization.
 * @note V0-side API. This cancels the single V0 timer compare deadline.
 */
error_code_t hal_v0_timer_cancel_deadline(void);

#ifdef __cplusplus
}
#endif

#endif /* HAL_V0_TIMER_H */
