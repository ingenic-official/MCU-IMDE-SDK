/**
 * @file hal_aon.h
 * @brief G32S10 AON power-management HAL.
 *
 * This HAL owns AON-level power sequencing: LP/RT clock selection, light
 * sleep, HP power down, retention, deep sleep, and hibernate. It deliberately
 * does not own CPM clock-tree programming or driver suspend policies; those
 * belong to hal_cpm and the PM middleware.
 */
#ifndef HAL_AON_H
#define HAL_AON_H

#include <stdbool.h>
#include <stdint.h>

#include "cpm_regs.h"
#include "im_error.h"

#ifdef __cplusplus
extern "C" {
#endif

/**
 * AON_FLAG bit layout.
 *
 * Bits 3:0 select the hardware low-power mode. Bit 4 controls whether the
 * BootROM/AON wake path switches the V0 and RTC clocks back to CPM (zero) or
 * leaves their current source unchanged (one). Bits 31:5 are reserved.
 */
#define HAL_AON_FLAG_MODE_MASK             0x0FU
#define HAL_AON_FLAG_CLK_BIT              (1U << 4)
#define HAL_AON_FLAG_DEFINED_MASK         (HAL_AON_FLAG_MODE_MASK | \
                                           HAL_AON_FLAG_CLK_BIT)

/** Hardware low-power mode values in AON_FLAG[3:0]. */
#define HAL_AON_MODE_ACTIVE     0U
#define HAL_AON_MODE_IDLE       1U
#define HAL_AON_MODE_LIGHT_PD   2U
#define HAL_AON_MODE_RETENTION  3U
#define HAL_AON_MODE_DEEP       4U
#define HAL_AON_MODE_HIBERNATE  5U
#define HAL_AON_MODE_LIGHT_NOR  6U
#define HAL_AON_MODE_INVALID    0xFFFFFFFFU

/** AON_FLAG[4] policy used when writing a hardware mode. */
typedef enum {
    HAL_AON_FLAG_CLOCK_SWITCH_TO_CPM = 0,
    HAL_AON_FLAG_CLOCK_KEEP_CURRENT,
} hal_aon_flag_clock_policy_t;

/** Values carried in HAL_AON_PM_HANDSHAKE_CONTROL (AON_SWC7). */
#define HAL_AON_PM_HANDSHAKE_CTX_SAVE  0x20U
#define HAL_AON_PM_HANDSHAKE_RESUME    0xFFU

/** Number of AON software-control registers available to the PM protocol. */
#define HAL_AON_SOFTWARE_CONTROL_COUNT 8U

/** Fixed roles of the AON software-control registers used by PM. */
#define HAL_AON_RESUME_ENTRY_LIGHT_PD  0U
#define HAL_AON_RESUME_ENTRY_RETENTION 1U
#define HAL_AON_CONTEXT_RESTORE_ENTRY  2U
#define HAL_AON_CLOCK_HANDSHAKE_CONTROL 4U
#define HAL_AON_PM_HANDSHAKE_CONTROL   7U

/** Values carried in HAL_AON_CLOCK_HANDSHAKE_CONTROL (AON_SWC4). */
#define HAL_AON_CLOCK_RESULT_NONE    0x00000000U
#define HAL_AON_CLOCK_RESULT_READY   0x434C4B52U /* 'CLKR' */
#define HAL_AON_CLOCK_RESULT_DONE    0x434C4B44U /* 'CLKD' */
#define HAL_AON_CLOCK_RESULT_ERROR   0x434C4B45U /* 'CLKE' */

/**
 * @brief Initialize AON HAL state.
 * @return IM_OK on success.
 */
error_code_t hal_aon_init(void);

/**
 * @brief Deinitialize AON HAL state.
 * @return IM_OK on success.
 */
error_code_t hal_aon_deinit(void);

/**
 * @brief Set LPCLK and RTCLK sources with one ROSCC transaction.
 *
 * On V0 this function never writes ROSCC. It parks in WFI and waits for the
 * V1-to-V0 CCU host-notify doorbell. On V1 it verifies V0 is in WFI, performs
 * the ROSCC switch, publishes DONE or ERROR in SWC4, and then writes
 * a non-zero value to FROM_HOST. If V0 is already asleep without a READY
 * handshake, V1 may instead switch directly without publishing a result.
 * The caller must ensure V0 remains asleep for that entire direct switch;
 * sampling CCSR.SLEEP alone does not prevent a timer or interrupt wakeup.
 *
 * @note The V0 caller must ensure only the CCU host-notify and systick timer
 *       IRQs can wake V0 during the switch. This HAL intentionally does not
 *       modify unrelated PLIC enable bits.
 *
 * @param lpclk_source LP clock source.
 * @param rtclk_source RTC clock source.
 * @return IM_OK on success, IM_ERR_INVALID_PARAM for an invalid source,
 *         IM_ERR_NOT_READY before initialization, or IM_ERR_IO when either
 *         source does not latch.
 */
error_code_t hal_aon_set_lp_rtclk_sources(aon_lpclk_source_t lpclk_source,
                                          aon_rtclk_source_t rtclk_source);

/**
 * @brief Enter light-sleep request state.
 * @return IM_OK on success.
 */
error_code_t hal_aon_enter_light_sleep(void);

/**
 * @brief Exit light-sleep request state.
 * @return IM_OK on success.
 */
error_code_t hal_aon_exit_light_sleep(void);

/**
 * @brief Request HP/LP isolation.
 * @return IM_OK on success.
 */
error_code_t hal_aon_enable_hp_lp_isolation(void);

/**
 * @brief Release HP/LP isolation.
 * @return IM_OK on success.
 */
