/**
 * @file hal_wdt.h
 * @brief HAL APIs for G32S10 WDT control.
 */
#ifndef HAL_WDT_H
#define HAL_WDT_H

#include <stdbool.h>

#include "im_config.h"
#include "im_error.h"
#include "ll_wdt.h"

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief Check whether a WDT instance pointer is supported.
 * @param INSTANCE WDT register block pointer.
 */
#define IS_WDT_ALL_INSTANCE(INSTANCE)       ll_wdt_is_instance(INSTANCE)

/** @brief Maximum WDT FULL compare and counter value. */
#define HAL_WDT_COUNTER_MAX                 WDT_COUNTER_MAX
/** @brief Minimum FULL compare value accepted by this HAL. */
#define HAL_WDT_FULL_VALUE_MIN              (1U)
/** @brief Maximum FULL compare value accepted by this HAL. */
#define HAL_WDT_FULL_VALUE_MAX              WDT_COUNTER_MAX
/** @brief Maximum raw WDT prescaler encoding accepted by this HAL. */
#define HAL_WDT_PRESCALER_MAX               WDT_PRESCALER_MAX
/** @brief Bitmask selecting the WDT FULL interrupt/event source. */
#define HAL_WDT_INTERRUPT_MASK              WDT_FLAG_FULL
/** @brief Minimum timeout in milliseconds accepted by timeout calculation APIs. */
#define HAL_WDT_TIMEOUT_MS_MIN              (1U)
/** @brief Number of WDT instances supported by this HAL. */
#define HAL_WDT_INSTANCE_COUNT              (2U)
/** @brief Default timeout used by hal_wdt_config_default(). */
#define HAL_WDT_DEFAULT_TIMEOUT_MS          (1000U)
/** @brief Default WDT clock derived from EXTAL divided by 512. */
#define HAL_WDT_DEFAULT_CLOCK_HZ            (EXTAL_CLOCK_HZ >> 9U)

/** @brief Default switch for optional WDT debug helper APIs. */
#ifndef CONFIG_WDT_ENABLE_DEBUG_HELPERS
#define CONFIG_WDT_ENABLE_DEBUG_HELPERS     (0U)
#endif

/**
 * @brief HAL runtime state.
 */
typedef enum {
    HAL_WDT_STATE_RESET = 0,   /**< WDT HAL handle is not initialized. */
    HAL_WDT_STATE_READY,       /**< WDT HAL handle is initialized and idle. */
    HAL_WDT_STATE_BUSY,        /**< WDT counter is running. */
} hal_wdt_state_t;

/**
 * @brief WDT reset mode selector.
 */
typedef enum {
    HAL_WDT_RESET_DIRECT = WDT_RESET_DIRECT, /**< Reset immediately when COUNT reaches FULL. */
    HAL_WDT_RESET_IRQ = WDT_RESET_IRQ,       /**< Raise FULL interrupt first, then reset after clear. */
} hal_wdt_reset_mode_t;

/**
 * @brief Raw WDT prescaler field encodings.
 */
typedef enum {
    HAL_WDT_PRESCALER_1 = WDT_PRESCALER_DIV_1,       /**< Divide WDT clock by 1. */
    HAL_WDT_PRESCALER_4 = WDT_PRESCALER_DIV_4,       /**< Divide WDT clock by 4. */
    HAL_WDT_PRESCALER_16 = WDT_PRESCALER_DIV_16,     /**< Divide WDT clock by 16. */
    HAL_WDT_PRESCALER_64 = WDT_PRESCALER_DIV_64,     /**< Divide WDT clock by 64. */
    HAL_WDT_PRESCALER_256 = WDT_PRESCALER_DIV_256,   /**< Divide WDT clock by 256. */
    HAL_WDT_PRESCALER_1024 = WDT_PRESCALER_DIV_1024, /**< Divide WDT clock by 1024. */
} hal_wdt_prescaler_t;

/**
 * @brief WDT configuration payload.
 */
typedef struct {
    /** Desired WDT timeout in milliseconds, must be at least HAL_WDT_TIMEOUT_MS_MIN. */
    uint32_t timeout_ms;
    /** WDT RTC input clock frequency. */
    uint32_t clock_hz;
    /** Raw prescaler encoding, use hal_wdt_prescaler_t values. */
    uint8_t prescaler;
    /** True to select the smallest prescaler that can hold timeout_ms. */
    bool auto_prescaler;
    /** Reset mode selector, use hal_wdt_reset_mode_t values. */
    uint8_t reset_mode;
} hal_wdt_config_t;

