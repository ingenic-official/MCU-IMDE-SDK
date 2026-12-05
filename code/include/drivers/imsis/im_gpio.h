/**
 * @file im_gpio.h
 * @brief Chip-independent GPIO and pinmux APIs.
 */
#ifndef IM_GPIO_H
#define IM_GPIO_H

#include <stdbool.h>
#include <stdint.h>

#include "im_error.h"

#ifdef __cplusplus
extern "C" {
#endif

/** @brief Number of pins represented by one logical GPIO port. */
#define IM_GPIO_PIN_COUNT 32U

/** @brief Logical GPIO port identifiers shared by supported chips. */
typedef enum {
    IM_GPIO_PORT_INVALID = 0,
    IM_GPIO_PORT_A,
    IM_GPIO_PORT_B,
    IM_GPIO_PORT_C,
    IM_GPIO_PORT_D,
    IM_GPIO_PORT_E,
} im_gpio_port_t;

/** @brief GPIO pin logic state. */
typedef enum {
    IM_GPIO_PIN_RESET = 0,
    IM_GPIO_PIN_SET,
} im_gpio_pin_state_t;

/** @brief Pin function or GPIO mode. */
typedef enum {
    IM_GPIO_FUNCTION_0 = 0,
    IM_GPIO_FUNCTION_1,
    IM_GPIO_FUNCTION_2,
    IM_GPIO_FUNCTION_3,
    IM_GPIO_FUNCTION_OUTPUT_LOW,
    IM_GPIO_FUNCTION_OUTPUT_HIGH,
    IM_GPIO_FUNCTION_INPUT,
} im_gpio_function_t;

/** @brief Pin pull resistor selection. */
typedef enum {
    IM_GPIO_PULL_NONE = 0,
    IM_GPIO_PULL_UP,
    IM_GPIO_PULL_DOWN,
} im_gpio_pull_t;

/** @brief Pin slew-rate selection. */
typedef enum {
    IM_GPIO_SLEW_LOW = 0,
    IM_GPIO_SLEW_HIGH,
} im_gpio_slew_t;

/** @brief Pin drive-strength selection. */
typedef enum {
    IM_GPIO_DRIVE_STRENGTH_10MA = 0,
    IM_GPIO_DRIVE_STRENGTH_20MA,
    IM_GPIO_DRIVE_STRENGTH_30MA,
    IM_GPIO_DRIVE_STRENGTH_40MA,
} im_gpio_drive_strength_t;

/** @brief Configuration for one logical GPIO pin. */
typedef struct {
    im_gpio_port_t port;                    /**< Logical GPIO port. */
    uint8_t pin_index;                      /**< Pin index within the port. */
    im_gpio_function_t function;            /**< Pin function or GPIO mode. */
    im_gpio_pull_t pull;                    /**< Pull resistor configuration. */
    im_gpio_slew_t slew;                    /**< Slew-rate configuration. */
    im_gpio_drive_strength_t drive_strength;/**< Drive-strength configuration. */
    bool schmitt;                           /**< Enable Schmitt trigger if supported. */
} im_gpio_pin_config_t;

/** @brief One owner-requested pinmux entry. */
typedef struct {
    const char *owner;          /**< Stable owner name retained by the HAL. */
    im_gpio_pin_config_t pin;   /**< Logical pin configuration. */
} im_gpio_pinmux_config_t;

/** @brief GPIO signal with active-level semantics. */
typedef struct {
    im_gpio_port_t port;    /**< Logical GPIO port. */
    uint8_t pin_index;      /**< Pin index within the port. */
    bool active_level;      /**< true for active-high, false for active-low. */
} im_gpio_signal_t;

/** @brief Initialize one generated pinmux entry. */
#define IM_GPIO_PINMUX_CONFIG(_owner, _port, _pin_index, _function, _pull, \
                              _slew, _drive_strength, _schmitt)          \
    {                                                                   \
        .owner = (_owner),                                              \
        .pin = {                                                        \
            .port = (_port),                                           \
            .pin_index = (_pin_index),                                 \
            .function = (_function),                                   \
            .pull = (_pull),                                           \
            .slew = (_slew),                                           \
            .drive_strength = (_drive_strength),                       \
            .schmitt = (_schmitt),                                     \
        },                                                              \
    }

