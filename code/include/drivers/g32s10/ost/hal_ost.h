/**
 * @file hal_ost.h
 * @brief HAL APIs for G32S10 OST control.
 */
#ifndef HAL_OST_H
#define HAL_OST_H

#include <stdbool.h>

#include "im_config.h"
#include "im_error.h"
#include "ll_ost.h"

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief Check whether an OST instance pointer is supported.
 * @param INSTANCE OST register block pointer.
 */
#define IS_OST_ALL_INSTANCE(INSTANCE)       ll_ost_is_instance(INSTANCE)

/** @brief Number of OST instances exposed by this HAL. */
#define HAL_OST_INSTANCE_COUNT              (1U)
/** @brief Maximum OST counter value. */
#define HAL_OST_COUNTER_MAX                 OST_COUNTER_MAX
/** @brief Minimum FULL compare value accepted by this HAL. */
#define HAL_OST_FULL_VALUE_MIN              (1U)
/** @brief Maximum FULL compare value accepted by this HAL. */
#define HAL_OST_FULL_VALUE_MAX              OST_FULL_VALUE_MAX
/** @brief Maximum raw OST prescaler encoding accepted by this HAL. */
#define HAL_OST_PRESCALER_MAX               OST_PRESCALER_MAX
/** @brief Bitmask selecting the OST FULL interrupt/event source. */
#define HAL_OST_INTERRUPT_MASK              OST_FLAG_FULL
/** @brief Default FULL compare value used by hal_ost_config_default(). */
#define HAL_OST_DEFAULT_FULL_VALUE          HAL_OST_FULL_VALUE_MIN
/** @brief Default counter preload value used by hal_ost_config_default(). */
#define HAL_OST_DEFAULT_COUNT_VALUE         (0U)
/** @brief Default OST clock source used by hal_ost_config_default(). */
#define HAL_OST_DEFAULT_CLOCK_SOURCE        ((uint8_t)OST_CONTROL_EXT_EN)
/** @brief Default OST prescaler used by hal_ost_config_default(). */
#define HAL_OST_DEFAULT_PRESCALER           ((uint8_t)OST_PRESCALER_DIV_1)
/** @brief Default OST shutdown mode used by hal_ost_config_default(). */
#define HAL_OST_DEFAULT_SHUTDOWN_MODE       ((uint8_t)OST_SHUTDOWN_SLOW_DOWN)
/** @brief Default OST count mode used by hal_ost_config_default(). */
#define HAL_OST_DEFAULT_COUNT_MODE          ((uint8_t)OST_COUNT_MODE_COUNT_TO_PERIOD)

/** @brief Default switch for optional OST debug helper APIs. */
#ifndef CONFIG_OST_ENABLE_DEBUG_HELPERS
#define CONFIG_OST_ENABLE_DEBUG_HELPERS     (0U)
#endif

/**
 * @brief HAL runtime state.
 */
typedef enum {
    HAL_OST_STATE_RESET = 0,   /**< OST HAL handle is not initialized. */
    HAL_OST_STATE_READY,       /**< OST HAL handle is initialized and idle. */
    HAL_OST_STATE_BUSY,        /**< OST counter is running. */
} hal_ost_state_t;

/**
 * @brief OST clock source selector.
 */
typedef enum {
    HAL_OST_CLOCK_SOURCE_HCLK = OST_CONTROL_HCLK_EN, /**< Select HCLK input. */
    HAL_OST_CLOCK_SOURCE_RTC = OST_CONTROL_RTC_EN,   /**< Select RTC input. */
    HAL_OST_CLOCK_SOURCE_EXT = OST_CONTROL_EXT_EN,   /**< Select external clock input. */
} hal_ost_clock_source_t;

/**
 * @brief Raw OST prescaler field encodings.
 */
typedef enum {
    HAL_OST_PRESCALER_1 = OST_PRESCALER_DIV_1,       /**< Divide OST clock by 1. */
    HAL_OST_PRESCALER_4 = OST_PRESCALER_DIV_4,       /**< Divide OST clock by 4. */
    HAL_OST_PRESCALER_16 = OST_PRESCALER_DIV_16,     /**< Divide OST clock by 16. */
    HAL_OST_PRESCALER_64 = OST_PRESCALER_DIV_64,     /**< Divide OST clock by 64. */
    HAL_OST_PRESCALER_256 = OST_PRESCALER_DIV_256,   /**< Divide OST clock by 256. */
    HAL_OST_PRESCALER_1024 = OST_PRESCALER_DIV_1024, /**< Divide OST clock by 1024. */
} hal_ost_prescaler_t;

/**
 * @brief OST shutdown mode selector.
 */
