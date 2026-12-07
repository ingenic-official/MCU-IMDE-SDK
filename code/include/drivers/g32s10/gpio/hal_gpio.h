/**
 * @file hal_gpio.h
 * @brief HAL APIs for GPIO and pin function control.
 */
#ifndef HAL_GPIO_H
#define HAL_GPIO_H

#include <stddef.h>

#include "im_error.h"
#include "im_types.h"
#include "ll_gpio.h"

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief Check whether a GPIO instance pointer is supported.
 * @param INSTANCE GPIO register block pointer.
 */
#define IS_GPIO_ALL_INSTANCE(INSTANCE)  ll_gpio_is_instance(INSTANCE)
/**
 * @brief Check whether a GPIO pin mask is non-empty.
 * @param PIN GPIO pin bitmask.
 */
#define IS_GPIO_PIN(PIN)                ll_gpio_is_pin_mask_valid(PIN)

/** @brief Number of pins modeled per GPIO port. */
#define HAL_GPIO_PINS_PER_PORT       32U
/** @brief Number of GPIO port instances modeled by the HAL. */
#define HAL_GPIO_PORT_COUNT          5U

/**
 * @brief Logical GPIO port identifiers shared by the GPIO APIs.
 */
typedef enum {
    HAL_GPIO_PORT_INVALID = 0,
    HAL_GPIO_PORT_A,
    HAL_GPIO_PORT_B,
    HAL_GPIO_PORT_C,
    HAL_GPIO_PORT_D,
    HAL_GPIO_PORT_E,
} hal_gpio_port_t;

/**
 * @brief Logic level used by the GPIO APIs.
 */
typedef enum {
    HAL_GPIO_PIN_RESET = 0, /**< Logic low. */
    HAL_GPIO_PIN_SET,       /**< Logic high. */
} hal_gpio_pin_state_t;

/**
 * @brief Supported GPIO pin function selections.
 */
typedef enum {
    HAL_GPIO_FUNCTION_0 = 0,      /**< Alternate function 0. */
    HAL_GPIO_FUNCTION_1,          /**< Alternate function 1. */
    HAL_GPIO_FUNCTION_2,          /**< Alternate function 2. */
    HAL_GPIO_FUNCTION_3,          /**< Alternate function 3. */
    HAL_GPIO_FUNCTION_OUTPUT_LOW, /**< GPIO output initialized low. */
    HAL_GPIO_FUNCTION_OUTPUT_HIGH, /**< GPIO output initialized high. */
    HAL_GPIO_FUNCTION_INPUT,      /**< GPIO input. */
} hal_gpio_mode_t;

/**
 * @brief Pull resistor selection for the GPIO APIs.
 */
typedef enum {
    HAL_GPIO_PULL_NONE = 0, /**< Pull resistor disabled. */
    HAL_GPIO_PULL_UP,       /**< Pull-up enabled. */
    HAL_GPIO_PULL_DOWN,     /**< Pull-down enabled. */
} hal_gpio_pull_t;

/**
 * @brief Slew-rate preset exposed with the `speed` field.
 */
typedef enum {
    HAL_GPIO_SPEED_LOW = 0, /**< Slow slew-rate preset. */
    HAL_GPIO_SPEED_HIGH,    /**< Fast slew-rate preset. */
} hal_gpio_speed_t;

/**
 * @brief Drive-strength preset for one GPIO pin.
 */
typedef enum {
    HAL_GPIO_DRIVE_STRENGTH_10MA = 0, /**< 10 mA drive-strength preset. */
    HAL_GPIO_DRIVE_STRENGTH_20MA,     /**< 20 mA drive-strength preset. */
    HAL_GPIO_DRIVE_STRENGTH_30MA,     /**< 30 mA drive-strength preset. */
    HAL_GPIO_DRIVE_STRENGTH_40MA,     /**< 40 mA drive-strength preset. */
} hal_gpio_drive_strength_t;

/**
 * @brief Supported GPIO interrupt trigger types.
 */
