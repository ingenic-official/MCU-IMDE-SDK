/**
 * @file im_gpio.c
 * @brief Chip-independent GPIO orchestration backed by the selected HAL.
 */
#include "im_gpio.h"

#include "hal_gpio.h"
#include "im_irq.h"

static gpio_regs_t *im_gpio_get_hal_port(im_gpio_port_t port)
{
    switch (port) {
    case IM_GPIO_PORT_A:
        return hal_gpio_get_port(HAL_GPIO_PORT_A);
    case IM_GPIO_PORT_B:
        return hal_gpio_get_port(HAL_GPIO_PORT_B);
    case IM_GPIO_PORT_C:
        return hal_gpio_get_port(HAL_GPIO_PORT_C);
    case IM_GPIO_PORT_D:
        return hal_gpio_get_port(HAL_GPIO_PORT_D);
    case IM_GPIO_PORT_E:
        return hal_gpio_get_port(HAL_GPIO_PORT_E);
    default:
        return NULL;
    }
}

static uint32_t im_gpio_get_pin_mask(uint8_t pin_index)
{
    return (uint32_t)1U << pin_index;
}

static bool im_gpio_function_is_valid(im_gpio_function_t function)
{
    hal_gpio_mode_t mode;

    if ((uint32_t)function < (uint32_t)HAL_GPIO_FUNCTION_OUTPUT_LOW) {
        return hal_gpio_get_alternate_function_mode((uint32_t)function,
                                                    &mode) == IM_OK;
    }

    switch (function) {
    case IM_GPIO_FUNCTION_OUTPUT_LOW:
    case IM_GPIO_FUNCTION_OUTPUT_HIGH:
    case IM_GPIO_FUNCTION_INPUT:
        return true;
    default:
        return false;
    }
}

static bool im_gpio_pull_is_valid(im_gpio_pull_t pull)
{
    return pull >= IM_GPIO_PULL_NONE && pull <= IM_GPIO_PULL_DOWN;
}

static bool im_gpio_slew_is_valid(im_gpio_slew_t slew)
{
    return slew >= IM_GPIO_SLEW_LOW && slew <= IM_GPIO_SLEW_HIGH;
}

static bool im_gpio_drive_strength_is_valid(
    im_gpio_drive_strength_t drive_strength)
{
    return drive_strength >= IM_GPIO_DRIVE_STRENGTH_10MA &&
           drive_strength <= IM_GPIO_DRIVE_STRENGTH_40MA;
}

static bool im_gpio_pin_config_is_valid(const im_gpio_pin_config_t *config)
{
    gpio_regs_t *gpiox;

    if (config == NULL || config->pin_index >= IM_GPIO_PIN_COUNT ||
        !im_gpio_function_is_valid(config->function) ||
        !im_gpio_pull_is_valid(config->pull) ||
        !im_gpio_slew_is_valid(config->slew) ||
        !im_gpio_drive_strength_is_valid(config->drive_strength)) {
        return false;
    }

    gpiox = im_gpio_get_hal_port(config->port);
    return gpiox != NULL &&
           hal_gpio_is_pin_valid(gpiox,
                                 im_gpio_get_pin_mask(config->pin_index));
}

static hal_gpio_mode_t im_gpio_to_hal_function(im_gpio_function_t function)
{
    hal_gpio_mode_t mode;

    if ((uint32_t)function < (uint32_t)HAL_GPIO_FUNCTION_OUTPUT_LOW &&
        hal_gpio_get_alternate_function_mode((uint32_t)function,
                                             &mode) == IM_OK) {
        return mode;
    }

    switch (function) {
    case IM_GPIO_FUNCTION_OUTPUT_LOW:
        return HAL_GPIO_FUNCTION_OUTPUT_LOW;
    case IM_GPIO_FUNCTION_OUTPUT_HIGH:
        return HAL_GPIO_FUNCTION_OUTPUT_HIGH;
    case IM_GPIO_FUNCTION_INPUT:
        return HAL_GPIO_FUNCTION_INPUT;
    default:
        return HAL_GPIO_FUNCTION_INPUT;
    }
}