typedef enum {
    HAL_OST_SHUTDOWN_SLOW_DOWN = OST_SHUTDOWN_SLOW_DOWN, /**< Slow shutdown mode. */
    HAL_OST_SHUTDOWN_FAST_DOWN = OST_SHUTDOWN_FAST_DOWN, /**< Fast shutdown mode. */
} hal_ost_shutdown_mode_t;

/**
 * @brief OST count mode selector.
 */
typedef enum {
    HAL_OST_COUNT_MODE_COUNT_TO_PERIOD = OST_COUNT_MODE_COUNT_TO_PERIOD, /**< Count to FULL period value. */
    HAL_OST_COUNT_MODE_COUNT_TO_MAX = OST_COUNT_MODE_COUNT_TO_MAX,       /**< Count to 0xFFFFFFFF. */
} hal_ost_count_mode_t;

/**
 * @brief OST configuration payload.
 */
typedef struct {
    /** FULL compare value. Valid for COUNT_TO_PERIOD; ignored in COUNT_TO_MAX. */
    uint32_t full_value;
    /** Initial/current counter value. In COUNT_TO_PERIOD mode it must be <= full_value. */
    uint32_t count_value;
    /** Clock source selector, use hal_ost_clock_source_t values. */
    uint8_t clock_source;
    /** Raw prescaler encoding, use hal_ost_prescaler_t values. */
    uint8_t prescaler;
    /** Shutdown mode selector, use hal_ost_shutdown_mode_t values. */
    uint8_t shutdown_mode;
    /** Count mode selector, use hal_ost_count_mode_t values. */
    uint8_t count_mode;
} hal_ost_config_t;

/** @brief Forward declaration for the OST HAL handle. */
typedef struct hal_ost_handle hal_ost_handle_t;

/**
 * @brief OST event callback type.
 * @param host OST HAL handle passed by the IRQ handler.
 * @param event_mask Pending event bitmask, currently HAL_OST_INTERRUPT_MASK.
 * @note Callback functions may run in OST IRQ context. They must not block,
 *       sleep, wait on locks, or perform heavy logging.
 */
typedef void (*hal_ost_callback_t)(hal_ost_handle_t *host, uint32_t event_mask);

/**
 * @brief OST HAL handle.
 */
struct hal_ost_handle {
    /** OST register block base pointer, normally OST. */
    ost_regs_t *instance;
    /** Current module-level HAL runtime state. */
    hal_ost_state_t state;
    /** Latest successful configuration payload. */
    hal_ost_config_t init;
    /** True after hal_ost_config() has programmed a complete hardware configuration. */
    bool configured;
    /** Caller-owned context pointer. The HAL stores but does not interpret it. */
    void *user_data;
    /** FULL compare event callback. */
    hal_ost_callback_t full_callback;
};

/**
 * @brief Fill OST configuration with SDK default values.
 * @param config OST configuration payload to fill.
 * @return IM_OK on success, otherwise an error code.
 */
error_code_t hal_ost_config_default(hal_ost_config_t *config);

/**
 * @brief Initialize an OST HAL handle with default values and bind the OST instance.
 * @param host OST HAL handle to initialize.
 * @param instance OST register block base pointer, normally OST.
 * @return IM_OK on success, otherwise an error code.
 * @note This API only prepares the software handle. Call hal_ost_init() to
 *       program hardware registers.
 */
error_code_t hal_ost_handle_init(hal_ost_handle_t *host,
                                 ost_regs_t *instance);

/**
 * @brief Initialize the OST peripheral and reset HAL runtime state.
 * @param host OST HAL handle.
 * @return IM_OK on success, otherwise an error code.
 */
error_code_t hal_ost_init(hal_ost_handle_t *host);

/**
 * @brief Deinitialize the OST HAL handle and disable HAL-managed interrupts.
 * @param host OST HAL handle.
 * @return IM_OK on success, otherwise an error code.
 */
error_code_t hal_ost_deinit(hal_ost_handle_t *host);

/**
 * @brief Configure OST period, counter preload, clock source, prescaler, and count mode.
 * @param host OST HAL handle.
 * @param config OST configuration payload. full_value is only meaningful in
 *        COUNT_TO_PERIOD mode. In that mode, count_value must be <= full_value.
 * @return IM_OK on success, otherwise an error code.
 */
error_code_t hal_ost_config(hal_ost_handle_t *host,
                            const hal_ost_config_t *config);

/**
 * @brief Start OST counting with FULL interrupt masked.
 * @param host OST HAL handle.
 * @note The HAL reloads the counter from hal_ost_config_t::count_value before
 *       enabling the counter.
 * @return IM_OK on success, otherwise an error code.
 */
error_code_t hal_ost_start(hal_ost_handle_t *host);

/**
 * @brief Start OST counting with FULL interrupt unmasked.
 * @param host OST HAL handle.
 * @note The HAL reloads the counter from hal_ost_config_t::count_value before
 *       enabling the counter.
 * @return IM_OK on success, otherwise an error code.
 */
