/**
 * @file hal_isp_clock.h
 * @brief HAL APIs for the G32S10 ISP module clock.
 */
#ifndef HAL_ISP_CLOCK_H
#define HAL_ISP_CLOCK_H

#include "im_debug.h"
#include "im_error.h"
#include "im_types.h"

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief Rate requested by hal_isp_clock_enable(); the 4-bit divider lands on
 *        the next not-greater step, so the exact value is not critical.
 */
#define HAL_ISP_CLOCK_DEFAULT_HZ 100000000U

/**
 * @brief Enable the ISP module clock before any ISP register access, otherwise
 *        every ISP read returns a constant and every write is dropped.
 * @return IM_OK on success, otherwise an error code from CPM.
 * @note Shared by both ISP instances and reference counted; pair with disable.
 */
error_code_t hal_isp_clock_enable(void);

/**
 * @brief Release one reference taken by hal_isp_clock_enable().
 *
 * The clock keeps running while any camera still holds a reference.
 *
 * @return IM_OK on success, otherwise an error code from CPM.
 */
error_code_t hal_isp_clock_disable(void);

/**
 * @brief Select the ISP module clock rate.
 *
 * @param rate_hz Requested rate in Hz; zero is rejected.
 * @return IM_OK on success, IM_ERR_INVALID_PARAM when @p rate_hz is zero,
 *         otherwise an error code from CPM.
 */
error_code_t hal_isp_clock_set_rate_hz(uint32_t rate_hz);

/**
 * @brief Read the current ISP module clock rate.
 *
 * @param rate_hz_out Receives the rate in Hz.
 * @return IM_OK on success, IM_ERR_INVALID_PARAM when @p rate_hz_out is NULL,
 *         otherwise an error code from CPM.
 */
error_code_t hal_isp_clock_get_rate_hz(uint32_t *rate_hz_out);

#ifdef __cplusplus
}
#endif

#endif /* HAL_ISP_CLOCK_H */