static hal_gpio_pull_t im_gpio_to_hal_pull(im_gpio_pull_t pull)
{
    switch (pull) {
    case IM_GPIO_PULL_NONE:
        return HAL_GPIO_PULL_NONE;
    case IM_GPIO_PULL_UP:
        return HAL_GPIO_PULL_UP;
    case IM_GPIO_PULL_DOWN:
        return HAL_GPIO_PULL_DOWN;
    default:
        return HAL_GPIO_PULL_NONE;
    }
}

static hal_gpio_speed_t im_gpio_to_hal_slew(im_gpio_slew_t slew)
{
    switch (slew) {
    case IM_GPIO_SLEW_LOW:
        return HAL_GPIO_SPEED_LOW;
    case IM_GPIO_SLEW_HIGH:
        return HAL_GPIO_SPEED_HIGH;
    default:
        return HAL_GPIO_SPEED_LOW;
    }
}

static hal_gpio_drive_strength_t im_gpio_to_hal_drive_strength(
    im_gpio_drive_strength_t drive_strength)
{
    switch (drive_strength) {
    case IM_GPIO_DRIVE_STRENGTH_10MA:
        return HAL_GPIO_DRIVE_STRENGTH_10MA;
    case IM_GPIO_DRIVE_STRENGTH_20MA:
        return HAL_GPIO_DRIVE_STRENGTH_20MA;
    case IM_GPIO_DRIVE_STRENGTH_30MA:
        return HAL_GPIO_DRIVE_STRENGTH_30MA;
    case IM_GPIO_DRIVE_STRENGTH_40MA:
        return HAL_GPIO_DRIVE_STRENGTH_40MA;
    default:
        return HAL_GPIO_DRIVE_STRENGTH_10MA;
    }
}

static void im_gpio_build_hal_init(const im_gpio_pin_config_t *config,
                                   hal_gpio_init_t *gpio_init_out)
{
    hal_gpio_struct_init(gpio_init_out);
    gpio_init_out->gpiox = im_gpio_get_hal_port(config->port);
    gpio_init_out->pin_mask = im_gpio_get_pin_mask(config->pin_index);
    gpio_init_out->mode = im_gpio_to_hal_function(config->function);
    gpio_init_out->pull = im_gpio_to_hal_pull(config->pull);
    gpio_init_out->speed = im_gpio_to_hal_slew(config->slew);
    gpio_init_out->drive_strength =
        im_gpio_to_hal_drive_strength(config->drive_strength);
    gpio_init_out->schmitt = config->schmitt;
}

static error_code_t im_gpio_rollback_pinmux(
    const im_gpio_pinmux_config_t *configs,
    uint32_t acquired_count)
{
    hal_gpio_init_t gpio_init;
    error_code_t first_error;
    error_code_t ret;

    first_error = IM_OK;
    while (acquired_count > 0U) {
        acquired_count--;
        im_gpio_build_hal_init(&configs[acquired_count].pin, &gpio_init);

        ret = hal_gpio_deinit(&gpio_init);
        if (ret != IM_OK && first_error == IM_OK) {
            first_error = ret;
        }

        ret = hal_gpio_release_pin(gpio_init.gpiox, gpio_init.pin_mask);
        if (ret != IM_OK && first_error == IM_OK) {
            first_error = ret;
        }
    }

    return first_error;
}

error_code_t im_gpio_configure_pin(const im_gpio_pin_config_t *config)
{
    hal_gpio_init_t gpio_init;

    if (!im_gpio_pin_config_is_valid(config)) {
        return IM_ERR_INVALID_PARAM;
    }

    im_gpio_build_hal_init(config, &gpio_init);
    return hal_gpio_init(&gpio_init);
}