error_code_t hal_aon_disable_hp_lp_isolation(void);

/**
 * @brief Assert HP-domain reset.
 * @return IM_OK on success.
 */
error_code_t hal_aon_assert_hp_reset(void);

/**
 * @brief Deassert HP-domain reset.
 * @return IM_OK on success.
 */
error_code_t hal_aon_deassert_hp_reset(void);

/**
 * @brief Request HP power down.
 * @return IM_OK on success.
 */
error_code_t hal_aon_request_hp_power_down(void);

/**
 * @brief Release HP power down.
 * @return IM_OK on success.
 */
error_code_t hal_aon_clear_hp_power_down(void);

/**
 * @brief Check whether HP-domain power-down has been requested.
 * @return true when the AON HP power-down request is active.
 */
bool hal_aon_is_hp_power_down_requested(void);

/**
 * @brief Enter AON retention mode.
 * @return IM_OK on success.
 */
error_code_t hal_aon_enter_retention(void);

/**
 * @brief Exit AON retention mode.
 * @return IM_OK on success.
 */
error_code_t hal_aon_exit_retention(void);

/**
 * @brief Enable hibernate memory retention.
 * @return IM_OK on success.
 */
error_code_t hal_aon_enable_hibernate_memory_retention(void);

/**
 * @brief Disable hibernate memory retention.
 * @return IM_OK on success.
 */
error_code_t hal_aon_disable_hibernate_memory_retention(void);

/**
 * @brief Unmask hibernate entry.
 * @return IM_OK on success.
 */
error_code_t hal_aon_unmask_hibernate(void);

/**
 * @brief Mask hibernate entry.
 * @return IM_OK on success.
 */
error_code_t hal_aon_mask_hibernate(void);

/**
 * @brief Write an AON software-control resume entry.
 * @param index SWC index in range 0..7.
 * @param entry Resume entry address.
 * @return IM_OK on success, IM_ERR_INVALID_PARAM for an invalid index.
 * @note BootROM selects SWC0 for LIGHT_PD and SWC1 for RETENTION. SWC2 holds
 *       the final V1 context-restore entry. SWC7 is reserved for the PM
 *       cross-core handshake; do not use those registers interchangeably.
 */
error_code_t hal_aon_set_resume_entry(uint32_t index, uint32_t entry);

/**
 * @brief Read an AON software-control register.
 * @param index SWC index in range 0..7.
 * @param value_out Destination for the register value. Must not be NULL.
 * @return IM_OK on success or IM_ERR_INVALID_PARAM for an invalid argument.
 * @note SWC registers form the retained cross-core PM mailbox. This API is
 *       intentionally available before hal_aon_init() in early-resume code.
 */
error_code_t hal_aon_get_software_control(uint32_t index,
                                          uint32_t *value_out);

/**
 * @brief Write an AON software-control register.
 * @param index SWC index in range 0..7.
 * @param value Value to write.
 * @return IM_OK on success or IM_ERR_INVALID_PARAM for an invalid index.
 * @note This operation is valid from the retained resume path before normal
 *       driver initialization has completed.
 */
error_code_t hal_aon_set_software_control(uint32_t index, uint32_t value);

/**
 * @brief Read the AON mode flag.
 * @return Current AON flag value.
 */
uint32_t hal_aon_get_flag(void);

/**
 * @brief Write a raw, valid AON_FLAG value.
 * @param value Mode 0..6 plus optional bit-4 clock policy.
 * @return IM_OK or IM_ERR_INVALID_PARAM for an unsupported mode or when
 *         reserved bits are set.
 */
error_code_t hal_aon_set_flag(uint32_t value);

/**
 * @brief Extract the hardware mode field from a raw AON_FLAG value.
 *
 * This function only extracts bits 3:0. Call hal_aon_flag_is_mode() when a
 * value must first be verified as a valid hardware mode rather than a
 * software handshake sentinel.
 *
 * @param flag Raw AON_FLAG value.
 * @return AON_FLAG[3:0].
 */
uint32_t hal_aon_get_flag_mode(uint32_t flag);

/**
 * @brief Check whether a raw AON_FLAG value encodes a hardware mode.
 *
 * Reserved bits are rejected, while bit 4 is accepted for either clock
 * policy. Software handshake values such as CTX_SAVE and RESUME therefore do
 * not match any hardware mode.
 *
 * @param flag Raw AON_FLAG value.
 * @param mode Hardware mode value in the range ACTIVE..LIGHT_NOR.
 * @return true when @p flag is a valid encoding of @p mode.
 */
bool hal_aon_flag_is_mode(uint32_t flag, uint32_t mode);

/**
 * @brief Write a hardware mode and its V0/RTC clock policy.
 *
 * This helper writes only the defined AON_FLAG bits. Software handshake
 * values belong in HAL_AON_PM_HANDSHAKE_CONTROL (AON_SWC7), never in
 * AON_FLAG.
 *
 * @param mode Hardware mode value in the range ACTIVE..LIGHT_NOR.
 * @param clock_policy V0/RTC clock handling performed by BootROM/AON.
 * @return IM_OK or IM_ERR_INVALID_PARAM for an invalid mode.
 */
error_code_t hal_aon_set_mode(uint32_t mode,
                              hal_aon_flag_clock_policy_t clock_policy);

/**
 * @brief Write the AON MEMCL register.
 * @param value Register value.
 */
void hal_aon_set_memcl(uint32_t value);

/**
 * @brief Read the AON MEMCL register.
 * @return Register value.
 */
uint32_t hal_aon_get_memcl(void);

#ifdef __cplusplus
}
#endif

#endif /* HAL_AON_H */
