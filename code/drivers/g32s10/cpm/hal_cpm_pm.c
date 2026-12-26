/**
 * @file hal_cpm_pm.c
 * @brief G32S10 CPM power-management HAL implementation.
 */

#include "hal_cpm_pm.h"

#include <stdbool.h>
#include <stdint.h>

#include "im_error.h"
#include "im_time.h"
#include "ll_aon.h"
#include "ll_cpm.h"

#define HAL_CPM_PM_TNPU_TIMEOUT_US  1000000U
#define HAL_CPM_PM_DELAY_STEP_US    10U
#define HAL_CPM_PM_TNPU_TIMEOUT_CYCLES 1000000U
#define HAL_CPM_PM_SETTLE_CYCLES    100U

error_code_t hal_cpm_pm_set_idle_mode(bool stop_cpu_clock)
{
    ll_cpm_set_sleep_instruction_mode(CPM_SLEEP_INSTRUCTION_MODE_IDLE);
    if (stop_cpu_clock) {
        ll_cpm_enable_idle_clock_stop();
    } else {
        ll_cpm_disable_idle_clock_stop();
    }

    return IM_OK;
}

error_code_t hal_cpm_pm_set_sleep_mode(void)
{
    ll_aon_clear_light_sleep_wakeup_request();
    ll_cpm_set_sleep_instruction_mode(CPM_SLEEP_INSTRUCTION_MODE_SLEEP);
    return IM_OK;
}

uint32_t hal_cpm_pm_get_sleep_instruction_mode(void)
{
    return ll_cpm_get_sleep_instruction_mode();
}

bool hal_cpm_pm_is_idle_clock_stop_disabled(void)
{
    return ll_cpm_is_idle_clock_stop_disabled();
}

error_code_t hal_cpm_pm_enable_cpu_power_down(void)
{
    ll_cpm_enable_cpu_power_down();
    return IM_OK;
}

error_code_t hal_cpm_pm_disable_cpu_power_down(void)
{
    ll_cpm_disable_cpu_power_down();
    return IM_OK;
}

bool hal_cpm_pm_is_cpu_power_down_enabled(void)
{
    return ll_cpm_is_cpu_power_down_enabled();
}

error_code_t hal_cpm_pm_enable_tnpu_power_down(void)
{
    ll_cpm_enable_tnpu_power_down();
    return IM_OK;
}

error_code_t hal_cpm_pm_disable_tnpu_power_down(void)
{
    ll_cpm_disable_tnpu_power_down();
    return IM_OK;
}

bool hal_cpm_pm_is_tnpu_power_down_enabled(void)
{
    return ll_cpm_is_tnpu_power_down_enabled();
}

error_code_t hal_cpm_pm_wait_tnpu_state(bool entered)
{
#if defined(CONFIG_BUILD_CORE_V0)
    /* V0 may be executing from the LP-retained SRAM while the CPM timer
     * source is being changed. Keep this poll independent of im_time. */
    uint32_t timeout_cycles = HAL_CPM_PM_TNPU_TIMEOUT_CYCLES;

    while (ll_cpm_is_tnpu_power_down_state() != entered) {
        if (timeout_cycles == 0U) {
            return IM_ERR_TIMEOUT;
        }
        timeout_cycles--;
        __asm__ volatile ("nop");
    }
    return IM_OK;
#else
    uint32_t timeout_us = HAL_CPM_PM_TNPU_TIMEOUT_US;

    while (ll_cpm_is_tnpu_power_down_state() != entered) {
        if (timeout_us == 0U) {
            return IM_ERR_TIMEOUT;
        }

        if (timeout_us < HAL_CPM_PM_DELAY_STEP_US) {
            timeout_us = 0U;
        } else {
            sys_time_delay_us(HAL_CPM_PM_DELAY_STEP_US);
            timeout_us -= HAL_CPM_PM_DELAY_STEP_US;
        }
    }

    return IM_OK;
#endif
}

void hal_cpm_pm_clear_hp_clock_stop_masks(void)
{
    uint32_t delay;

    ll_aon_hpclkgr0_clear_stop_mask(UINT32_MAX);
    ll_aon_hpclkgr1_clear_stop_mask(UINT32_MAX);
    __asm__ volatile ("fence iorw, iorw" ::: "memory");
    for (delay = 0U; delay < HAL_CPM_PM_SETTLE_CYCLES; delay++) {
        __asm__ volatile ("nop");
    }
}

void hal_cpm_pm_set_memctrl_ma0(uint32_t value)
{
    ll_cpm_set_memctrl_ma0(value);
}

uint32_t hal_cpm_pm_get_memctrl_ma0(void)
{
    return ll_cpm_get_memctrl_ma0();
}

void hal_cpm_pm_set_memctrl_ma1(uint32_t value)
{
    ll_cpm_set_memctrl_ma1(value);
}

uint32_t hal_cpm_pm_get_memctrl_ma1(void)
{
    return ll_cpm_get_memctrl_ma1();
}