error_code_t im_gpio_write_pin(im_gpio_port_t port,
                               uint8_t pin_index,
                               im_gpio_pin_state_t pin_state)
{
    gpio_regs_t *gpiox;
    uint32_t pin_mask;

    if (pin_index >= IM_GPIO_PIN_COUNT ||
        (pin_state != IM_GPIO_PIN_RESET &&
         pin_state != IM_GPIO_PIN_SET)) {
        return IM_ERR_INVALID_PARAM;
    }

    gpiox = im_gpio_get_hal_port(port);
    pin_mask = im_gpio_get_pin_mask(pin_index);
    if (gpiox == NULL || !hal_gpio_is_pin_valid(gpiox, pin_mask)) {
        return IM_ERR_INVALID_PARAM;
    }

    return hal_gpio_write_pin(gpiox,
                              pin_mask,
                              pin_state == IM_GPIO_PIN_SET ?
                              HAL_GPIO_PIN_SET : HAL_GPIO_PIN_RESET);
}

error_code_t im_gpio_request_pin(im_gpio_port_t port,
                                 uint8_t pin_index,
                                 const char *owner)
{
    gpio_regs_t *gpiox;
    uint32_t pin_mask;

    if (pin_index >= IM_GPIO_PIN_COUNT || owner == NULL || owner[0] == '\0') {
        return IM_ERR_INVALID_PARAM;
    }

    gpiox = im_gpio_get_hal_port(port);
    pin_mask = im_gpio_get_pin_mask(pin_index);
    if (gpiox == NULL || !hal_gpio_is_pin_valid(gpiox, pin_mask)) {
        return IM_ERR_INVALID_PARAM;
    }

    return hal_gpio_request_pin(gpiox, pin_mask, owner);
}

error_code_t im_gpio_release_pin(im_gpio_port_t port,
                                 uint8_t pin_index)
{
    gpio_regs_t *gpiox;
    uint32_t pin_mask;

    if (pin_index >= IM_GPIO_PIN_COUNT) {
        return IM_ERR_INVALID_PARAM;
    }

    gpiox = im_gpio_get_hal_port(port);
    pin_mask = im_gpio_get_pin_mask(pin_index);
    if (gpiox == NULL || !hal_gpio_is_pin_valid(gpiox, pin_mask)) {
        return IM_ERR_INVALID_PARAM;
    }

    return hal_gpio_release_pin(gpiox, pin_mask);
}

error_code_t im_gpio_signal_enable(const im_gpio_signal_t *signal)
{
    if (signal == NULL) {
        return IM_ERR_INVALID_PARAM;
    }

    return im_gpio_write_pin(signal->port,
                             signal->pin_index,
                             signal->active_level ?
                             IM_GPIO_PIN_SET : IM_GPIO_PIN_RESET);
}

error_code_t im_gpio_signal_disable(const im_gpio_signal_t *signal)
{
    if (signal == NULL) {
        return IM_ERR_INVALID_PARAM;
    }

    return im_gpio_write_pin(signal->port,
                             signal->pin_index,
                             signal->active_level ?
                             IM_GPIO_PIN_RESET : IM_GPIO_PIN_SET);
}

error_code_t im_gpio_signal_init(const im_gpio_signal_t *signal)
{
    im_gpio_pin_config_t config;

    if (signal == NULL) {
        return IM_ERR_INVALID_PARAM;
    }

    config.port = signal->port;
    config.pin_index = signal->pin_index;
    config.function = signal->active_level ?
                      IM_GPIO_FUNCTION_OUTPUT_LOW :
                      IM_GPIO_FUNCTION_OUTPUT_HIGH;
    config.pull = IM_GPIO_PULL_NONE;
    config.slew = IM_GPIO_SLEW_LOW;
    config.drive_strength = IM_GPIO_DRIVE_STRENGTH_10MA;
    config.schmitt = false;

    return im_gpio_configure_pin(&config);
}

error_code_t im_gpio_signal_input_init(const im_gpio_signal_t *signal,
                                       im_gpio_pull_t pull)
{
    im_gpio_pin_config_t config;

    if (signal == NULL) {
        return IM_ERR_INVALID_PARAM;
    }

    config.port = signal->port;
    config.pin_index = signal->pin_index;
    config.function = IM_GPIO_FUNCTION_INPUT;
    config.pull = pull;
    config.slew = IM_GPIO_SLEW_LOW;
    config.drive_strength = IM_GPIO_DRIVE_STRENGTH_10MA;
    config.schmitt = false;

    return im_gpio_configure_pin(&config);
}

