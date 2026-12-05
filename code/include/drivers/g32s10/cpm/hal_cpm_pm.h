/**
 * @file hal_cpm_pm.h
 * @brief G32S10 CPM power-management HAL.
 *
 * Owns CPM-side idle/sleep configuration and module power-down controls.
 * It does not decide when a mode is entered; the G32S10 PM HAL calls these
 * primitives in the documented order.
 */
#ifndef HAL_CPM_PM_H
#define HAL_CPM_PM_H

#include <stdbool.h>
#include <stdint.h>

#include "im_error.h"

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief Select CPM IDLE mode and optionally stop the CPU clock.
 * @param stop_cpu_clock true when IDLE should stop the CPU clock.
 * @return IM_OK on success.
 */
error_code_t hal_cpm_pm_set_idle_mode(bool stop_cpu_clock);

/**
 * @brief Select CPM SLEEP mode.
 * @return IM_OK on success.
 */
error_code_t hal_cpm_pm_set_sleep_mode(void);

/**
 * @brief Read the current LPC_R sleep-instruction mode.
 * @return Raw LPC_R field value (0 = IDLE, 1 = SLEEP).
 */
uint32_t hal_cpm_pm_get_sleep_instruction_mode(void);

/**
 * @brief Check whether IDLE CPU-clock stopping is disabled.
 * @return true when IDLE_DIS is set, otherwise false.
 */
bool hal_cpm_pm_is_idle_clock_stop_disabled(void);

/**
 * @brief Request CPU power-down during SLEEP mode.
 * @return IM_OK on success.
 */
error_code_t hal_cpm_pm_enable_cpu_power_down(void);

/**
 * @brief Request CPU exit from SLEEP-mode power-down.
 * @return IM_OK on success.
 */
error_code_t hal_cpm_pm_disable_cpu_power_down(void);

/**
 * @brief Check whether CPU power-down is requested for SLEEP mode.
 * @return true when OPCR.PD is set, otherwise false.
 */
bool hal_cpm_pm_is_cpu_power_down_enabled(void);

/**
 * @brief Request TNPU power-down during SLEEP mode.
 * @return IM_OK on success.
 */
error_code_t hal_cpm_pm_enable_tnpu_power_down(void);

/**
 * @brief Request TNPU exit from SLEEP-mode power-down.
 * @return IM_OK on success.
 */
error_code_t hal_cpm_pm_disable_tnpu_power_down(void);

/**
 * @brief Check whether TNPU power-down is requested.
 * @return true when LPCR.TNPU_PD is set, otherwise false.
 */
bool hal_cpm_pm_is_tnpu_power_down_enabled(void);

/**
 * @brief Wait until TNPU reaches the requested power-down state.
 * @param entered true waits for TNPU power-down state, false waits for exit.
 * @return IM_OK on success, IM_ERR_TIMEOUT on timeout.
 */
error_code_t hal_cpm_pm_wait_tnpu_state(bool entered);

/**
 * @brief Clear every HP-domain clock-stop mask during retained wake.
 * @note This PM recovery primitive is available before hal_cpm_init(). It is
 *       intended only for the early V1 resume trampoline.
 */
void hal_cpm_pm_clear_hp_clock_stop_masks(void);

/**
 * @brief Write the MEMCTRL_MA0 register.
 * @param value Register value.
 */
void hal_cpm_pm_set_memctrl_ma0(uint32_t value);

/**
 * @brief Read the MEMCTRL_MA0 register.
 * @return Register value.
 */
uint32_t hal_cpm_pm_get_memctrl_ma0(void);

/**
 * @brief Write the MEMCTRL_MA1 register.
 * @param value Register value.
 */
void hal_cpm_pm_set_memctrl_ma1(uint32_t value);

/**
 * @brief Read the MEMCTRL_MA1 register.
 * @return Register value.
 */
uint32_t hal_cpm_pm_get_memctrl_ma1(void);

#ifdef __cplusplus
}
#endif

#endif /* HAL_CPM_PM_H */