typedef enum {
    HAL_GPIO_IRQ_TRIGGER_NONE = 0,    /**< Interrupt disabled. */
    HAL_GPIO_IRQ_TRIGGER_LEVEL_LOW,   /**< Low-level interrupt trigger. */
    HAL_GPIO_IRQ_TRIGGER_LEVEL_HIGH,  /**< High-level interrupt trigger. */
    HAL_GPIO_IRQ_TRIGGER_EDGE_FALLING, /**< Falling-edge interrupt trigger. */
    HAL_GPIO_IRQ_TRIGGER_EDGE_RISING, /**< Rising-edge interrupt trigger. */
    HAL_GPIO_IRQ_TRIGGER_EDGE_BOTH,   /**< Both-edge interrupt trigger. */
} hal_gpio_irq_trigger_t;

/**
 * @brief GPIO init structure with G32S10-specific attributes.
 */
typedef struct {
    /** GPIO port base pointer, for example `GPIOA`. */
    gpio_regs_t *gpiox;
    /** Pin bitmask within the selected GPIO port. */
    uint32_t pin_mask;
    /** Pin function mode. */
    hal_gpio_mode_t mode;
    /** Pull resistor configuration. */
    hal_gpio_pull_t pull;
    /** Slew-rate preset. */
    hal_gpio_speed_t speed;
    /** Drive-strength preset. */
    hal_gpio_drive_strength_t drive_strength;
    /** true to enable the Schmitt trigger when supported. */
    bool schmitt;
} hal_gpio_init_t;

/**
 * @brief Decoded GPIO function and interrupt state.
 */
typedef struct {
    /** Decoded GPIO or alternate-function selection. */
    hal_gpio_mode_t function;
    /** true when the pin is currently configured as an interrupt source. */
    bool is_interrupt;
    /** true when the configured interrupt source is masked. */
    bool interrupt_masked;
} hal_gpio_pin_function_state_t;

/**
 * @brief GPIO interrupt callback type.
 * @param gpiox GPIO port base pointer associated with the interrupt source.
 * @param pin_mask Single-pin GPIO mask associated with the interrupt source.
 * @param level Current GPIO input level sampled by software.
 * @param user_ctx Caller-provided callback context.
 * @note The callback runs in GPIO IRQ context. It must not block, sleep, wait
 *       on locks, or perform heavy logging. Avoid changing GPIO IRQ
 *       configuration from inside the callback.
 */
typedef void (*hal_gpio_irq_callback_t)(gpio_regs_t *gpiox,
                                        uint32_t pin_mask,
                                        bool level,
                                        void *user_ctx);

/**
 * @brief Resolve a logical GPIO port to its register block.
 * @param port Logical GPIO port.
 * @return Register block pointer, or NULL when the port is not supported.
 */
gpio_regs_t *hal_gpio_get_port(hal_gpio_port_t port);

/**
 * @brief Resolve an alternate-function number to a HAL pin mode.
 * @param function Alternate-function number, where zero is FUNC0.
 * @param mode_out Output HAL pin mode.
 * @return IM_OK on success, IM_ERR_UNSUPPORTED when the function is not
 *         implemented by this device, otherwise an invalid-parameter error.
 */
error_code_t hal_gpio_get_alternate_function_mode(uint32_t function,
                                                  hal_gpio_mode_t *mode_out);

/**
 * @brief Resolve a GPIO register block to its grouped port IRQ number.
 * @param gpiox GPIO register block pointer.
 * @return Port IRQ number, or zero when the port is not supported.
 */
uint32_t hal_gpio_get_port_irq_id(const gpio_regs_t *gpiox);

/**
 * @brief Fill one GPIO init structure with safe defaults.
 * @param gpio_init Output structure.
 */
void hal_gpio_struct_init(hal_gpio_init_t *gpio_init);

/**
 * @brief Configure one GPIO location using the supplied init payload.
 * @param gpio_init Configuration payload. `pin_mask` must be non-zero.
 * @return IM_OK on success, otherwise an error code.
 */
