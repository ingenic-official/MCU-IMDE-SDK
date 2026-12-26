#ifndef IM_IRQ_PORT_H
#define IM_IRQ_PORT_H

#include <stdbool.h>
#include <stdint.h>

#include "im_config.h"
#include "hal_plic.h"
#include "im_error.h"

#if defined(CONFIG_IRQ_ACC_MODE) && defined(CONFIG_OS_BACKEND_FREERTOS)
#define IM_IRQ_DEFAULT_PRIORITY            HAL_PLIC_PRIORITY_3
#else
#define IM_IRQ_DEFAULT_PRIORITY            HAL_PLIC_PRIORITY_1
#endif

#if defined(CONFIG_IRQ_OWNER_SYNC)
/** IRQ owner-state notifications from V0 to V1. */
#define IM_IRQ_OWNER_IPC_MSG_V0_ENABLE          0x49525101U
#define IM_IRQ_OWNER_IPC_MSG_V0_DISABLE         0x49525102U
#endif

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief Initialize PLIC hardware.
 * @return IM_OK on success, otherwise an error code.
 */
error_code_t im_irq_port_init(void);

/**
 * @brief Suspend restorable PLIC configuration.
 *
 * Pending and claim state are runtime events and are not saved.
 *
 * @return IM_OK on success, otherwise an error code.
 */
error_code_t im_irq_port_suspend(void);

/**
 * @brief Resume the last suspended PLIC configuration.
 * @return IM_OK on success, otherwise an error code.
 */
error_code_t im_irq_port_resume(void);

/**
 * @brief Claim an IRQ for priority-nested dispatch.
 * @param irq_id_out Claimed software IRQ number. 0 means no pending IRQ.
 * @param threshold_out Previous PLIC threshold saved for completion.
 * @return IM_OK on success, otherwise an error code.
 */
error_code_t im_irq_port_nest_claim_irq(uint32_t *irq_id_out,
                                        hal_plic_priority_t *threshold_out);

/**
 * @brief Complete a priority-nested IRQ and restore threshold.
 * @param irq_id Claimed software IRQ number.
 * @param threshold Previous PLIC threshold.
 */
void im_irq_port_nest_complete_irq(uint32_t irq_id,
                                   hal_plic_priority_t threshold);

/**
 * @brief Enable an ordinary PLIC IRQ.
 * @param irq_id Software IRQ number from the IRQ_xxx enum.
 * @return IM_OK on success, otherwise an error code.
 */
error_code_t im_irq_port_enable_irq(uint32_t irq_id);

/**
 * @brief Disable an ordinary PLIC IRQ.
 * @param irq_id Software IRQ number from the IRQ_xxx enum.
 * @return IM_OK on success, otherwise an error code.
 */
error_code_t im_irq_port_disable_irq(uint32_t irq_id);

/**
 * @brief Set IRQ priority in the active interrupt controller.
 * @param irq_id Software IRQ number from the IRQ_xxx enum.
 * @param priority PLIC priority level.
 * @return IM_OK on success, otherwise an error code.
 */
error_code_t im_irq_port_set_irq_priority(uint32_t irq_id,
                                          hal_plic_priority_t priority);

/**
 * @brief Convert a software IRQ number to hardware source ID.
 * @param irq_id Software IRQ number from the IRQ_xxx enum.
 * @return Hardware interrupt-controller source ID.
 */
uint32_t im_irq_port_irq_to_source(uint32_t irq_id);

/**
 * @brief Check whether the active interrupt controller supports a source ID.
 * @param source_id Hardware interrupt-controller source ID.
 * @return true if the source ID is supported by the current controller.
 */
bool im_irq_port_is_source_supported(uint32_t source_id);

/**
 * @brief Check whether an IRQ maps to a normal PLIC peripheral source.
 * @param irq_id Software IRQ number from the IRQ_xxx enum.
 * @return true when @p irq_id maps to a normal shared peripheral source.
 * @note Local and virtual PLIC IRQ sources are excluded.
 */
bool im_irq_port_irq_is_normal_plic(uint32_t irq_id);

/**
 * @brief Get IRQ priority from the active interrupt controller.
 * @param irq_id Software IRQ number from the IRQ_xxx enum.
 * @param priority_out Priority output.
 * @return IM_OK on success, otherwise an error code.
 */
error_code_t im_irq_port_get_irq_priority(uint32_t irq_id,
                                          hal_plic_priority_t *priority_out);

/**
 * @brief Query whether an IRQ is enabled in the active interrupt controller.
 * @param irq_id Software IRQ number from the IRQ_xxx enum.
 * @param is_enabled_out Enabled state output.
 * @return IM_OK on success, otherwise an error code.
 */
error_code_t im_irq_port_is_irq_enabled(uint32_t irq_id,
                                        bool *is_enabled_out);

/**
 * @brief Query whether an IRQ is pending in the active interrupt controller.
 * @param irq_id Software IRQ number from the IRQ_xxx enum.
 * @param is_pending_out Pending state output.
 * @return IM_OK on success, otherwise an error code.
 */
error_code_t im_irq_port_is_irq_pending(uint32_t irq_id,
                                        bool *is_pending_out);

/**
 * @brief Enable machine timer interrupt delivery.
 * @return IM_OK on success, otherwise an error code.
 */
error_code_t im_irq_port_enable_mtimer(void);

/**
 * @brief Disable machine timer interrupt delivery.
 * @return IM_OK on success, otherwise an error code.
 */
error_code_t im_irq_port_disable_mtimer(void);

/**
 * @brief Enable machine software interrupt delivery.
 * @return IM_OK on success, otherwise an error code.
 */
error_code_t im_irq_port_enable_msoft(void);

/**
 * @brief Disable machine software interrupt delivery.
 * @return IM_OK on success, otherwise an error code.
 */
error_code_t im_irq_port_disable_msoft(void);

/**
 * @brief Enable machine notify interrupt delivery.
 * @return IM_OK on success, otherwise an error code.
 */
error_code_t im_irq_port_enable_mnotify(void);

/**
 * @brief Disable machine notify interrupt delivery.
 * @return IM_OK on success, otherwise an error code.
 */
error_code_t im_irq_port_disable_mnotify(void);

/**
 * @brief Enable machine external interrupt delivery at CPU level.
 * @return IM_OK on success, otherwise an error code.
 */
error_code_t im_irq_port_enable_mexternal(void);

/**
 * @brief Disable machine external interrupt delivery at CPU level.
 * @return IM_OK on success, otherwise an error code.
 */
error_code_t im_irq_port_disable_mexternal(void);

/**
 * @brief Enable global machine interrupts.
 */
void im_irq_port_global_enable(void);

/**
 * @brief Disable global machine interrupts.
 */
void im_irq_port_global_disable(void);

/**
 * @brief Save and disable machine timer interrupt delivery.
 * @param saved_out Previous machine timer interrupt state.
 * @return IM_OK on success, otherwise an error code.
 */
error_code_t im_irq_port_save_disable_mtimer(uintptr_t *saved_out);

/**
 * @brief Restore machine timer delivery state.
 * @param saved Previous state returned by im_irq_port_save_disable_mtimer().
 */
void im_irq_port_restore_mtimer(uintptr_t saved);

#ifdef __cplusplus
}
#endif

#endif /* IM_IRQ_PORT_H */