error_code_t im_gpio_signal_deinit(const im_gpio_signal_t *signal)
{
    hal_gpio_init_t gpio_init;
    gpio_regs_t *gpiox;
    uint32_t pin_mask;

    if (signal == NULL || signal->pin_index >= IM_GPIO_PIN_COUNT) {
        return IM_ERR_INVALID_PARAM;
    }

    gpiox = im_gpio_get_hal_port(signal->port);
    pin_mask = im_gpio_get_pin_mask(signal->pin_index);
    if (gpiox == NULL || !hal_gpio_is_pin_valid(gpiox, pin_mask)) {
        return IM_ERR_INVALID_PARAM;
    }

    hal_gpio_struct_init(&gpio_init);
    gpio_init.gpiox = gpiox;
    gpio_init.pin_mask = pin_mask;

    return hal_gpio_deinit(&gpio_init);
}

error_code_t im_gpio_signal_is_active(const im_gpio_signal_t *signal,
                                      bool *active_out)
{
    gpio_regs_t *gpiox;
    uint32_t pin_mask;
    hal_gpio_pin_state_t pin_state;
    error_code_t status;

    if (signal == NULL || active_out == NULL ||
        signal->pin_index >= IM_GPIO_PIN_COUNT) {
        return IM_ERR_INVALID_PARAM;
    }

    gpiox = im_gpio_get_hal_port(signal->port);
    pin_mask = im_gpio_get_pin_mask(signal->pin_index);
    if (gpiox == NULL || !hal_gpio_is_pin_valid(gpiox, pin_mask)) {
        return IM_ERR_INVALID_PARAM;
    }

    status = hal_gpio_read_pin(gpiox, pin_mask, &pin_state);
    if (status == IM_OK) {
        *active_out = (pin_state == HAL_GPIO_PIN_SET) == signal->active_level;
    }

    return status;
}

error_code_t im_gpio_apply_pinmux(const im_gpio_pinmux_config_t *configs,
                                  uint32_t config_count)
{
    hal_gpio_init_t gpio_init;
    error_code_t ret;
    error_code_t rollback_ret;
    uint32_t config_index;

    if (config_count == 0U) {
        return IM_OK;
    }
    if (configs == NULL) {
        return IM_ERR_INVALID_PARAM;
    }

    for (config_index = 0U; config_index < config_count; config_index++) {
        if (configs[config_index].owner == NULL ||
            configs[config_index].owner[0] == '\0' ||
            !im_gpio_pin_config_is_valid(&configs[config_index].pin)) {
            return IM_ERR_INVALID_PARAM;
        }
    }

    for (config_index = 0U; config_index < config_count; config_index++) {
        im_gpio_build_hal_init(&configs[config_index].pin, &gpio_init);

        ret = hal_gpio_request_pin(gpio_init.gpiox,
                                   gpio_init.pin_mask,
                                   configs[config_index].owner);
        if (ret != IM_OK) {
            rollback_ret = im_gpio_rollback_pinmux(configs, config_index);
            return rollback_ret != IM_OK ? rollback_ret : ret;
        }

        ret = hal_gpio_init(&gpio_init);
        if (ret != IM_OK) {
            rollback_ret = im_gpio_rollback_pinmux(configs,
                                                   config_index + 1U);
            return rollback_ret != IM_OK ? rollback_ret : ret;
        }
    }

    return IM_OK;
}

/* Logical GPIO port count (A..E); sizes the IRQ slot table below. */
#define IM_GPIO_PORT_NUM ((uint32_t)IM_GPIO_PORT_E)

typedef struct {
    im_gpio_irq_handler_t handler;
    void *user_ctx;
    im_gpio_signal_t signal;
    im_gpio_irq_trigger_t trigger;
} im_gpio_irq_slot_t;

static im_gpio_irq_slot_t
s_im_gpio_irq_slots[IM_GPIO_PORT_NUM][IM_GPIO_PIN_COUNT];
static bool s_im_gpio_port_irq_initialized;