error_code_t hal_gpio_init(const hal_gpio_init_t *gpio_init);

/**
 * @brief Restore selected pins to the default input state.
 * @param gpio_init Configuration payload. Only `gpiox` and `pin_mask` are used.
 * @return IM_OK on success, otherwise an error code.
 */
error_code_t hal_gpio_deinit(const hal_gpio_init_t *gpio_init);

/**
 * @brief Read the current logic level of one or more pins.
 * @param gpiox GPIO port base pointer.
 * @param pin_mask Pin bitmask within the selected GPIO port.
 * @param pin_state_out Output logic level. Set when any selected pin is high.
 * @return IM_OK on success, otherwise an error code.
 */
error_code_t hal_gpio_read_pin(const gpio_regs_t *gpiox,
                               uint32_t pin_mask,
                               hal_gpio_pin_state_t *pin_state_out);

/**
 * @brief Drive one or more output pins high or low.
 * @param gpiox GPIO port base pointer.
 * @param pin_mask Pin bitmask within the selected GPIO port.
 * @param pin_state Requested output level.
 * @return IM_OK on success, otherwise an error code.
 */
error_code_t hal_gpio_write_pin(gpio_regs_t *gpiox,
                                uint32_t pin_mask,
                                hal_gpio_pin_state_t pin_state);

/**
 * @brief Configure one or more pins as GPIO outputs.
 * @param gpiox GPIO register block base pointer.
 * @param pin_mask Pin mask within the selected GPIO port.
 * @return IM_OK on success, otherwise an error code.
 * @note The current output latch is preserved. Use hal_gpio_write_pin() to
 *       set the output level after switching direction.
 */
error_code_t hal_gpio_set_direction_output(gpio_regs_t *gpiox, uint32_t pin_mask);

/**
 * @brief Configure one or more pins as GPIO inputs.
 * @param gpiox GPIO register block base pointer.
 * @param pin_mask Pin mask within the selected GPIO port.
 * @return IM_OK on success, otherwise an error code.
 */
error_code_t hal_gpio_set_direction_input(gpio_regs_t *gpiox, uint32_t pin_mask);

/**
 * @brief Toggle one or more output pins.
 * @param gpiox GPIO port base pointer.
 * @param pin_mask Pin bitmask within the selected GPIO port.
 * @return IM_OK on success, otherwise an error code.
 */
error_code_t hal_gpio_toggle_pin(gpio_regs_t *gpiox, uint32_t pin_mask);

/**
 * @brief Check whether one GPIO location is a valid single pin.
 * @param gpiox GPIO port base pointer.
 * @param pin_mask Pin bitmask within the selected GPIO port.
 * @return true when valid, otherwise false.
 */
bool hal_gpio_is_pin_valid(const gpio_regs_t *gpiox, uint32_t pin_mask);

/**
 * @brief Reserve one GPIO pin for a caller.
 * @param gpiox GPIO port base pointer.
 * @param pin_mask Single-pin GPIO mask.
 * @param owner_name Owner name stored by pointer. Must not be NULL.
 * @return IM_OK on success, IM_ERR_BUSY when already reserved, otherwise an error code.
 * @note Reservation is an ownership registry only. Other GPIO APIs do not
 *       enforce reservation ownership; callers are responsible for requesting a
 *       pin before use and releasing it after use.
 * @note `owner_name` is stored by pointer without copying. Keep the pointed
 *       storage valid until release; do not pass stack/local buffers or other
 *       transient data.
 */
error_code_t hal_gpio_request_pin(const gpio_regs_t *gpiox,
                                  uint32_t pin_mask,
                                  const char *owner_name);

/**
 * @brief Release one GPIO pin reservation.
 * @param gpiox GPIO port base pointer.
 * @param pin_mask Single-pin GPIO mask.
 * @return IM_OK on success, otherwise an error code.
 */
