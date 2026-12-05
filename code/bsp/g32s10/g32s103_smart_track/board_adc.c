/**
 * @file board_adc.c
 * @brief G32S103 smart_track battery ADC module clock.
 *
 * Mirrors the clock sequence the SDK HAL examples use for the SADC blocks:
 * select EXTAL on the CGU, program its rate, then open the CGU clock and the
 * AON gate. Without it ADC1 conversions never complete and polling reads fail
 * with IM_ERR_TIMEOUT.
 */
#include "im_config.h"
#include "board_adc.h"

#if defined(CONFIG_DRIVER_CPM)

#include <stdbool.h>

#include "hal_cpm.h"
#include "im_log.h"

/* EXTAL is 24 MHz and the CGU divider is 1, so the module clock equals the
 * oscillator and 24 MHz is reachable exactly. */
#define BOARD_ADC_CLOCK_HZ 24000000U

error_code_t board_adc_clock_enable(void)
{
    static bool s_clock_enabled;
    error_code_t ret;

    if (s_clock_enabled) {
        return IM_OK;
    }

    /* Select EXTAL explicitly: it also sets the CGU external-clock enable bit,
     * which the divider write alone does not cover. */
    ret = hal_cpm_clk_set_parent(HAL_CPM_ID_CLK_CGU_SADC1,
                                 HAL_CPM_ID_CLK_EXTAL);
    if (ret == IM_OK) {
        ret = hal_cpm_clk_set_rate_hz(HAL_CPM_ID_CLK_CGU_SADC1,
                                      BOARD_ADC_CLOCK_HZ);
    }
    if (ret == IM_OK) {
        ret = hal_cpm_clk_enable(HAL_CPM_ID_CLK_CGU_SADC1);
    }
    if (ret == IM_OK) {
        ret = hal_cpm_clk_enable(HAL_CPM_ID_GATE_SADC1);
    }
    if (ret != IM_OK) {
        /* Boot runs this before the console is up, so the caller may run it
         * again once logging works. */
        IM_LOGE("smart_track adc: SADC1 clock enable failed ret=%d", (int)ret);
        return ret;
    }

    s_clock_enabled = true;
    return IM_OK;
}

#else /* CONFIG_DRIVER_CPM */

error_code_t board_adc_clock_enable(void)
{
    return IM_ERR_UNSUPPORTED;
}

#endif /* CONFIG_DRIVER_CPM */