static im_gpio_irq_slot_t *im_gpio_get_irq_slot(const im_gpio_signal_t *signal)
{
    uint32_t port_index;

    if (signal == NULL || signal->port <= IM_GPIO_PORT_INVALID ||
        signal->port > IM_GPIO_PORT_E ||
        signal->pin_index >= IM_GPIO_PIN_COUNT) {
        return NULL;
    }

    port_index = (uint32_t)signal->port - (uint32_t)IM_GPIO_PORT_A;
    return &s_im_gpio_irq_slots[port_index][signal->pin_index];
}

static hal_gpio_irq_trigger_t im_gpio_to_hal_irq_trigger(
    im_gpio_irq_trigger_t trigger)
{
    switch (trigger) {
    case IM_GPIO_IRQ_TRIGGER_LEVEL_LOW:
        return HAL_GPIO_IRQ_TRIGGER_LEVEL_LOW;
    case IM_GPIO_IRQ_TRIGGER_LEVEL_HIGH:
        return HAL_GPIO_IRQ_TRIGGER_LEVEL_HIGH;
    case IM_GPIO_IRQ_TRIGGER_EDGE_FALLING:
        return HAL_GPIO_IRQ_TRIGGER_EDGE_FALLING;
    case IM_GPIO_IRQ_TRIGGER_EDGE_RISING:
        return HAL_GPIO_IRQ_TRIGGER_EDGE_RISING;
    case IM_GPIO_IRQ_TRIGGER_EDGE_BOTH:
        return HAL_GPIO_IRQ_TRIGGER_EDGE_BOTH;
    default:
        return HAL_GPIO_IRQ_TRIGGER_NONE;
    }
}

static uint32_t im_gpio_get_port_irq_id(im_gpio_port_t port)
{
    gpio_regs_t *gpiox = im_gpio_get_hal_port(port);

    if (gpiox == NULL) {
        return 0U;
    }

    return hal_gpio_get_port_irq_id(gpiox);
}

static void im_gpio_irq_trampoline(gpio_regs_t *gpiox,
                                   uint32_t pin_mask,
                                   bool level,
                                   void *user_ctx)
{
    im_gpio_irq_slot_t *slot = (im_gpio_irq_slot_t *)user_ctx;

    (void)gpiox;
    (void)pin_mask;

    if (slot != NULL && slot->handler != NULL) {
        slot->handler(&slot->signal, level, slot->user_ctx);
    }
}

static error_code_t im_gpio_port_irq_setup(im_gpio_port_t port)
{
    error_code_t ret;

    if (!s_im_gpio_port_irq_initialized) {
        ret = hal_gpio_port_irq_init();
        if (ret != IM_OK && ret != IM_ERR_ALREADY_REGISTERED) {
            return ret;
        }
        s_im_gpio_port_irq_initialized = true;
    }

    return sys_irq_enable(im_gpio_get_port_irq_id(port));
}

error_code_t im_gpio_signal_irq_port_enable(const im_gpio_signal_t *signal)
{
    if (signal == NULL || signal->port <= IM_GPIO_PORT_INVALID ||
        signal->port > IM_GPIO_PORT_E ||
        signal->pin_index >= IM_GPIO_PIN_COUNT) {
        return IM_ERR_INVALID_PARAM;
    }

    return im_gpio_port_irq_setup(signal->port);
}