error_code_t hal_gpio_release_pin(const gpio_regs_t *gpiox,
                                  uint32_t pin_mask);

/**
 * @brief Query whether one GPIO pin is reserved.
 * @param gpiox GPIO port base pointer.
 * @param pin_mask Single-pin GPIO mask.
 * @param is_requested_out Output reservation flag.
 * @return IM_OK on success, otherwise an error code.
 */
error_code_t hal_gpio_is_pin_requested(const gpio_regs_t *gpiox,
                                       uint32_t pin_mask,
                                       bool *is_requested_out);

/**
 * @brief Get the owner name pointer registered for one reserved pin.
 * @param gpiox GPIO port base pointer.
 * @param pin_mask Single-pin GPIO mask.
 * @param owner_name_out Output owner name pointer.
 * @return IM_OK on success, IM_ERR_NOT_READY when not reserved, otherwise an error code.
 */
error_code_t hal_gpio_get_pin_owner_name(const gpio_regs_t *gpiox,
                                         uint32_t pin_mask,
                                         const char **owner_name_out);

/**
 * @brief Read one pin's current function and interrupt state.
 * @param gpiox GPIO port base pointer. `pin_mask` must contain exactly one bit.
 * @param pin_mask Single-pin GPIO mask.
 * @param state_out Output decoded state.
 * @return IM_OK on success, otherwise an error code.
 */
error_code_t hal_gpio_get_function_state(const gpio_regs_t *gpiox,
                                         uint32_t pin_mask,
                                         hal_gpio_pin_function_state_t *state_out);

/**
 * @brief Update GPIO pull resistor mode for one or more pins.
 * @param gpiox GPIO port base pointer.
 * @param pin_mask Pin bitmask within the selected GPIO port.
 * @param pull Requested pull resistor mode.
 * @return IM_OK on success, otherwise an error code.
 */
error_code_t hal_gpio_set_pull(gpio_regs_t *gpiox,
                               uint32_t pin_mask,
                               hal_gpio_pull_t pull);

/**
 * @brief Read one GPIO pin pull resistor mode.
 * @param gpiox GPIO port base pointer. `pin_mask` must contain exactly one bit.
 * @param pin_mask Single-pin GPIO mask.
 * @param pull_out Output pull resistor mode.
 * @return IM_OK on success, otherwise an error code.
 */
error_code_t hal_gpio_get_pull(const gpio_regs_t *gpiox,
                               uint32_t pin_mask,
                               hal_gpio_pull_t *pull_out);

/**
 * @brief Update GPIO drive strength for one or more pins.
 * @param gpiox GPIO port base pointer.
 * @param pin_mask Pin bitmask within the selected GPIO port.
 * @param drive_strength Requested drive strength.
 * @return IM_OK on success, otherwise an error code.
 */
error_code_t hal_gpio_set_drive_strength(gpio_regs_t *gpiox,
                                         uint32_t pin_mask,
                                         hal_gpio_drive_strength_t drive_strength);

/**
 * @brief Read one GPIO pin drive strength.
 * @param gpiox GPIO port base pointer. `pin_mask` must contain exactly one bit.
 * @param pin_mask Single-pin GPIO mask.
 * @param drive_strength_out Output drive strength.
 * @return IM_OK on success, otherwise an error code.
 */
error_code_t hal_gpio_get_drive_strength(
    const gpio_regs_t *gpiox,
    uint32_t pin_mask,
    hal_gpio_drive_strength_t *drive_strength_out);

/**
 * @brief Update GPIO slew rate through the speed field.
 * @param gpiox GPIO port base pointer.
 * @param pin_mask Pin bitmask within the selected GPIO port.
 * @param speed Requested speed preset.
 * @return IM_OK on success, otherwise an error code.
 */
error_code_t hal_gpio_set_speed(gpio_regs_t *gpiox,
                                uint32_t pin_mask,
                                hal_gpio_speed_t speed);