/** @brief Initialize one generated active-level GPIO signal. */
#define IM_GPIO_SIGNAL(_port, _pin_index, _active_level) \
    {                                                     \
        .port = (_port),                                  \
        .pin_index = (_pin_index),                        \
        .active_level = (_active_level),                  \
    }

/**
 * @brief Configure one logical GPIO pin through the selected chip HAL.
 * @param config Pin configuration. Must not be NULL.
 * @return IM_OK on success, otherwise a validation, HAL, or capability error.
 * @note This function does not request an owner reservation.
 */
error_code_t im_gpio_configure_pin(const im_gpio_pin_config_t *config);

/**
 * @brief Drive one logical GPIO pin.
 * @param port Logical GPIO port.
 * @param pin_index Pin index within the port.
 * @param pin_state Requested output state.
 * @return IM_OK on success, otherwise a validation or HAL error.
 */
error_code_t im_gpio_write_pin(im_gpio_port_t port,
                               uint8_t pin_index,
                               im_gpio_pin_state_t pin_state);

/**
 * @brief Reserve one logical GPIO pin for an owner.
 * @param port Logical GPIO port.
 * @param pin_index Pin index within the port.
 * @param owner Stable owner name. Must not be NULL or empty.
 * @return IM_OK on success, otherwise a validation, busy, or HAL error.
 */
error_code_t im_gpio_request_pin(im_gpio_port_t port,
                                 uint8_t pin_index,
                                 const char *owner);

/**
 * @brief Release one logical GPIO pin reservation.
 * @param port Logical GPIO port.
 * @param pin_index Pin index within the port.
 * @return IM_OK on success, otherwise a validation or HAL error.
 */
error_code_t im_gpio_release_pin(im_gpio_port_t port,
                                 uint8_t pin_index);

/**
 * @brief Drive a signal to its active level.
 * @param signal Signal descriptor. Must not be NULL.
 * @return IM_OK on success, otherwise a validation or HAL error.
 */
error_code_t im_gpio_signal_enable(const im_gpio_signal_t *signal);

/**
 * @brief Drive a signal to its inactive level.
 * @param signal Signal descriptor. Must not be NULL.
 * @return IM_OK on success, otherwise a validation or HAL error.
 */
error_code_t im_gpio_signal_disable(const im_gpio_signal_t *signal);

/**
 * @brief Configure a signal as an output at its inactive level.
 * @param signal Signal descriptor. Must not be NULL.
 * @return IM_OK on success, otherwise a validation, HAL, or capability error.
 */
error_code_t im_gpio_signal_init(const im_gpio_signal_t *signal);

/**
 * @brief Configure a signal as an input.
 * @param signal Signal descriptor. Must not be NULL.
 * @param pull Pull resistor configuration.
 * @return IM_OK on success, otherwise a validation, HAL, or capability error.
 */
error_code_t im_gpio_signal_input_init(const im_gpio_signal_t *signal,
                                       im_gpio_pull_t pull);

/**
 * @brief Deinitialize a signal back to the GPIO default state.
 * @param signal Signal descriptor. Must not be NULL.
 * @return IM_OK on success, otherwise a validation or HAL error.
 */
error_code_t im_gpio_signal_deinit(const im_gpio_signal_t *signal);

/**
 * @brief Read whether a signal is currently active.
 * @param signal Signal descriptor. Must not be NULL.
 * @param active_out Returned active-level state. Must not be NULL.
 * @return IM_OK on success, otherwise a validation or HAL error.
 */
error_code_t im_gpio_signal_is_active(const im_gpio_signal_t *signal,
                                      bool *active_out);

/**
 * @brief Reserve and configure a board pinmux table.
 * @param configs Array of owner-requested entries. May be NULL when count is zero.
 * @param config_count Number of entries in @p configs.
 * @return IM_OK on success, otherwise the first operation or rollback error.
 * @note Reservations acquired by this call remain owned on success. On failure,
 *       entries acquired by this call are deinitialized and released in reverse
 *       order.
 */
