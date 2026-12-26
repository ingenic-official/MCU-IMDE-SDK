/**
 * @file hal_pm.h
 * @brief G32S10 SoC power-management HAL public contract.
 *
 * The PM middleware includes this header by its generic name. The active SoC
 * selects the implementation through the target include paths. The HAL owns
 * only AON/CPM/PSRAM hardware sequencing and must not contain application
 * policy, driver suspend ordering, or wake-source ownership.
 */
#ifndef HAL_PM_H
#define HAL_PM_H

#include <stdbool.h>
#include <stdint.h>

#include "im_error.h"

#ifdef __cplusplus
extern "C" {
#endif

/** Wake-source hint carried by the application when requesting a PM mode. */
typedef enum {
    /** No wake-source hint was supplied. */
    HAL_PM_WAKE_NONE = 0,
    /** V1 timer; valid only while the V1 timer clock remains available. */
    HAL_PM_WAKE_V1_TIMER,
    /** V0 timer in the LP domain. */
    HAL_PM_WAKE_V0_TIMER,
    /** Other interrupt generated in or routed through the LP/AON domain. */
    HAL_PM_WAKE_LP_IRQ,
    /** GPIO interrupt routed to the core responsible for wake-up. */
    HAL_PM_WAKE_GPIO,
    /** Number of wake-source values; not a valid wake source. */
    HAL_PM_WAKE_COUNT,
} hal_pm_wake_source_t;

/** PM modes shared by the middleware and the active SoC PM HAL. */
typedef enum {
    /** Normal run state; not a requestable low-power target. */
    HAL_PM_MODE_ACTIVE = 0,
    /** Stop only the V1 CPU clock. */
    HAL_PM_MODE_IDLE = 1,
    /** Stop HP clocks while retaining power. */
    HAL_PM_MODE_LIGHT_NOR = 2,
    /** Power down CPU_V1/TNPU and stop HP clocks. */
    HAL_PM_MODE_LIGHT_PD = 3,
    /** Power down HP while retaining PSRAM data and V1 context. */
    HAL_PM_MODE_RETENTION = 4,
    /** Power down HP without preserving the V1 execution context. */
    HAL_PM_MODE_DEEP_SLEEP = 5,
    /** DEEP_SLEEP plus LP clock gating. */
    HAL_PM_MODE_HIBERNATE = 6,
    /** Board/PMIC power-off target; not implemented by this HAL. */
    HAL_PM_MODE_POWER_OFF = 7,
} hal_pm_mode_t;

/**
 * @brief Mode bits returned by hal_pm_get_capabilities().
 *
 * The bit positions correspond to hal_pm_mode_t values. The middleware
 * translates these HAL capability bits into its own mode namespace. ACTIVE
 * and POWER_OFF have no supported-mode bit in the current implementation.
 */
#define HAL_PM_MODE_MASK_IDLE       (1UL << 1U)
#define HAL_PM_MODE_MASK_LIGHT_NOR  (1UL << 2U)
#define HAL_PM_MODE_MASK_LIGHT_PD   (1UL << 3U)
#define HAL_PM_MODE_MASK_RETENTION  (1UL << 4U)
#define HAL_PM_MODE_MASK_DEEP_SLEEP (1UL << 5U)
#define HAL_PM_MODE_MASK_HIBERNATE  (1UL << 6U)

/** Request parameters passed unchanged through the PM middleware. */
typedef struct {
    /** Informational wake-source selection owned and configured by the caller. */
    hal_pm_wake_source_t wake_source;
} hal_pm_request_config_t;

/** Power-mode capabilities of the current core build. */
typedef struct {
    /** OR-ed HAL_PM_MODE_MASK_* values supported by this core. */
    uint32_t supported_mode_mask;
    /** true only when a board/PMIC power-off implementation is available. */
    bool power_off_supported;
} hal_pm_capabilities_t;

/**
 * @brief Initialize the G32S10 PM HAL.
 * @return IM_OK on success or an error propagated by the AON HAL.
 */
error_code_t hal_pm_init(void);

/**
 * @brief Deinitialize the G32S10 PM HAL and invalidate saved HAL context.
 * @return IM_OK on success or an error propagated by the AON HAL.
 */
error_code_t hal_pm_deinit(void);

/**
 * @brief Query modes supported by the current core and build configuration.
 * @param capabilities_out Destination for the capability snapshot.
 * @return IM_OK on success or IM_ERR_INVALID_PARAM for a null output pointer.
 */
error_code_t hal_pm_get_capabilities(hal_pm_capabilities_t *capabilities_out);

/**
 * @brief Switch LPCLK/RTCLK between CPM and ROSC2.
 *
 * On V1 this completes the cross-core clock handshake with V0. The caller must
 * park V0 with only the CCU host-notify and systick timer IRQs enabled when
 * requesting the ROSC2 source.
 *
 * @param to_cpm true selects the CPM-derived clocks; false selects ROSC2.
 * @return IM_OK on success, otherwise a HAL/AON error.
 */
error_code_t hal_pm_set_clk_source(bool to_cpm);

/**
 * @brief Enter a supported low-power mode through the HAL dispatcher.
 *
 * @param mode Low-power mode to enter; ACTIVE, POWER_OFF, and COUNT are invalid.
 * @param cfg Optional request metadata; may be NULL.
 * @return IM_OK on success, IM_ERR_UNSUPPORTED for an unavailable mode, or a
 *         mode-specific HAL error.
 * @note Call from task context after hal_pm_init(); not reentrant. Check
 *       hal_pm_get_capabilities() before requesting a mode.
 * @note Whenever a mode requires a V0-involved LPCLK/RTCLK switch, the caller
 *       must park V0 with only its CCU host-notify and systick timer IRQs able
 *       to wake it. HAL PM and AON HAL do not mask unrelated PLIC sources or
 *       clear unrelated pending interrupts.
 * @note LIGHT_PD: on V0, V1 must publish HAL_AON_PM_HANDSHAKE_CTX_SAVE first,
 *       otherwise this returns IM_ERR_INVALID_STATE.
 * @note RETENTION/DEEP_SLEEP/HIBERNATE: V0 SRAM-only builds only.
 */
error_code_t hal_pm_enter_mode(int mode, const hal_pm_request_config_t *cfg);

/**
 * @brief Exit the current low-power mode through the HAL dispatcher.
 *
 * @param mode Mode-specific wake path being completed.
 * @param cfg Optional request metadata; may be NULL.
 * @return IM_OK on success, IM_ERR_UNSUPPORTED for an unavailable mode, or a
 *         mode-specific HAL error.
 * @note Call from task context; must pair with a successful
 *       hal_pm_enter_mode(); not reentrant.
 * @note If the exit path switches LPCLK/RTCLK back to CPM through the V0/V1
 *       handshake, the same caller-owned V0 wake-source precondition applies.
 * @note LIGHT_PD: V0 may run this as the wake companion for a V1-originated
 *       transaction; the context-free path is used when no local context was
 *       saved.
 * @note RETENTION/DEEP_SLEEP/HIBERNATE: V0 SRAM-only builds only.
 */
error_code_t hal_pm_exit_mode(int mode, const hal_pm_request_config_t *cfg);

#ifdef __cplusplus
}
#endif

#endif /* HAL_PM_H */