/** @brief Forward declaration for the WDT HAL handle. */
typedef struct hal_wdt_handle hal_wdt_handle_t;

/**
 * @brief WDT timeout callback type.
 * @param hwdt WDT HAL handle passed by the IRQ handler.
 * @param event_mask Pending event bitmask, currently HAL_WDT_INTERRUPT_MASK.
 * @note Callback functions may run in WDT IRQ context. They must not block,
 *       sleep, wait on locks, or perform heavy logging. After the callback
 *       returns, HAL acknowledges FULL and hardware proceeds with reset.
 */
typedef void (*hal_wdt_callback_t)(hal_wdt_handle_t *hwdt, uint32_t event_mask);

/**
 * @brief WDT HAL handle.
 */
struct hal_wdt_handle {
    /** WDT register block base pointer, for example HP_WDT or LP_WDT. */
    wdt_regs_t *instance;
    /** Current module-level HAL runtime state. */
    hal_wdt_state_t state;
    /** Latest successful configuration payload. */
    hal_wdt_config_t init;
    /** True after hal_wdt_config() has programmed a complete hardware configuration. */
    bool configured;
    /** Caller-owned context pointer. The HAL stores but does not interpret it. */
    void *user_data;
    /** FULL timeout callback. */
    hal_wdt_callback_t timeout_callback;
    /** True after FULL is asserted and until HAL completes its IRQ acknowledgement. */
    volatile bool irq_ack_pending;
    /** True while timeout_callback is executing in WDT IRQ context. */
    volatile bool irq_callback_active;
};

/**
 * @brief Fill WDT configuration with SDK default values.
 * @param config WDT configuration payload to fill.
 * @return IM_OK on success, otherwise an error code.
 */
error_code_t hal_wdt_config_default(hal_wdt_config_t *config);

/**
 * @brief Initialize a WDT HAL handle with default values and bind a WDT instance.
 * @param hwdt WDT HAL handle to initialize.
 * @param instance WDT register block base pointer, for example HP_WDT or LP_WDT.
 * @return IM_OK on success, otherwise an error code.
 * @note This API only prepares the software handle. Call hal_wdt_init() to
 *       program hardware registers.
 */
error_code_t hal_wdt_handle_init(hal_wdt_handle_t *hwdt,
                                 wdt_regs_t *instance);

/**
 * @brief Initialize the WDT peripheral and reset HAL runtime state.
 * @param hwdt WDT HAL handle.
 * @return IM_OK on success, otherwise an error code.
 */
error_code_t hal_wdt_init(hal_wdt_handle_t *hwdt);

/**
 * @brief Deinitialize the WDT HAL handle and disable HAL-managed interrupts.
 * @param hwdt WDT HAL handle.
 * @return IM_OK on success, otherwise an error code.
 */
error_code_t hal_wdt_deinit(hal_wdt_handle_t *hwdt);

/**
 * @brief Configure WDT timeout, prescaler, and reset mode.
 * @param hwdt WDT HAL handle.
 * @param config WDT configuration payload.
 * @return IM_OK on success, otherwise an error code.
 */
error_code_t hal_wdt_config(hal_wdt_handle_t *hwdt,
                            const hal_wdt_config_t *config);

/**
 * @brief Calculate WDT FULL value from a timeout and a specified prescaler.
 * @param timeout_ms Desired timeout in milliseconds.
 * @param clock_hz WDT RTC input clock frequency.
 * @param prescaler Raw prescaler encoding, use hal_wdt_prescaler_t values.
 * @param full_value_out Output FULL compare value.
 * @return IM_OK on success, otherwise an error code.
 */
error_code_t hal_wdt_timeout_calc(uint32_t timeout_ms,
                                  uint32_t clock_hz,
                                  uint8_t prescaler,
                                  uint32_t *full_value_out);

/**
 * @brief Calculate WDT prescaler and FULL value from a timeout.
 * @param timeout_ms Desired timeout in milliseconds.
 * @param clock_hz WDT RTC input clock frequency.
 * @param prescaler_out Output raw prescaler encoding.
 * @param full_value_out Output FULL compare value.
 * @return IM_OK on success, otherwise an error code.
 */
error_code_t hal_wdt_timeout_auto_calc(uint32_t timeout_ms,
                                       uint32_t clock_hz,
                                       uint8_t *prescaler_out,
                                       uint32_t *full_value_out);

/**
 * @brief Read WDT FULL compare value.
 * @param hwdt WDT HAL handle.
 * @param full_value_out Output FULL compare value.
 * @return IM_OK on success, otherwise an error code.
 */