error_code_t im_gpio_apply_pinmux(const im_gpio_pinmux_config_t *configs,
                                  uint32_t config_count);

/** @brief Chip-independent GPIO interrupt trigger selection. */
typedef enum {
    IM_GPIO_IRQ_TRIGGER_NONE = 0,     /**< Interrupt disabled. */
    IM_GPIO_IRQ_TRIGGER_LEVEL_LOW,    /**< Low-level trigger. */
    IM_GPIO_IRQ_TRIGGER_LEVEL_HIGH,   /**< High-level trigger. */
    IM_GPIO_IRQ_TRIGGER_EDGE_FALLING, /**< Falling-edge trigger. */
    IM_GPIO_IRQ_TRIGGER_EDGE_RISING,  /**< Rising-edge trigger. */
    IM_GPIO_IRQ_TRIGGER_EDGE_BOTH,    /**< Both-edge trigger. */
} im_gpio_irq_trigger_t;

/**
 * @brief GPIO interrupt callback.
 * @param signal Signal that raised the interrupt. Must not be NULL.
 * @param level GPIO input level sampled by software.
 * @param user_ctx Caller-provided context.
 * @note Runs in interrupt context; must not block, sleep, or log heavily.
 */
typedef void (*im_gpio_irq_handler_t)(const im_gpio_signal_t *signal,
                                      bool level,
                                      void *user_ctx);

/**
 * @brief Register and arm an interrupt on a GPIO signal.
 * @param signal Signal descriptor. Must not be NULL.
 * @param trigger Interrupt trigger selection.
 * @param handler Interrupt callback. Must not be NULL.
 * @param user_ctx Caller-provided context passed to @p handler.
 * @return IM_OK on success, otherwise a validation, busy, or HAL error.
 * @note The signal must already be configured as an input. The port interrupt
 *       source and the pin interrupt are enabled by this call.
 * @note Call from task context only; not ISR-safe and not reentrant.
 */
error_code_t im_gpio_signal_irq_register(const im_gpio_signal_t *signal,
                                         im_gpio_irq_trigger_t trigger,
                                         im_gpio_irq_handler_t handler,
                                         void *user_ctx);

/**
 * @brief Enable the grouped port interrupt used by a GPIO signal.
 * @param signal Signal descriptor. Must not be NULL.
 * @return IM_OK on success, otherwise a validation or IRQ error.
 * @note Intended for callers that manage the pin-level interrupt through the
 *       HAL directly and only need the port interrupt source enabled. The GPIO
 *       port handlers are registered on first use.
 * @note Call from task context only.
 */
error_code_t im_gpio_signal_irq_port_enable(const im_gpio_signal_t *signal);

/**
 * @brief Enable a GPIO signal interrupt that was registered earlier.
 * @param signal Signal descriptor. Must not be NULL.
 * @return IM_OK on success, otherwise a validation or HAL error.
 * @note Call from task context only. Returns IM_ERR_NOT_READY if the signal
 *       was never registered.
 */
error_code_t im_gpio_signal_irq_enable(const im_gpio_signal_t *signal);

/**
 * @brief Disable a GPIO signal interrupt without unregistering it.
 * @param signal Signal descriptor. Must not be NULL.
 * @return IM_OK on success, otherwise a validation or HAL error.
 * @note Call from task context only. Returns IM_ERR_NOT_READY if the signal
 *       was never registered.
 */
error_code_t im_gpio_signal_irq_disable(const im_gpio_signal_t *signal);

/**
 * @brief Disable and unregister a GPIO signal interrupt.
 * @param signal Signal descriptor. Must not be NULL.
 * @return IM_OK on success, otherwise a validation or HAL error.
 * @note Call from task context only. The pin interrupt is disabled (masked)
 *       before the slot is cleared, so no in-flight callback observes a freed
 *       context. Returns IM_ERR_NOT_READY if the signal was never registered.
 */
error_code_t im_gpio_signal_irq_unregister(const im_gpio_signal_t *signal);

#ifdef __cplusplus
}
#endif

#endif /* IM_GPIO_H */
