#ifndef IM_IRQ_OWNER_H
#define IM_IRQ_OWNER_H

#include <stdint.h>

#include "im_error.h"
#include "im_irq_port.h"

#ifdef __cplusplus
extern "C" {
#endif

/** Owner mask values for one normal PLIC IRQ. */
typedef enum {
    IM_IRQ_OWNER_CORE_NONE = 0U,
    IM_IRQ_OWNER_CORE_V0 = (1U << 0),
    IM_IRQ_OWNER_CORE_V1 = (1U << 1),
    IM_IRQ_OWNER_CORE_BOTH = IM_IRQ_OWNER_CORE_V0 | IM_IRQ_OWNER_CORE_V1,
} im_irq_owner_core_t;

/**
 * @brief Initialize the V1 IRQ owner table.
 * @return IM_OK on success, otherwise an IPC handler registration error.
 * @note Clears every owner entry.
 */
error_code_t im_irq_owner_init(void);

/**
 * @brief Set one core owner bit and return the resulting mask.
 * @param irq_id Normal PLIC IRQ number from the IRQ_xxx enum.
 * @param core IM_IRQ_OWNER_CORE_V0 or IM_IRQ_OWNER_CORE_V1.
 * @param enabled_mask_out Updated owner mask.
 * @return IM_OK on success, IM_ERR_NOT_READY if im_irq_owner_init() has not
 *         run, otherwise an error code.
 * @note This function only updates the requested bit and returns the final
 *       table value. The caller evaluates synchronization and conflict state.
 *       Repeating the call for the same core does not change table state.
 *       Non-blocking, reentrant, and callable from interrupt context; local
 *       interrupt masking protects table access.
 */
error_code_t im_irq_owner_acquire(uint32_t irq_id,
                                  im_irq_owner_core_t core,
                                  uint32_t *enabled_mask_out);

/**
 * @brief Clear one core owner bit for a normal PLIC IRQ.
 * @param irq_id Normal PLIC IRQ number from the IRQ_xxx enum.
 * @param core IM_IRQ_OWNER_CORE_V0 or IM_IRQ_OWNER_CORE_V1.
 * @param enabled_mask_out Updated owner mask.
 * @return IM_OK on success, IM_ERR_NOT_READY if im_irq_owner_init() has not
 *         run, otherwise an error code.
 * @note Repeating the call for the same core does not change table state.
 *       Non-blocking, reentrant, and callable from interrupt context; local
 *       interrupt masking protects table access.
 */
error_code_t im_irq_owner_release(uint32_t irq_id,
                                  im_irq_owner_core_t core,
                                  uint32_t *enabled_mask_out);

/**
 * @brief Get the current owner mask for a normal PLIC IRQ.
 * @param irq_id Normal PLIC IRQ number from the IRQ_xxx enum.
 * @param enabled_mask_out Current owner mask.
 * @return IM_OK on success, IM_ERR_NOT_READY if im_irq_owner_init() has not
 *         run, otherwise an error code.
 * @note Non-blocking, reentrant, and callable from interrupt context; local
 *       interrupt masking protects table access.
 */
error_code_t im_irq_owner_get_enabled_mask(uint32_t irq_id, uint32_t *enabled_mask_out);

#ifdef __cplusplus
}
#endif

#endif /* IM_IRQ_OWNER_H */