error_code_t hal_ost_start_it(hal_ost_handle_t *host);

/**
 * @brief Stop OST counting and mask FULL interrupt delivery.
 * @param host OST HAL handle.
 * @note This leaves interrupt status latched until the caller clears it.
 * @return IM_OK on success, otherwise an error code.
 */
error_code_t hal_ost_stop(hal_ost_handle_t *host);

/**
 * @brief Read OST FULL compare value.
 * @param host OST HAL handle.
 * @param full_value_out Output FULL compare value.
 * @return IM_OK on success, otherwise an error code.
 */
error_code_t hal_ost_full_value_get(const hal_ost_handle_t *host,
                                    uint32_t *full_value_out);

/**
 * @brief Read OST current counter value.
 * @param host OST HAL handle.
 * @param count_out Output counter value.
 * @return IM_OK on success, otherwise an error code.
 */
error_code_t hal_ost_count_get(const hal_ost_handle_t *host,
                               uint32_t *count_out);

/**
 * @brief Read OST counter enable status.
 * @param host OST HAL handle.
 * @param status_out Output status mask.
 * @note This hardware status query is allowed when the HAL state is RESET.
 * @return IM_OK on success, otherwise an error code.
 */
error_code_t hal_ost_counter_status_get(const hal_ost_handle_t *host,
                                        uint32_t *status_out);

/**
 * @brief Read OST clock gate status.
 * @param host OST HAL handle.
 * @param status_out Output status mask.
 * @note This hardware status query is allowed when the HAL state is RESET.
 * @return IM_OK on success, otherwise an error code.
 */
error_code_t hal_ost_clock_status_get(const hal_ost_handle_t *host,
                                      uint32_t *status_out);

/**
 * @brief Read OST FULL interrupt status.
 * @param host OST HAL handle.
 * @param status_out Output status mask.
 * @note This hardware status query is allowed when the HAL state is RESET.
 * @return IM_OK on success, otherwise an error code.
 */
error_code_t hal_ost_interrupt_status_get(const hal_ost_handle_t *host,
                                          uint32_t *status_out);

/**
 * @brief Clear OST FULL interrupt status.
 * @param host OST HAL handle.
 * @return IM_OK on success, otherwise an error code.
 */
error_code_t hal_ost_interrupt_status_clear(hal_ost_handle_t *host);

/**
 * @brief Register or unregister OST FULL callback.
 * @param host OST HAL handle.
 * @param callback FULL callback. Pass NULL to restore the default callback.
 * @param user_data Caller-owned context pointer stored in the HAL handle.
 * @note Call this API after hal_ost_init().
 * @return IM_OK on success, otherwise an error code.
 */
error_code_t hal_ost_callback_register(hal_ost_handle_t *host,
                                       hal_ost_callback_t callback,
                                       void *user_data);

/**
 * @brief Service one OST interrupt source group.
 * @param host OST HAL handle.
 * @note This entry is intended for use by the SoC interrupt domain.
 */
void hal_ost_irq_handler(hal_ost_handle_t *host);

/**
 * @brief Trigger OST module software reset.
 * @param host OST HAL handle.
 * @note This uses the shared TCU software reset register and affects the
 *       shared TCU/WDT/OST reset domain.
 * @return IM_OK on success, otherwise an error code.
 */
error_code_t hal_ost_soft_reset(hal_ost_handle_t *host);

/**
 * @brief Read OST software reset done status.
 * @param host OST HAL handle.
 * @param status_out Output software reset status.
 * @note This status is sourced from the shared TCU/WDT/OST reset domain.
 * @return IM_OK on success, otherwise an error code.
 */
error_code_t hal_ost_soft_reset_status_get(const hal_ost_handle_t *host,
                                           uint32_t *status_out);

/**
 * @brief Clear OST software reset done status.
 * @param host OST HAL handle.
 * @note This clears the shared TCU/WDT/OST reset domain status bit.
 * @return IM_OK on success, otherwise an error code.
 */
error_code_t hal_ost_soft_reset_status_clear(hal_ost_handle_t *host);

/**
 * @brief Dump all readable named OST registers with INFO log level.
 * @param host OST HAL handle.
 * @return IM_OK on success, otherwise an error code.
 */
error_code_t hal_ost_regs_dump(const hal_ost_handle_t *host);

/**
 * @brief Read the current OST HAL module-level runtime state.
 * @param host OST HAL handle.
 * @param state_out Output current module-level state.
 * @return IM_OK on success, otherwise an error code.
 */
error_code_t hal_ost_state_get(const hal_ost_handle_t *host,
                               hal_ost_state_t *state_out);

#ifdef __cplusplus
}
#endif

#endif /* HAL_OST_H */
