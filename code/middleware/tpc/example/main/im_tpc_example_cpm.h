#ifndef IM_TPC_EXAMPLE_CPM_H
#define IM_TPC_EXAMPLE_CPM_H

#include <stdint.h>

#include "im_error.h"

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief Select the TPC clock parent/rate through CPM and enable the clock.
 *
 * This helper is optional. Keep it disabled on FPGA or when the SPL/BSP
 * already configured the TPC clock. It selects the requested parent when
 * needed, enables both the TPC CGU clock and gate, and verifies that the
 * read-back rate exactly matches @p requested_hz.
 *
 * @param tag Non-NULL log prefix that remains valid for the duration of the
 *            call.
 * @param parent_sel 0=keep the current parent, 1=SCLK_A, 2=MPLL.
 * @param requested_hz Requested non-zero TPC functional clock in Hz.
 *
 * @retval IM_OK The parent selection, exact rate, CGU enable, and gate enable
 *               all passed read-back verification.
 * @retval IM_ERR_INVALID_PARAM @p tag is NULL, @p requested_hz is zero, or
 *                              @p parent_sel is outside 0..2.
 * @retval IM_ERR_NOT_READY The selected parent has no valid clock rate.
 * @retval IM_ERR_BUSY The TPC CGU clock enable reference count is exhausted.
 * @retval IM_ERR_UNSUPPORTED The CPM path rejects the parent/rate, or the
 *                            achieved rate cannot equal @p requested_hz.
 * @retval IM_ERR_TIMEOUT A CPM clock update or PLL state change timed out.
 *
 * @return Other errors from the CPM HAL are returned unchanged.
 *
 * @note Call from task context while TPC is idle and before TPC/MID
 *       initialization. This function is blocking: CPM parent/rate updates
 *       include fixed delays and busy-wait polling.
 * @note Do not call from an ISR or otherwise latency-sensitive context. The
 *       function also logs through IM_LOG*, which is not interrupt safe.
 * @note Call once during initialization unless the caller explicitly balances
 *       the CGU clock enable reference count. If an operation fails after an
 *       earlier step succeeded, the earlier parent or enable changes are not
 *       rolled back.
 */
error_code_t im_tpc_example_cpm_clock_config(const char *tag,
                                             uint32_t parent_sel,
                                             uint32_t requested_hz);

#define IM_TPC_EXAMPLE_CPM_CLOCK_CONFIG_OR_RETURN(tag, parent_sel, \
                                                  requested_hz) \
    do { \
        error_code_t im_tpc_example_cpm_ret_ = \
            im_tpc_example_cpm_clock_config((tag), (parent_sel), \
                                            (requested_hz)); \
        if (im_tpc_example_cpm_ret_ != IM_OK) { \
            return im_tpc_example_cpm_ret_; \
        } \
    } while (0)

#ifdef __cplusplus
}
#endif

#endif /* IM_TPC_EXAMPLE_CPM_H */