/**
 * @brief Read one GPIO pin speed preset.
 * @param gpiox GPIO port base pointer. `pin_mask` must contain exactly one bit.
 * @param pin_mask Single-pin GPIO mask.
 * @param speed_out Output speed preset.
 * @return IM_OK on success, otherwise an error code.
 */
error_code_t hal_gpio_get_speed(const gpio_regs_t *gpiox,
                                uint32_t pin_mask,
                                hal_gpio_speed_t *speed_out);

/**
 * @brief Update GPIO Schmitt trigger state for one or more pins.
 * @param gpiox GPIO port base pointer.
 * @param pin_mask Pin bitmask within the selected GPIO port.
 * @param is_enabled true to enable Schmitt trigger, false to disable it.
 * @return IM_OK on success, otherwise an error code.
 */
error_code_t hal_gpio_set_schmitt(gpio_regs_t *gpiox,
                                  uint32_t pin_mask,
                                  bool is_enabled);

/**
 * @brief Read one GPIO pin Schmitt trigger state.
 * @param gpiox GPIO port base pointer. `pin_mask` must contain exactly one bit.
 * @param pin_mask Single-pin GPIO mask.
 * @param is_enabled_out Output Schmitt trigger state.
 * @return IM_OK on success, otherwise an error code.
 */
error_code_t hal_gpio_get_schmitt(const gpio_regs_t *gpiox,
                                  uint32_t pin_mask,
                                  bool *is_enabled_out);

/**
 * @brief Dump current GPIO pin functions for all ports.
 * @note This function prints with INFO log level.
 * @note This function is a no-op unless CONFIG_SDK_ENABLE_DEBUG_HELPERS is enabled.
 */
void hal_gpio_dump_functions(void);

/**
 * @brief Register grouped GPIO port IRQ handlers to the SoC IRQ framework.
 * @return IM_OK on success, otherwise an error code.
 * @note This function only registers GPIOA-GPIOE port handlers. It does not
 *       enable the PLIC interrupt sources or any GPIO pin interrupt.
 */
error_code_t hal_gpio_port_irq_init(void);

/**
 * @brief Register one GPIO interrupt callback.
 * @param gpiox GPIO port base pointer.
 * @param pin_mask Single-pin GPIO mask.
 * @param callback GPIO interrupt callback function.
 * @param user_ctx Caller-provided callback context.
 * @return IM_OK on success, otherwise an error code.
 * @note Registering a callback does not enable the interrupt source. Pass NULL
 *       callback to unregister the callback while leaving the pin configured.
 */
error_code_t hal_gpio_register_irq_callback(gpio_regs_t *gpiox,
                                            uint32_t pin_mask,
                                            hal_gpio_irq_callback_t callback,
                                            void *user_ctx);

/**
 * @brief Enable GPIO interrupt delivery for one pin.
 * @param gpiox GPIO port base pointer.
 * @param pin_mask Single-pin GPIO mask.
 * @param trigger GPIO interrupt trigger type.
 * @return IM_OK on success, otherwise an error code.
 * @note This function is intended for pins initialized in input mode.
 */
error_code_t hal_gpio_enable_irq(gpio_regs_t *gpiox,
                                 uint32_t pin_mask,
                                 hal_gpio_irq_trigger_t trigger);

/**
 * @brief Disable GPIO interrupt delivery for one pin.
 * @param gpiox GPIO port base pointer.
 * @param pin_mask Single-pin GPIO mask.
 * @return IM_OK on success, otherwise an error code.
 */
error_code_t hal_gpio_disable_irq(gpio_regs_t *gpiox, uint32_t pin_mask);

/**
 * @brief Service one grouped GPIO port interrupt.
 * @param irq_id GPIO port IRQ number.
 * @param user_ctx GPIO port base pointer that raised the grouped interrupt.
 * @note This entry is intended for use by the SoC interrupt domain.
 */
void hal_gpio_irq_handler(uint32_t irq_id, void *user_ctx);

#ifdef __cplusplus
}
#endif

#endif /* HAL_GPIO_H */
