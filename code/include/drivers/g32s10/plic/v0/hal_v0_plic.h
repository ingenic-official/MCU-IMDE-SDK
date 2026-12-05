/**
 * @file hal_v0_plic.h
 * @brief HAL APIs for platform-level interrupt controller management.
 */
#ifndef HAL_V0_PLIC_H
#define HAL_V0_PLIC_H

#include "im_config.h"
#include "im_error.h"
#include "ll_v0_plic.h"
#include "v0_plic_regs.h"

#ifdef __cplusplus
extern "C" {
#endif

/** Maximum normal PLIC source ID excluding V0 local IRQ sources. */
#define HAL_PLIC_NORMAL_IRQ_NUM  63U

/**
 * @brief Check whether a PLIC instance pointer is supported.
 * @param INSTANCE PLIC register block pointer.
 */
#define IS_PLIC_ALL_INSTANCE(INSTANCE)  ll_plic_is_instance(INSTANCE)

/** Maximum valid interrupt source ID exposed by this PLIC instance. */
#if defined(CONFIG_IRQ_ACC_MODE)
#define HAL_PLIC_IRQ_NUM  66U
#else
#define HAL_PLIC_IRQ_NUM  HAL_PLIC_NORMAL_IRQ_NUM
#endif

/**
 * @brief PLIC interrupt priority levels.
 */
typedef enum {
    HAL_PLIC_PRIORITY_0 = 0,
    HAL_PLIC_PRIORITY_1 = 1,
    HAL_PLIC_PRIORITY_2 = 2,
    HAL_PLIC_PRIORITY_3 = 3,
    HAL_PLIC_PRIORITY_4 = 4,
    HAL_PLIC_PRIORITY_5 = 5,
    HAL_PLIC_PRIORITY_6 = 6,
    HAL_PLIC_PRIORITY_7 = 7,
} hal_plic_priority_t;

/**
 * @brief Check whether a source ID is a normal PLIC source.
 * @param source_id PLIC interrupt source number.
 * @return true if @p source_id is a non-local PLIC source, otherwise false.
 */
bool hal_plic_source_id_is_normal(const uint32_t source_id);

/**
 * @brief Get the maximum valid interrupt source ID exposed by the PLIC.
 * @param plicx PLIC register instance pointer.
 * @param max_irq_out Pointer to store the maximum valid source ID converted
 *        from the hardware count field.
 * @return IM_OK on success, IM_ERR_INVALID_PARAM if @p plicx is not a valid
 *         PLIC instance or @p max_irq_out is NULL, or IM_ERR_NOT_READY if the
 *         hardware count field is invalid.
 */
error_code_t hal_plic_get_max_irq(const plic_regs_t *plicx,
                                  uint32_t *max_irq_out);

/**
 * @brief Get the maximum supported priority level.
 * @param plicx PLIC register instance pointer.
 * @param max_priority_out Pointer to store the maximum valid priority value
 *        converted from the hardware count field.
 * @return IM_OK on success, IM_ERR_INVALID_PARAM if @p plicx is not a valid
 *         PLIC instance or @p max_priority_out is NULL, or IM_ERR_NOT_READY
 *         if the hardware count field is invalid.
 */
error_code_t hal_plic_get_max_priority(const plic_regs_t *plicx,
                                       uint32_t *max_priority_out);

/**
 * @brief Get priority level of a specified interrupt.
 * @param plicx PLIC register instance pointer.
 * @param source_id PLIC interrupt source number.
 * @param priority_out Pointer to store the returned priority.
 * @return IM_OK on success, or IM_ERR_INVALID_PARAM if @p plicx is not a
 *         valid PLIC instance, @p source_id is invalid or @p priority_out is
 *         NULL.
 */
error_code_t hal_plic_get_irq_priority(const plic_regs_t *plicx,
                                       const uint32_t source_id,
                                       hal_plic_priority_t *priority_out);

/**
 * @brief Set priority level for a specified interrupt.
 * @param plicx PLIC register instance pointer.
 * @param source_id PLIC interrupt source number.
 * @param priority Priority level to be configured.
 * @return IM_OK on success, or IM_ERR_INVALID_PARAM if @p plicx is not a
 *         valid PLIC instance, @p source_id or @p priority is invalid.
 */
error_code_t hal_plic_set_irq_priority(plic_regs_t *plicx,
                                       const uint32_t source_id,
                                       const hal_plic_priority_t priority);

/**
 * @brief Check if specified interrupt is in pending state.
 * @param plicx PLIC register instance pointer.
 * @param source_id PLIC interrupt source number.
 * @param is_pending_out Pointer to store pending status.
 * @return IM_OK on success, or IM_ERR_INVALID_PARAM if @p plicx is not a
 *         valid PLIC instance, @p source_id is invalid or @p is_pending_out
 *         is NULL.
 */
error_code_t hal_plic_is_irq_pending(const plic_regs_t *plicx,
                                     const uint32_t source_id,
                                     bool *is_pending_out);

/**
 * @brief Check if specified interrupt is enabled.
 * @param plicx PLIC register instance pointer.
 * @param source_id PLIC interrupt source number.
 * @param is_enabled_out Pointer to store enable status.
 * @return IM_OK on success, or IM_ERR_INVALID_PARAM if @p plicx is not a
 *         valid PLIC instance, @p source_id is invalid or @p is_enabled_out
 *         is NULL.
 */
error_code_t hal_plic_is_irq_enabled(const plic_regs_t *plicx,
                                     const uint32_t source_id,
                                     bool *is_enabled_out);

/**
 * @brief Enable a specified interrupt source.
 * @param plicx PLIC register instance pointer.
 * @param source_id PLIC interrupt source number.
 * @return IM_OK on success, or IM_ERR_INVALID_PARAM if @p plicx is not a
 *         valid PLIC instance or @p source_id is invalid.
 */
error_code_t hal_plic_enable_irq(plic_regs_t *plicx, const uint32_t source_id);

/**
 * @brief Disable a specified interrupt source.
 * @param plicx PLIC register instance pointer.
 * @param source_id PLIC interrupt source number.
 * @return IM_OK on success, or IM_ERR_INVALID_PARAM if @p plicx is not a
 *         valid PLIC instance or @p source_id is invalid.
 */
error_code_t hal_plic_disable_irq(plic_regs_t *plicx, const uint32_t source_id);

/**
 * @brief Disable all PLIC interrupt sources.
 * @param plicx PLIC register instance pointer.
 * @return IM_OK on success, or IM_ERR_INVALID_PARAM if @p plicx is not a
 *         valid PLIC instance.
 */
error_code_t hal_plic_disable_all_irq(plic_regs_t *plicx);

/**
 * @brief Set global PLIC interrupt priority threshold.
 * @note Only interrupts with priority higher than threshold can trigger.
 * @param plicx PLIC register instance pointer.
 * @param threshold Priority threshold value.
 * @return IM_OK on success, or IM_ERR_INVALID_PARAM if @p plicx is not a
 *         valid PLIC instance or @p threshold is invalid.
 */
error_code_t hal_plic_set_threshold(plic_regs_t *plicx, const hal_plic_priority_t threshold);

/**
 * @brief Get current global PLIC priority threshold.
 * @param plicx PLIC register instance pointer.
 * @param threshold_out Pointer to store current threshold value.
 * @return IM_OK on success, or IM_ERR_INVALID_PARAM if @p plicx is not a
 *         valid PLIC instance or @p threshold_out is NULL.
 */
error_code_t hal_plic_get_threshold(const plic_regs_t *plicx, hal_plic_priority_t *threshold_out);

/**
 * @brief Claim the highest-priority pending interrupt.
 * @param plicx PLIC register instance pointer.
 * @param claimed_source_id_out Pointer to store claimed interrupt source
 *        number. 0 means no interrupt is claimed; 1~63 are normal PLIC
 *        sources. V0 ACC local sources 64~66 do not use claim/complete.
 * @return IM_OK on success, or IM_ERR_INVALID_PARAM if @p plicx is not a
 *         valid PLIC instance or @p claimed_source_id_out is NULL.
 */
error_code_t hal_plic_get_claim_id(plic_regs_t *plicx,
                                   uint32_t *claimed_source_id_out);

/**
 * @brief Complete processing of a claimed interrupt.
 * @param plicx PLIC register instance pointer.
 * @param source_id Normal PLIC interrupt source number 1~63 to complete.
 * @return IM_OK on success, or IM_ERR_INVALID_PARAM if @p plicx is not a
 *         valid PLIC instance or @p source_id is invalid.
 */
error_code_t hal_plic_complete(plic_regs_t *plicx, const uint32_t source_id);

/**
 * @brief Initialize PLIC to default reset state.
 * @details Disable all sources, reset priorities to 0, set threshold to 0.
 * @param plicx PLIC register instance pointer.
 * @return IM_OK on success, or IM_ERR_INVALID_PARAM if @p plicx is not a
 *         valid PLIC instance.
 */
error_code_t hal_plic_init(plic_regs_t *plicx);

/**
 * @brief Dump all PLIC internal status for debug.
 * @param plicx PLIC register instance pointer.
 * @details Print priority, pending, enable, mask status of all valid sources.
 *          If @p plicx is not a valid PLIC instance, log an error and return.
 */
void hal_plic_dump(const plic_regs_t *plicx);

#ifdef __cplusplus
}
#endif

#endif /* HAL_V0_PLIC_H */
