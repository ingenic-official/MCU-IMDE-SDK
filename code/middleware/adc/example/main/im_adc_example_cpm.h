#ifndef IM_ADC_EXAMPLE_CPM_H
#define IM_ADC_EXAMPLE_CPM_H

#include <stdint.h>

#include "adc_regs.h"
#include "im_error.h"

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief Select the SADC clock parent/rate through CPM and enable the clock.
 *
 * Optional helper for the ADC MID example: the MID and HAL layers never touch
 * CPM, so a board image that wants the example to own its SADC clock can call
 * this once before the first ADC access. Keep it disabled on FPGA (or when the
 * SPL/BSP already configured the clock).
 *
 * 使用示例（板测，示例自己建立时钟）：
 * @code
 *   ret = im_adc_example_cpm_clock_config(ADC0,
 *                                         "ADC MID example",
 *                                         1U,        // parent: EXTAL
 *                                         24000000U); // requested Hz
 *   if (ret != IM_OK) {
 *       return (int)ret;
 *   }
 * @endcode
 *
 * 也可以直接用下面的便捷宏，失败时从调用函数返回错误码：
 * @code
 *   IM_ADC_EXAMPLE_CPM_CLOCK_CONFIG_OR_RETURN(ADC0, "ADC MID example", 1U,
 *                                             24000000U);
 * @endcode
 *
 * @param adcx ADC instance; selects the CGU/gate id (ADC0 or ADC1).
 * @param tag Log prefix, for example "ADC MID example".
 * @param parent_sel 0=keep the current parent, 1=EXTAL, 2=SCLK_A, 3=MPLL.
 * @param requested_hz Requested SADC module clock in Hz; the CGU can only
 *        divide its source down, so the achieved rate may be lower and is
 *        reported in the log.
 * @return IM_OK on success, otherwise the failing CPM error code.
 */
error_code_t im_adc_example_cpm_clock_config(adc_regs_t *adcx,
                                             const char *tag,
                                             uint32_t parent_sel,
                                             uint32_t requested_hz);

/* 配置时钟，失败时从调用函数直接返回错误码。 */
#define IM_ADC_EXAMPLE_CPM_CLOCK_CONFIG_OR_RETURN(adcx, tag, parent_sel, \
                                                 requested_hz) \
    do { \
        error_code_t im_adc_example_cpm_ret_ = im_adc_example_cpm_clock_config( \
            (adcx), (tag), (parent_sel), (requested_hz)); \
        if (im_adc_example_cpm_ret_ != IM_OK) { \
            return im_adc_example_cpm_ret_; \
        } \
    } while (0)

#ifdef __cplusplus
}
#endif

#endif /* IM_ADC_EXAMPLE_CPM_H */