error_code_t im_gpio_signal_irq_register(const im_gpio_signal_t *signal,
                                         im_gpio_irq_trigger_t trigger,
                                         im_gpio_irq_handler_t handler,
                                         void *user_ctx)
{
    hal_gpio_irq_trigger_t hal_trigger;
    im_gpio_irq_slot_t *slot;
    gpio_regs_t *gpiox;
    uint32_t pin_mask;
    error_code_t ret;

    if (signal == NULL || handler == NULL ||
        signal->pin_index >= IM_GPIO_PIN_COUNT) {
        return IM_ERR_INVALID_PARAM;
    }

    hal_trigger = im_gpio_to_hal_irq_trigger(trigger);
    if (hal_trigger == HAL_GPIO_IRQ_TRIGGER_NONE) {
        return IM_ERR_INVALID_PARAM;
    }

    gpiox = im_gpio_get_hal_port(signal->port);
    pin_mask = im_gpio_get_pin_mask(signal->pin_index);
    slot = im_gpio_get_irq_slot(signal);
    if (gpiox == NULL || slot == NULL ||
        !hal_gpio_is_pin_valid(gpiox, pin_mask)) {
        return IM_ERR_INVALID_PARAM;
    }
    if (slot->handler != NULL) {
        return IM_ERR_ALREADY_REGISTERED;
    }

    ret = im_gpio_port_irq_setup(signal->port);
    if (ret != IM_OK) {
        return ret;
    }

    ret = hal_gpio_register_irq_callback(gpiox, pin_mask,
                                         im_gpio_irq_trampoline, slot);
    if (ret != IM_OK) {
        return ret;
    }

    slot->signal = *signal;
    slot->handler = handler;
    slot->user_ctx = user_ctx;
    slot->trigger = trigger;

    ret = hal_gpio_enable_irq(gpiox, pin_mask, hal_trigger);
    if (ret != IM_OK) {
        (void)hal_gpio_register_irq_callback(gpiox, pin_mask, NULL, NULL);
        slot->handler = NULL;
        slot->user_ctx = NULL;
    }

    return ret;
}

error_code_t im_gpio_signal_irq_enable(const im_gpio_signal_t *signal)
{
    im_gpio_irq_slot_t *slot = im_gpio_get_irq_slot(signal);
    gpio_regs_t *gpiox;
    uint32_t pin_mask;

    if (slot == NULL) {
        return IM_ERR_INVALID_PARAM;
    }
    if (slot->handler == NULL) {
        return IM_ERR_NOT_READY;
    }

    gpiox = im_gpio_get_hal_port(signal->port);
    pin_mask = im_gpio_get_pin_mask(signal->pin_index);
    if (gpiox == NULL) {
        return IM_ERR_INVALID_PARAM;
    }

    return hal_gpio_enable_irq(gpiox, pin_mask,
                               im_gpio_to_hal_irq_trigger(slot->trigger));
}

error_code_t im_gpio_signal_irq_disable(const im_gpio_signal_t *signal)
{
    im_gpio_irq_slot_t *slot = im_gpio_get_irq_slot(signal);
    gpio_regs_t *gpiox;
    uint32_t pin_mask;

    if (slot == NULL) {
        return IM_ERR_INVALID_PARAM;
    }
    if (slot->handler == NULL) {
        return IM_ERR_NOT_READY;
    }

    gpiox = im_gpio_get_hal_port(signal->port);
    pin_mask = im_gpio_get_pin_mask(signal->pin_index);
    if (gpiox == NULL) {
        return IM_ERR_INVALID_PARAM;
    }

    return hal_gpio_disable_irq(gpiox, pin_mask);
}

error_code_t im_gpio_signal_irq_unregister(const im_gpio_signal_t *signal)
{
    im_gpio_irq_slot_t *slot = im_gpio_get_irq_slot(signal);
    gpio_regs_t *gpiox;
    uint32_t pin_mask;
    error_code_t ret;

    if (slot == NULL) {
        return IM_ERR_INVALID_PARAM;
    }
    if (slot->handler == NULL) {
        return IM_ERR_NOT_READY;
    }

    gpiox = im_gpio_get_hal_port(signal->port);
    pin_mask = im_gpio_get_pin_mask(signal->pin_index);
    if (gpiox == NULL) {
        return IM_ERR_INVALID_PARAM;
    }

    ret = hal_gpio_disable_irq(gpiox, pin_mask);
    if (ret != IM_OK) {
        return ret;
    }

    ret = hal_gpio_register_irq_callback(gpiox, pin_mask, NULL, NULL);
    if (ret != IM_OK) {
        return ret;
    }

    slot->handler = NULL;
    slot->user_ctx = NULL;
    slot->trigger = IM_GPIO_IRQ_TRIGGER_NONE;

    return IM_OK;
}
