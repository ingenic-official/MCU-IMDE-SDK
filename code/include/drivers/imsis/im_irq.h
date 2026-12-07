#ifndef IM_IRQ_H
#define IM_IRQ_H

#include <stdint.h>

#include "hal_plic.h"
#include "im_error.h"
#include "im_config.h"

#ifdef __cplusplus
extern "C" {
#endif

enum {
#define IRQ_NUM(name, value) name = (value),
#include "irq_table.def"
#undef IRQ_NUM
    IRQ_NUMS = IRQ_TABLE_END,
};

typedef void (*irq_handler_t)(uint32_t irq_id, void *arg);

/**
 * @brief Initialize the IRQ dispatch framework and PLIC hardware.
 * @return IM_OK on success, otherwise an error code.
 */
error_code_t sys_irq_init(void);

/**
 * @brief Register a software IRQ handler.
 * @param irq_id Software IRQ number from the IRQ_xxx enum.
 * @param handler Handler called by sys_irq_dispatch().
 * @param name Optional IRQ name retained for debug dump.
 * @param arg User argument passed to the handler.
 * @return IM_OK on success, otherwise an error code.
 * @note This registers the software handler and sets a framework default PLIC
 *       priority for mapped PLIC sources. It does not enable the PLIC source.
 *       A module may call sys_irq_set_priority() after request to override the
 *       default priority.
 */
error_code_t sys_irq_request(uint32_t irq_id,
                            irq_handler_t handler,
                            const char *name,
                            void *arg);

/**
 * @brief Release a registered software IRQ handler.
 * @param irq_id Software IRQ number from the IRQ_xxx enum.
 * @return IM_OK on success, otherwise an error code.
 * @note This clears the software handler and resets the mapped PLIC source
 *       priority to 0. It does not disable the PLIC source.
 */
error_code_t sys_irq_release(uint32_t irq_id);

/**
 * @brief Enable a PLIC interrupt source.
 * @param irq_id Software IRQ number from the IRQ_xxx enum.
 * @return IM_OK on success, otherwise an error code.
 * @note Only ordinary PLIC interrupt sources are accepted. Local interrupt
 *       delivery is controlled by im_cpu_irq_enable_*(). Registry dispatch
 *       mode requires a handler to be registered before enabling the source.
 */
error_code_t sys_irq_enable(uint32_t irq_id);

/**
 * @brief Disable a PLIC interrupt source.
 * @param irq_id Software IRQ number from the IRQ_xxx enum.
 * @return IM_OK on success, otherwise an error code.
 * @note Only ordinary PLIC interrupt sources are accepted. Local interrupt
 *       delivery is controlled by im_cpu_irq_disable_*().
 */
error_code_t sys_irq_disable(uint32_t irq_id);

/**
 * @brief Set the priority of a PLIC interrupt source.
 * @param irq_id Software IRQ number from the IRQ_xxx enum.
 * @param priority PLIC priority level.
 * @return IM_OK on success, otherwise an error code.
 * @note The IRQ must map to an interrupt source supported by the current PLIC
 *       HAL. ACC mode exposes local/virtual IRQs as PLIC sources.
 */
error_code_t sys_irq_set_priority(uint32_t irq_id, hal_plic_priority_t priority);

/**
 * @brief Enable machine timer interrupt delivery.
 * @note ACC mode enables the IRQ_V_MTIMER PLIC source. Non-ACC mode sets
 *       mie.MTIE. The caller must own mtimecmp programming and clear the timer
 *       pending condition.
 */
error_code_t im_cpu_irq_enable_mtimer(void);

/**
 * @brief Disable machine timer interrupt delivery.
 * @note ACC mode disables the IRQ_V_MTIMER PLIC source. Non-ACC mode clears
 *       mie.MTIE.
 */
error_code_t im_cpu_irq_disable_mtimer(void);

/**
 * @brief Enable machine software interrupt delivery.
 * @note ACC mode enables the IRQ_V_MSOFT PLIC source. Non-ACC mode sets
 *       mie.MSIE. The caller must own MSIP pending handling.
 */
error_code_t im_cpu_irq_enable_msoft(void);

/**
 * @brief Disable machine software interrupt delivery.
 * @note ACC mode disables the IRQ_V_MSOFT PLIC source. Non-ACC mode clears
 *       mie.MSIE.
 */
error_code_t im_cpu_irq_disable_msoft(void);

/**
 * @brief Enable machine host notification interrupt delivery.
 * @note V0 ACC mode enables the IRQ_V_HOST_NOTIFY PLIC source. V0 non-ACC mode
 *       sets mie.MFIE. V1 does not support this local IRQ and returns
 *       IM_ERR_UNSUPPORTED.
 */
error_code_t im_cpu_irq_enable_mnotify(void);

/**
 * @brief Disable machine host notification interrupt delivery.
 * @note V0 ACC mode disables the IRQ_V_HOST_NOTIFY PLIC source. V0 non-ACC
 *       mode clears mie.MFIE. V1 does not support this local IRQ and returns
 *       IM_ERR_UNSUPPORTED.
 */
error_code_t im_cpu_irq_disable_mnotify(void);

/**
 * @brief Enable machine external interrupt at CPU mie level.
 * @note This only sets mie.MEIE. PLIC source enable remains managed by
 *       sys_irq_enable().
 */
error_code_t im_cpu_irq_enable_mexternal(void);

/**
 * @brief Disable machine external interrupt at CPU mie level.
 * @note This only clears mie.MEIE.
 */
error_code_t im_cpu_irq_disable_mexternal(void);

/**
 * @brief Dump registered IRQ handlers for debug.
 * @note This function is a no-op unless CONFIG_SDK_ENABLE_DEBUG_HELPERS and
 *       CONFIG_IRQ_ENABLE_DEBUG_HELPERS are enabled.
 */
void sys_irq_dump(void);

/**
 * @brief Dispatch pending PLIC interrupts with priority nesting support.
 * @return IM_OK on success, otherwise an error code.
 * @note Called from trap/ISR context. The claimed IRQ handler runs with global
 *       interrupts re-enabled for priority-based nesting and must not block.
 *       The dispatcher disables the machine timer source while draining PLIC
 *       claims and restores its previous enable state before returning.
 */
error_code_t sys_irq_plic_dispatch(void);

/**
 * @brief Dispatch one software IRQ to its registered handler.
 * @param irq_id Software IRQ number from the IRQ_xxx enum.
 * @return IM_OK on success, otherwise an error code.
 * @note Called from trap/ISR context. The registered handler must not block.
 */
error_code_t sys_irq_dispatch(uint32_t irq_id);

#ifdef __cplusplus
}
#endif

#endif /* IM_IRQ_H */