error_code_t hal_wdt_full_value_get(const hal_wdt_handle_t *hwdt,
                                    uint32_t *full_value_out);

/**
 * @brief Start WDT direct reset mode.
 * @param hwdt WDT HAL handle.
 * @return IM_OK on success, otherwise an error code.
 */
error_code_t hal_wdt_start(hal_wdt_handle_t *hwdt);

/**
 * @brief Start HP_WDT interrupt-then-reset mode.
 * @param hwdt WDT HAL handle.
 * @return IM_OK on success, otherwise an error code.
 */
error_code_t hal_wdt_start_it(hal_wdt_handle_t *hwdt);

/**
 * @brief Stop WDT counting and mask FULL interrupt delivery.
 * @param hwdt WDT HAL handle.
 * @return IM_OK on success, otherwise an error code.
 */
error_code_t hal_wdt_stop(hal_wdt_handle_t *hwdt);

/**
 * @brief Feed WDT by clearing the current counter.
 * @param hwdt WDT HAL handle.
 * @return IM_OK on success, otherwise an error code.
 */
error_code_t hal_wdt_feed(hal_wdt_handle_t *hwdt);

/**
 * @brief Read WDT current counter value.
 * @param hwdt WDT HAL handle.
 * @param count_out Output counter value.
 * @return IM_OK on success, otherwise an error code.
 */
error_code_t hal_wdt_count_get(const hal_wdt_handle_t *hwdt,
                               uint32_t *count_out);

/**
 * @brief Read HP_WDT FULL interrupt status.
 * @param hwdt WDT HAL handle.
 * @param status_out Output status mask.
 * @return IM_OK on success, otherwise an error code.
 */
error_code_t hal_wdt_interrupt_status_get(const hal_wdt_handle_t *hwdt,
                                          uint32_t *status_out);

/**
 * @brief Acknowledge asserted HP_WDT FULL interrupt status.
 * @param hwdt WDT HAL handle.
 * @return IM_OK on success, IM_ERR_NOT_READY outside the post-callback IRQ
 *         acknowledgement phase, otherwise an error code.
 * @note This API only writes IR_CLR after IR[25] is asserted, due to a G32S10
 *       IC limitation. In interrupt-then-reset mode, the acknowledgement lets
 *       hardware enter reset flow.
 */
error_code_t hal_wdt_interrupt_status_clear(hal_wdt_handle_t *hwdt);

/**
 * @brief Register or unregister HP_WDT timeout callback.
 * @param hwdt WDT HAL handle.
 * @param callback Timeout callback. Pass NULL to restore the default callback.
 * @param user_data Caller-owned context pointer stored in the HAL handle.
 * @return IM_OK on success, otherwise an error code.
 */
error_code_t hal_wdt_callback_register(hal_wdt_handle_t *hwdt,
                                       hal_wdt_callback_t callback,
                                       void *user_data);

/**
 * @brief Service one WDT interrupt source group.
 * @param hwdt WDT HAL handle.
 * @note This entry is intended for use by the SoC interrupt domain.
 */
void hal_wdt_irq_handler(hal_wdt_handle_t *hwdt);

/**
 * @brief Trigger WDT module software reset.
 * @param hwdt WDT HAL handle.
 * @return IM_OK on success, otherwise an error code.
 */
error_code_t hal_wdt_soft_reset(hal_wdt_handle_t *hwdt);

/**
 * @brief Read WDT software reset done status.
 * @param hwdt WDT HAL handle.
 * @param status_out Output software reset status.
 * @return IM_OK on success, otherwise an error code.
 */
error_code_t hal_wdt_soft_reset_status_get(const hal_wdt_handle_t *hwdt,
                                           uint32_t *status_out);

/**
 * @brief Clear WDT software reset done status.
 * @param hwdt WDT HAL handle.
 * @return IM_OK on success, otherwise an error code.
 */
error_code_t hal_wdt_soft_reset_status_clear(hal_wdt_handle_t *hwdt);

/**
 * @brief Dump all named WDT registers with INFO log level.
 * @param hwdt WDT HAL handle.
 * @return IM_OK on success, otherwise an error code.
 */
error_code_t hal_wdt_regs_dump(const hal_wdt_handle_t *hwdt);

/**
 * @brief Read the current WDT HAL module-level runtime state.
 * @param hwdt WDT HAL handle.
 * @param state_out Output current module-level state.
 * @return IM_OK on success, otherwise an error code.
 */
error_code_t hal_wdt_state_get(const hal_wdt_handle_t *hwdt,
                               hal_wdt_state_t *state_out);

#ifdef __cplusplus
}
#endif

#endif /* HAL_WDT_H */
