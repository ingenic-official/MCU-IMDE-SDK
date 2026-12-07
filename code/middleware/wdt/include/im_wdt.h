/**
 * @file im_wdt.h
 * @brief WDT control middleware APIs for G32S10 devices.
 *
 * This middleware owns one WDT HAL handle and optionally owns the HP_WDT IRQ
 * registration. Applications configure and control the WDT only through this
 * interface; they do not access HAL, LL, or WDT registers directly.
 */
#ifndef IM_WDT_H
#define IM_WDT_H

#include <stdbool.h>
#include <stdint.h>

#include "im_error.h"

#ifdef __cplusplus
extern "C" {
#endif

/** @brief WDT instance selected by the application. */
typedef enum {
    IM_WDT_INSTANCE_HP = 0,
    IM_WDT_INSTANCE_LP,
} im_wdt_instance_t;

/** @brief Action taken when the WDT counter reaches FULL. */
typedef enum {
    IM_WDT_RESET_DIRECT = 0,
    IM_WDT_RESET_IRQ,
} im_wdt_reset_mode_t;

/** @brief WDT clock prescaler. */
typedef enum {
    IM_WDT_PRESCALER_1 = 0,
    IM_WDT_PRESCALER_4,
    IM_WDT_PRESCALER_16,
    IM_WDT_PRESCALER_64,
    IM_WDT_PRESCALER_256,
    IM_WDT_PRESCALER_1024,
} im_wdt_prescaler_t;

/**
 * @brief Application callback invoked for an HP_WDT FULL interrupt.
 * @param user_data Application context supplied in im_wdt_config_t.
 * @note The callback runs in interrupt context and must not block, wait on a
 *       mutex, or call im_wdt_init(), im_wdt_start(), im_wdt_feed(), im_wdt_stop(), or
 *       im_wdt_restart(). After this callback returns, the middleware
 *       acknowledges FULL and the hardware resets the chip.
 */
typedef void (*im_wdt_timeout_callback_t)(void *user_data);

/**
 * @brief WDT configuration supplied by the application.
 * @note irq_id, irq_name, timeout_callback, and user_data apply only to
 *       HP_WDT interrupt-then-reset mode.
 */
typedef struct {
    im_wdt_instance_t instance;
    /**
     * @brief Requested timeout in milliseconds.
     * @note Hardware-specific timing constraints are validated by the HAL
     *       layer. im_wdt_init() returns an error when the requested value
     *       cannot be represented by the selected watchdog hardware.
     */
    uint32_t timeout_ms;
    im_wdt_prescaler_t prescaler;
    bool auto_prescaler;
    im_wdt_reset_mode_t reset_mode;
    uint32_t irq_id;
    const char *irq_name;
    im_wdt_timeout_callback_t timeout_callback;
    void *user_data;
} im_wdt_config_t;

/**
 * @brief Fill one WDT configuration with SDK defaults.
 * @param config Application-owned configuration to fill.
 * @return IM_OK on success, or IM_ERR_INVALID_PARAM when config is NULL.
 * @note This API does not configure hardware.
 */
error_code_t im_wdt_config_default(im_wdt_config_t *config);

/**
 * @brief Initialize and configure the selected WDT instance.
 * @param config Complete application configuration; must not be NULL.
 * @return IM_OK on success, IM_ERR_INVALID_PARAM when config is NULL or has
 *         invalid middleware-level fields, otherwise an error code.
 * @note This API does not start WDT counting. Call im_wdt_start() after a
 *       successful initialization.
 * @note A running WDT is not reconfigured; this API returns IM_ERR_BUSY.
 * @note IRQ mode requires HP_WDT and a valid PLIC IRQ ID.
 * @note The WDT clock is read from the CPM RTCLK source internally. Timeout
 *       and prescaler hardware constraints are checked by the HAL layer and
 *       reported through the returned error code.
 */
error_code_t im_wdt_init(const im_wdt_config_t *config);

/**
 * @brief Start the WDT using the most recently successful configuration.
 * @return IM_OK on success, IM_ERR_NOT_READY before successful initialization,
 *         IM_ERR_BUSY when WDT is already running or a restart is pending,
 *         or a HAL/IRQ error.
 * @note This API always clears COUNT and begins a new watchdog interval.
 * @note In IRQ mode, this API registers and enables the PLIC IRQ before
 *       starting the HP_WDT interrupt mode.
 */
error_code_t im_wdt_start(void);

/**
 * @brief Clear the current WDT counter.
 * @return IM_OK on success, IM_ERR_NOT_READY before WDT has started,
 *         IM_ERR_BUSY while a restart is pending, or a HAL error.
 */
error_code_t im_wdt_feed(void);

/**
 * @brief Stop WDT counting and release any Middleware-owned IRQ resource.
 * @return IM_OK on success, otherwise an error code.
 * @note This does not reset the WDT peripheral or clear the saved configuration.
 */
error_code_t im_wdt_stop(void);

/**
 * @brief Request a chip reset using the currently selected WDT instance.
 * @return IM_OK after the shortest legal DIRECT WDT configuration has started,
 *         IM_ERR_NOT_READY before successful initialization, IM_ERR_BUSY when
 *         a restart is already pending, otherwise a HAL error.
 * @note This is not an immediate reset command. After success the middleware
 *       rejects feed, stop, and init requests until the chip resets.
 */
error_code_t im_wdt_restart(void);

#ifdef __cplusplus
}
#endif

#endif /* IM_WDT_H */
