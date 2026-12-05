#include "hal_gpio.h"

#include <inttypes.h>

#include "im_check.h"
#include "im_debug.h"
#include "im_irq.h"
#include "im_log.h"
#include "v1_cpu.h"

typedef struct {
    hal_gpio_irq_callback_t callback;
    void *user_ctx;
    hal_gpio_irq_trigger_t trigger;
    bool is_enabled;
} hal_gpio_irq_context_t;

typedef struct {
    hal_gpio_irq_callback_t callback;
    void *user_ctx;
    hal_gpio_irq_trigger_t trigger;
    bool is_enabled;
} hal_gpio_irq_snapshot_t;

typedef struct {
    hal_gpio_irq_context_t irq_contexts[HAL_GPIO_PINS_PER_PORT];
    uint32_t local_irq_enabled_mask;
    uint32_t pin_requested_mask;
    /*
     * Borrowed owner-name pointers. Callers must keep storage valid until
     * release; do not pass stack/local buffers or other transient data.
     */
    const char *pin_owner_names[HAL_GPIO_PINS_PER_PORT];
} hal_gpio_port_state_t;

static hal_gpio_port_state_t s_hal_gpio_state_a;
static hal_gpio_port_state_t s_hal_gpio_state_b;
static hal_gpio_port_state_t s_hal_gpio_state_c;
static hal_gpio_port_state_t s_hal_gpio_state_d;
static hal_gpio_port_state_t s_hal_gpio_state_e;

static uintptr_t hal_gpio_lock(void)
{
    return v1_cpu_irq_save();
}

static void hal_gpio_unlock(uintptr_t irq_state)
{
    v1_cpu_irq_restore(irq_state);
}

static hal_gpio_port_state_t *hal_gpio_get_port_state(const gpio_regs_t *gpiox)
{
    if (gpiox == GPIOA) {
        return &s_hal_gpio_state_a;
    }
    if (gpiox == GPIOB) {
        return &s_hal_gpio_state_b;
    }
    if (gpiox == GPIOC) {
        return &s_hal_gpio_state_c;
    }
    if (gpiox == GPIOD) {
        return &s_hal_gpio_state_d;
    }
    if (gpiox == GPIOE) {
        return &s_hal_gpio_state_e;
    }

    return NULL;
}

static bool hal_gpio_supports_pad_attributes(const gpio_regs_t *gpiox)
{
    return hal_gpio_get_port_state(gpiox) != NULL && (gpiox != GPIOE);
}

static bool hal_gpio_supports_drive_strength(const gpio_regs_t *gpiox)
{
    return hal_gpio_supports_pad_attributes(gpiox);
}

static bool hal_gpio_supports_slew_rate(const gpio_regs_t *gpiox)
{
    return hal_gpio_supports_pad_attributes(gpiox);
}

static bool hal_gpio_supports_schmitt(const gpio_regs_t *gpiox)
{
    return hal_gpio_supports_pad_attributes(gpiox);
}

static bool hal_gpio_port_pin_is_valid(const gpio_regs_t *gpiox, uint32_t pin_index)
{
    return (hal_gpio_get_port_state(gpiox) != NULL) &&
           (pin_index < HAL_GPIO_PINS_PER_PORT);
}

static hal_gpio_irq_context_t *hal_gpio_get_irq_context(const gpio_regs_t *gpiox,
                                                        uint32_t pin_index)
{
    hal_gpio_port_state_t *port_state;

    if (!hal_gpio_port_pin_is_valid(gpiox, pin_index)) {
        return NULL;
    }

    port_state = hal_gpio_get_port_state(gpiox);
    if (port_state == NULL) {
        return NULL;
    }

    return &port_state->irq_contexts[pin_index];
}

static uint32_t hal_gpio_pin_bit(uint32_t pin_index)
{
    return (uint32_t)1U << pin_index;
}

static uint32_t hal_gpio_get_local_irq_enabled_mask(const gpio_regs_t *gpiox)
{
    hal_gpio_port_state_t *port_state;
    uintptr_t irq_state;
    uint32_t enabled_mask;

    port_state = hal_gpio_get_port_state(gpiox);
    if (port_state == NULL) {
        return 0U;
    }

    irq_state = hal_gpio_lock();

    enabled_mask = port_state->local_irq_enabled_mask;

    hal_gpio_unlock(irq_state);

    return enabled_mask;
}

static bool hal_gpio_pin_mask_is_valid(const gpio_regs_t *gpiox,
                                       uint32_t pin_mask)
{
    return ll_gpio_is_instance(gpiox) &&
           (hal_gpio_get_port_state(gpiox) != NULL) &&
           (pin_mask != 0U);
}

static bool hal_gpio_single_pin_mask_is_valid(const gpio_regs_t *gpiox,
                                              uint32_t pin_mask)
{
    return hal_gpio_pin_mask_is_valid(gpiox, pin_mask) &&
           ll_gpio_is_single_pin_mask(pin_mask);
}

static uint32_t hal_gpio_get_single_pin_index(uint32_t pin_mask)
{
    uint32_t pin_index;

    pin_index = 0U;
    while ((pin_mask & 1U) == 0U) {
        pin_mask >>= 1U;
        pin_index++;
    }

    return pin_index;
}

static void hal_gpio_get_port_state_and_pin_index(
    const gpio_regs_t *gpiox,
    uint32_t pin_mask,
    hal_gpio_port_state_t **port_state_out,
    uint32_t *pin_index_out)
{
    *port_state_out = hal_gpio_get_port_state(gpiox);
    *pin_index_out = hal_gpio_get_single_pin_index(pin_mask);
}

static bool hal_gpio_mode_is_valid(hal_gpio_mode_t mode)
{
    switch (mode) {
    case HAL_GPIO_FUNCTION_0:
    case HAL_GPIO_FUNCTION_1:
    case HAL_GPIO_FUNCTION_2:
    case HAL_GPIO_FUNCTION_3:
    case HAL_GPIO_FUNCTION_OUTPUT_LOW:
    case HAL_GPIO_FUNCTION_OUTPUT_HIGH:
    case HAL_GPIO_FUNCTION_INPUT:
        return true;
    default:
        return false;
    }
}

static bool hal_gpio_pull_is_valid(hal_gpio_pull_t pull)
{
    switch (pull) {
    case HAL_GPIO_PULL_NONE:
    case HAL_GPIO_PULL_UP:
    case HAL_GPIO_PULL_DOWN:
        return true;
    default:
        return false;
    }
}

static bool hal_gpio_drive_strength_is_valid(
    hal_gpio_drive_strength_t drive_strength)
{
    switch (drive_strength) {
    case HAL_GPIO_DRIVE_STRENGTH_10MA:
    case HAL_GPIO_DRIVE_STRENGTH_20MA:
    case HAL_GPIO_DRIVE_STRENGTH_30MA:
    case HAL_GPIO_DRIVE_STRENGTH_40MA:
        return true;
    default:
        return false;
    }
}

static bool hal_gpio_speed_is_valid(hal_gpio_speed_t speed)
{
    switch (speed) {
    case HAL_GPIO_SPEED_LOW:
    case HAL_GPIO_SPEED_HIGH:
        return true;
    default:
        return false;
    }
}

static bool hal_gpio_irq_trigger_is_valid(hal_gpio_irq_trigger_t trigger)
{
    switch (trigger) {
    case HAL_GPIO_IRQ_TRIGGER_NONE:
    case HAL_GPIO_IRQ_TRIGGER_LEVEL_LOW:
    case HAL_GPIO_IRQ_TRIGGER_LEVEL_HIGH:
    case HAL_GPIO_IRQ_TRIGGER_EDGE_FALLING:
    case HAL_GPIO_IRQ_TRIGGER_EDGE_RISING:
    case HAL_GPIO_IRQ_TRIGGER_EDGE_BOTH:
        return true;
    default:
        return false;
    }
}

bool hal_gpio_is_pin_valid(const gpio_regs_t *gpiox, uint32_t pin_mask)
{
    return hal_gpio_single_pin_mask_is_valid(gpiox, pin_mask);
}

gpio_regs_t *hal_gpio_get_port(hal_gpio_port_t port)
{
    switch (port) {
    case HAL_GPIO_PORT_A:
        return GPIOA;
    case HAL_GPIO_PORT_B:
        return GPIOB;
    case HAL_GPIO_PORT_C:
        return GPIOC;
    case HAL_GPIO_PORT_D:
        return GPIOD;
    case HAL_GPIO_PORT_E:
        return GPIOE;
    default:
        return NULL;
    }
}

error_code_t hal_gpio_get_alternate_function_mode(uint32_t function,
                                                  hal_gpio_mode_t *mode_out)
{
    if (mode_out == NULL) {
        return IM_ERR_INVALID_PARAM;
    }
    if (function > (uint32_t)HAL_GPIO_FUNCTION_3) {
        return IM_ERR_UNSUPPORTED;
    }

    *mode_out = (hal_gpio_mode_t)function;
    return IM_OK;
}

uint32_t hal_gpio_get_port_irq_id(const gpio_regs_t *gpiox)
{
    if (gpiox == GPIOA) {
        return (uint32_t)IRQ_GPIOA;
    }
    if (gpiox == GPIOB) {
        return (uint32_t)IRQ_GPIOB;
    }
    if (gpiox == GPIOC) {
        return (uint32_t)IRQ_GPIOC;
    }
    if (gpiox == GPIOD) {
        return (uint32_t)IRQ_GPIOD;
    }
    if (gpiox == GPIOE) {
        return (uint32_t)IRQ_GPIOE;
    }

    return 0U;
}

static uint32_t hal_gpio_find_first_pending_pin(uint32_t pending_mask)
{
    uint32_t pin_index;

    for (pin_index = 0U; pin_index < HAL_GPIO_PINS_PER_PORT; pin_index++) {
        if ((pending_mask & hal_gpio_pin_bit(pin_index)) != 0U) {
            return pin_index;
        }
    }

    return HAL_GPIO_PINS_PER_PORT;
}

static void hal_gpio_begin_shadow_update(gpio_regs_t *gpiox)
{
    ll_gpio_enable_shadow(gpiox);
}

static void hal_gpio_finish_shadow_update(gpio_regs_t *gpiox)
{
    ll_gpio_trigger_shadow_update(gpiox);
    ll_gpio_disable_shadow(gpiox);
}

static void hal_gpio_cancel_shadow_update(gpio_regs_t *gpiox)
{
    ll_gpio_disable_shadow(gpiox);
}

static error_code_t hal_gpio_complete_shadow_update(gpio_regs_t *gpiox,
                                                    error_code_t ret)
{
    if (ret != IM_OK) {
        hal_gpio_cancel_shadow_update(gpiox);
        return ret;
    }

    hal_gpio_finish_shadow_update(gpiox);
    return IM_OK;
}

static void hal_gpio_mark_irq_disabled(const gpio_regs_t *gpiox,
                                       uint32_t pin_index,
                                       bool clear_callback)
{
    hal_gpio_irq_context_t *irq_context;
    hal_gpio_port_state_t *port_state;
    uintptr_t irq_state;

    port_state = hal_gpio_get_port_state(gpiox);
    if (port_state == NULL) {
        return;
    }

    irq_context = hal_gpio_get_irq_context(gpiox, pin_index);
    if (irq_context == NULL) {
        return;
    }

    irq_state = hal_gpio_lock();

    irq_context->trigger = HAL_GPIO_IRQ_TRIGGER_NONE;
    irq_context->is_enabled = false;
    port_state->local_irq_enabled_mask &= ~hal_gpio_pin_bit(pin_index);
    if (clear_callback) {
        irq_context->callback = NULL;
        irq_context->user_ctx = NULL;
    }

    hal_gpio_unlock(irq_state);
}

static void hal_gpio_mark_irq_disabled_mask(const gpio_regs_t *gpiox,
                                            uint32_t pin_mask,
                                            bool clear_callback)
{
    uint32_t pin_index;

    for (pin_index = 0U; pin_index < HAL_GPIO_PINS_PER_PORT; pin_index++) {
        if ((pin_mask & hal_gpio_pin_bit(pin_index)) != 0U) {
            hal_gpio_mark_irq_disabled(gpiox, pin_index, clear_callback);
        }
    }
}

static error_code_t hal_gpio_apply_pin_function_bits(gpio_regs_t *gpiox,
                                                     uint32_t pin_mask,
                                                     hal_gpio_mode_t function)
{
    ll_gpio_disable_interrupt_select(gpiox, pin_mask);

    switch (function) {
    case HAL_GPIO_FUNCTION_0:
        ll_gpio_clear_pin_mask(gpiox, pin_mask);
        ll_gpio_clear_pattern_1(gpiox, pin_mask);
        ll_gpio_clear_pattern_0(gpiox, pin_mask);
        return IM_OK;
    case HAL_GPIO_FUNCTION_1:
        ll_gpio_clear_pin_mask(gpiox, pin_mask);
        ll_gpio_clear_pattern_1(gpiox, pin_mask);
        ll_gpio_set_pattern_0(gpiox, pin_mask);
        return IM_OK;
    case HAL_GPIO_FUNCTION_2:
        ll_gpio_clear_pin_mask(gpiox, pin_mask);
        ll_gpio_set_pattern_1(gpiox, pin_mask);
        ll_gpio_clear_pattern_0(gpiox, pin_mask);
        return IM_OK;
    case HAL_GPIO_FUNCTION_3:
        ll_gpio_clear_pin_mask(gpiox, pin_mask);
        ll_gpio_set_pattern_1(gpiox, pin_mask);
        ll_gpio_set_pattern_0(gpiox, pin_mask);
        return IM_OK;
    case HAL_GPIO_FUNCTION_OUTPUT_LOW:
        ll_gpio_set_pin_mask(gpiox, pin_mask);
        ll_gpio_clear_pattern_1(gpiox, pin_mask);
        ll_gpio_clear_pattern_0(gpiox, pin_mask);
        return IM_OK;
    case HAL_GPIO_FUNCTION_OUTPUT_HIGH:
        ll_gpio_set_pin_mask(gpiox, pin_mask);
        ll_gpio_clear_pattern_1(gpiox, pin_mask);
        ll_gpio_set_pattern_0(gpiox, pin_mask);
        return IM_OK;
    case HAL_GPIO_FUNCTION_INPUT:
        ll_gpio_set_pin_mask(gpiox, pin_mask);
        ll_gpio_set_pattern_1(gpiox, pin_mask);
        ll_gpio_clear_pattern_0(gpiox, pin_mask);
        return IM_OK;
    default:
        return IM_ERR_INVALID_PARAM;
    }
}

static error_code_t hal_gpio_decode_function_state(
    bool interrupt_selected,
    bool is_masked,
    bool pattern1_set,
    bool pattern0_set,
    hal_gpio_pin_function_state_t *state_out)
{
    state_out->is_interrupt = interrupt_selected;
    state_out->interrupt_masked = interrupt_selected && is_masked;

    if (interrupt_selected) {
        state_out->function = HAL_GPIO_FUNCTION_INPUT;
        return IM_OK;
    }

    if (!is_masked) {
        if (!pattern1_set && !pattern0_set) {
            state_out->function = HAL_GPIO_FUNCTION_0;
        } else if (!pattern1_set && pattern0_set) {
            state_out->function = HAL_GPIO_FUNCTION_1;
        } else if (pattern1_set && !pattern0_set) {
            state_out->function = HAL_GPIO_FUNCTION_2;
        } else {
            state_out->function = HAL_GPIO_FUNCTION_3;
        }
        return IM_OK;
    }

    if (!pattern1_set && !pattern0_set) {
        state_out->function = HAL_GPIO_FUNCTION_OUTPUT_LOW;
        return IM_OK;
    }
    if (!pattern1_set && pattern0_set) {
        state_out->function = HAL_GPIO_FUNCTION_OUTPUT_HIGH;
        return IM_OK;
    }
    if (pattern1_set && !pattern0_set) {
        state_out->function = HAL_GPIO_FUNCTION_INPUT;
        return IM_OK;
    }

    return IM_ERR_UNSUPPORTED;
}

static bool hal_gpio_pin_mask_is_output(const gpio_regs_t *gpiox,
                                        uint32_t pin_mask)
{
    uint32_t int_bits;
    uint32_t mask_bits;
    uint32_t pat1_bits;

    int_bits = ll_gpio_get_interrupt_select(gpiox);
    mask_bits = ll_gpio_get_pin_mask_bits(gpiox);
    pat1_bits = ll_gpio_get_pattern_1_bits(gpiox);

    return ((int_bits & pin_mask) == 0U) &&
           ((mask_bits & pin_mask) == pin_mask) &&
           ((pat1_bits & pin_mask) == 0U);
}

static error_code_t hal_gpio_apply_pull_mode(gpio_regs_t *gpiox,
                                             uint32_t pin_mask,
                                             hal_gpio_pull_t pull_mode)
{
    switch (pull_mode) {
    case HAL_GPIO_PULL_NONE:
        ll_gpio_disable_pull_up(gpiox, pin_mask);
        ll_gpio_disable_pull_down(gpiox, pin_mask);
        return IM_OK;
    case HAL_GPIO_PULL_UP:
        ll_gpio_disable_pull_down(gpiox, pin_mask);
        ll_gpio_enable_pull_up(gpiox, pin_mask);
        return IM_OK;
    case HAL_GPIO_PULL_DOWN:
        ll_gpio_disable_pull_up(gpiox, pin_mask);
        ll_gpio_enable_pull_down(gpiox, pin_mask);
        return IM_OK;
    default:
        return IM_ERR_INVALID_PARAM;
    }
}

static error_code_t hal_gpio_apply_drive_strength(gpio_regs_t *gpiox,
                                                  uint32_t pin_mask,
                                                  hal_gpio_drive_strength_t drive_strength)
{
    switch (drive_strength) {
    case HAL_GPIO_DRIVE_STRENGTH_10MA:
        ll_gpio_disable_drive_strength_bit_1(gpiox, pin_mask);
        ll_gpio_disable_drive_strength_bit_0(gpiox, pin_mask);
        return IM_OK;
    case HAL_GPIO_DRIVE_STRENGTH_20MA:
        ll_gpio_disable_drive_strength_bit_1(gpiox, pin_mask);
        ll_gpio_enable_drive_strength_bit_0(gpiox, pin_mask);
        return IM_OK;
    case HAL_GPIO_DRIVE_STRENGTH_30MA:
        ll_gpio_enable_drive_strength_bit_1(gpiox, pin_mask);
        ll_gpio_disable_drive_strength_bit_0(gpiox, pin_mask);
        return IM_OK;
    case HAL_GPIO_DRIVE_STRENGTH_40MA:
        ll_gpio_enable_drive_strength_bit_1(gpiox, pin_mask);
        ll_gpio_enable_drive_strength_bit_0(gpiox, pin_mask);
        return IM_OK;
    default:
        return IM_ERR_INVALID_PARAM;
    }
}

static error_code_t hal_gpio_apply_slew_rate(gpio_regs_t *gpiox,
                                             uint32_t pin_mask,
                                             hal_gpio_speed_t slew_rate)
{
    switch (slew_rate) {
    case HAL_GPIO_SPEED_LOW:
        ll_gpio_set_slew_rate_slow(gpiox, pin_mask);
        return IM_OK;
    case HAL_GPIO_SPEED_HIGH:
        ll_gpio_set_slew_rate_fast(gpiox, pin_mask);
        return IM_OK;
    default:
        return IM_ERR_INVALID_PARAM;
    }
}

static error_code_t hal_gpio_apply_schmitt(gpio_regs_t *gpiox,
                                           uint32_t pin_mask,
                                           bool is_enabled)
{
    if (is_enabled) {
        ll_gpio_enable_schmitt(gpiox, pin_mask);
    } else {
        ll_gpio_disable_schmitt(gpiox, pin_mask);
    }

    return IM_OK;
}

static error_code_t hal_gpio_configure_irq_mode(gpio_regs_t *gpiox,
                                                uint32_t pin_mask,
                                                hal_gpio_irq_trigger_t trigger)
{
    ll_gpio_enable_interrupt_select(gpiox, pin_mask);
    ll_gpio_set_pin_mask(gpiox, pin_mask);

    switch (trigger) {
    case HAL_GPIO_IRQ_TRIGGER_LEVEL_LOW:
        ll_gpio_clear_pattern_1(gpiox, pin_mask);
        ll_gpio_clear_pattern_0(gpiox, pin_mask);
        return IM_OK;
    case HAL_GPIO_IRQ_TRIGGER_LEVEL_HIGH:
        ll_gpio_clear_pattern_1(gpiox, pin_mask);
        ll_gpio_set_pattern_0(gpiox, pin_mask);
        return IM_OK;
    case HAL_GPIO_IRQ_TRIGGER_EDGE_FALLING:
        ll_gpio_set_pattern_1(gpiox, pin_mask);
        ll_gpio_clear_pattern_0(gpiox, pin_mask);
        return IM_OK;
    case HAL_GPIO_IRQ_TRIGGER_EDGE_RISING:
    case HAL_GPIO_IRQ_TRIGGER_EDGE_BOTH:
        ll_gpio_set_pattern_1(gpiox, pin_mask);
        ll_gpio_set_pattern_0(gpiox, pin_mask);
        return IM_OK;
    default:
        return IM_ERR_INVALID_PARAM;
    }
}

static uint32_t hal_gpio_get_pending_irq_mask(gpio_regs_t *gpiox)
{
    return ll_gpio_get_interrupt_flags(gpiox) &
           ~ll_gpio_get_interrupt_mask(gpiox) &
           hal_gpio_get_local_irq_enabled_mask(gpiox);
}

static bool hal_gpio_port_irq_matches(uint32_t irq_id, const gpio_regs_t *gpiox)
{
    return ((irq_id == (uint32_t)IRQ_GPIOA) && (gpiox == GPIOA)) ||
           ((irq_id == (uint32_t)IRQ_GPIOB) && (gpiox == GPIOB)) ||
           ((irq_id == (uint32_t)IRQ_GPIOC) && (gpiox == GPIOC)) ||
           ((irq_id == (uint32_t)IRQ_GPIOD) && (gpiox == GPIOD)) ||
           ((irq_id == (uint32_t)IRQ_GPIOE) && (gpiox == GPIOE));
}

error_code_t hal_gpio_port_irq_init(void)
{
    error_code_t ret;

    ret = sys_irq_request((uint32_t)IRQ_GPIOA,
                         hal_gpio_irq_handler,
                         "GPIOA",
                         GPIOA);
    if (ret != IM_OK) {
        return ret;
    }

    ret = sys_irq_request((uint32_t)IRQ_GPIOB,
                         hal_gpio_irq_handler,
                         "GPIOB",
                         GPIOB);
    if (ret != IM_OK) {
        return ret;
    }

    ret = sys_irq_request((uint32_t)IRQ_GPIOC,
                         hal_gpio_irq_handler,
                         "GPIOC",
                         GPIOC);
    if (ret != IM_OK) {
        return ret;
    }

    ret = sys_irq_request((uint32_t)IRQ_GPIOD,
                         hal_gpio_irq_handler,
                         "GPIOD",
                         GPIOD);
    if (ret != IM_OK) {
        return ret;
    }

    return sys_irq_request((uint32_t)IRQ_GPIOE,
                          hal_gpio_irq_handler,
                          "GPIOE",
                          GPIOE);
}

#if CONFIG_SDK_ENABLE_DEBUG_HELPERS
#define HAL_GPIO_FUNCTION_NAME_WIDTH        11U
#define HAL_GPIO_FUNCTION_NAME_BUFFER_SIZE  (HAL_GPIO_FUNCTION_NAME_WIDTH + 1U)

static const char *hal_gpio_get_port_name(const gpio_regs_t *gpiox)
{
    if (gpiox == GPIOA) {
        return "GPIOA";
    }
    if (gpiox == GPIOB) {
        return "GPIOB";
    }
    if (gpiox == GPIOC) {
        return "GPIOC";
    }
    if (gpiox == GPIOD) {
        return "GPIOD";
    }
    if (gpiox == GPIOE) {
        return "GPIOE";
    }

    return "GPIO?";
}

static const char *hal_gpio_decode_pin_function_name(bool interrupt_selected,
                                                     bool is_masked,
                                                     bool pattern1_set,
                                                     bool pattern0_set)
{
    if (interrupt_selected) {
        if (!pattern1_set && !pattern0_set) {
            return "IRQ_LV_LOW";
        }
        if (!pattern1_set && pattern0_set) {
            return "IRQ_LV_HIGH";
        }
        if (pattern1_set && !pattern0_set) {
            return "IRQ_EDGE_F";
        }
        return "IRQ_EDGE_R";
    }

    if (!is_masked) {
        if (!pattern1_set && !pattern0_set) {
            return "FUNC0";
        }
        if (!pattern1_set && pattern0_set) {
            return "FUNC1";
        }
        if (pattern1_set && !pattern0_set) {
            return "FUNC2";
        }
        return "FUNC3";
    }

    if (!pattern1_set && !pattern0_set) {
        return "GPIO_OUT0";
    }
    if (!pattern1_set && pattern0_set) {
        return "GPIO_OUT1";
    }
    if (pattern1_set && !pattern0_set) {
        return "GPIO_IN";
    }

    return "GPIO_RSVD";
}

static const char *hal_gpio_decode_pin_function_name_from_regs(uint32_t int_bits,
                                                               uint32_t mask_bits,
                                                               uint32_t pat1_bits,
                                                               uint32_t pat0_bits,
                                                               uint32_t pin_index)
{
    uint32_t pin_mask;

    pin_mask = hal_gpio_pin_bit(pin_index);
    return hal_gpio_decode_pin_function_name(
        (int_bits & pin_mask) != 0U,
        (mask_bits & pin_mask) != 0U,
        (pat1_bits & pin_mask) != 0U,
        (pat0_bits & pin_mask) != 0U);
}

static void hal_gpio_format_function_name(char *buffer,
                                          size_t buffer_size,
                                          const char *function_name)
{
    size_t index;

    if (buffer == NULL || buffer_size == 0U) {
        return;
    }

    if (function_name == NULL) {
        function_name = "NULL";
    }

    index = 0U;
    while ((function_name[index] != '\0') &&
           (index < HAL_GPIO_FUNCTION_NAME_WIDTH) &&
           (index + 1U < buffer_size)) {
        buffer[index] = function_name[index];
        index++;
    }

    while ((index + 1U < buffer_size) &&
           (index < HAL_GPIO_FUNCTION_NAME_WIDTH)) {
        buffer[index] = ' ';
        index++;
    }

    buffer[index] = '\0';
}

static void hal_gpio_dump_port_functions(gpio_regs_t *gpiox)
{
    uint32_t int_bits;
    uint32_t mask_bits;
    uint32_t pat1_bits;
    uint32_t pat0_bits;
    uint32_t group_start;

    int_bits = ll_gpio_get_interrupt_select(gpiox);
    mask_bits = ll_gpio_get_pin_mask_bits(gpiox);
    pat1_bits = ll_gpio_get_pattern_1_bits(gpiox);
    pat0_bits = ll_gpio_get_pattern_0_bits(gpiox);

    IM_LOGI("%s function dump:", hal_gpio_get_port_name(gpiox));

    for (group_start = 0U;
         group_start < HAL_GPIO_PINS_PER_PORT;
         group_start += 8U) {
        uint32_t pin_index;
        char pin0[HAL_GPIO_FUNCTION_NAME_BUFFER_SIZE];
        char pin1[HAL_GPIO_FUNCTION_NAME_BUFFER_SIZE];
        char pin2[HAL_GPIO_FUNCTION_NAME_BUFFER_SIZE];
        char pin3[HAL_GPIO_FUNCTION_NAME_BUFFER_SIZE];
        char pin4[HAL_GPIO_FUNCTION_NAME_BUFFER_SIZE];
        char pin5[HAL_GPIO_FUNCTION_NAME_BUFFER_SIZE];
        char pin6[HAL_GPIO_FUNCTION_NAME_BUFFER_SIZE];
        char pin7[HAL_GPIO_FUNCTION_NAME_BUFFER_SIZE];

        pin_index = group_start + 0U;
        hal_gpio_format_function_name(
            pin0,
            sizeof(pin0),
            hal_gpio_decode_pin_function_name_from_regs(
                int_bits, mask_bits, pat1_bits, pat0_bits, pin_index));
        pin_index = group_start + 1U;
        hal_gpio_format_function_name(
            pin1,
            sizeof(pin1),
            hal_gpio_decode_pin_function_name_from_regs(
                int_bits, mask_bits, pat1_bits, pat0_bits, pin_index));
        pin_index = group_start + 2U;
        hal_gpio_format_function_name(
            pin2,
            sizeof(pin2),
            hal_gpio_decode_pin_function_name_from_regs(
                int_bits, mask_bits, pat1_bits, pat0_bits, pin_index));
        pin_index = group_start + 3U;
        hal_gpio_format_function_name(
            pin3,
            sizeof(pin3),
            hal_gpio_decode_pin_function_name_from_regs(
                int_bits, mask_bits, pat1_bits, pat0_bits, pin_index));
        pin_index = group_start + 4U;
        hal_gpio_format_function_name(
            pin4,
            sizeof(pin4),
            hal_gpio_decode_pin_function_name_from_regs(
                int_bits, mask_bits, pat1_bits, pat0_bits, pin_index));
        pin_index = group_start + 5U;
        hal_gpio_format_function_name(
            pin5,
            sizeof(pin5),
            hal_gpio_decode_pin_function_name_from_regs(
                int_bits, mask_bits, pat1_bits, pat0_bits, pin_index));
        pin_index = group_start + 6U;
        hal_gpio_format_function_name(
            pin6,
            sizeof(pin6),
            hal_gpio_decode_pin_function_name_from_regs(
                int_bits, mask_bits, pat1_bits, pat0_bits, pin_index));
        pin_index = group_start + 7U;
        hal_gpio_format_function_name(
            pin7,
            sizeof(pin7),
            hal_gpio_decode_pin_function_name_from_regs(
                int_bits, mask_bits, pat1_bits, pat0_bits, pin_index));

        IM_LOGI("  %02" PRIu32 "=%s %02" PRIu32 "=%s %02" PRIu32 "=%s %02" PRIu32 "=%s "
                "%02" PRIu32 "=%s %02" PRIu32 "=%s %02" PRIu32 "=%s %02" PRIu32 "=%s",
                group_start + 0U, pin0,
                group_start + 1U, pin1,
                group_start + 2U, pin2,
                group_start + 3U, pin3,
                group_start + 4U, pin4,
                group_start + 5U, pin5,
                group_start + 6U, pin6,
                group_start + 7U, pin7);
    }
}
#endif

static error_code_t hal_gpio_apply_init_attributes(gpio_regs_t *gpiox,
                                                   const hal_gpio_init_t *gpio_init)
{
    error_code_t ret;

    ret = hal_gpio_apply_pull_mode(gpiox,
                                   gpio_init->pin_mask,
                                   gpio_init->pull);
    if (ret != IM_OK) {
        return ret;
    }

    if (hal_gpio_supports_drive_strength(gpiox)) {
        ret = hal_gpio_apply_drive_strength(gpiox,
                                            gpio_init->pin_mask,
                                            gpio_init->drive_strength);
        if (ret != IM_OK) {
            return ret;
        }
    }

    if (hal_gpio_supports_slew_rate(gpiox)) {
        ret = hal_gpio_apply_slew_rate(gpiox,
                                       gpio_init->pin_mask,
                                       gpio_init->speed);
        if (ret != IM_OK) {
            return ret;
        }
    }

    if (hal_gpio_supports_schmitt(gpiox)) {
        ret = hal_gpio_apply_schmitt(gpiox,
                                     gpio_init->pin_mask,
                                     gpio_init->schmitt);
        if (ret != IM_OK) {
            return ret;
        }
    }

    return IM_OK;
}

void hal_gpio_struct_init(hal_gpio_init_t *gpio_init)
{
    IM_HAL_PARAM_CHECK_RETURN_VOID(gpio_init != NULL);

    gpio_init->gpiox = NULL;
    gpio_init->pin_mask = 0U;
    gpio_init->mode = HAL_GPIO_FUNCTION_INPUT;
    gpio_init->pull = HAL_GPIO_PULL_NONE;
    gpio_init->speed = HAL_GPIO_SPEED_LOW;
    gpio_init->drive_strength = HAL_GPIO_DRIVE_STRENGTH_10MA;
    gpio_init->schmitt = false;
}

static error_code_t hal_gpio_configure(const hal_gpio_init_t *gpio_init)
{
    uint32_t pin_mask;
    error_code_t ret;

    pin_mask = gpio_init->pin_mask;
    hal_gpio_begin_shadow_update(gpio_init->gpiox);
    ret = hal_gpio_apply_pin_function_bits(gpio_init->gpiox,
                                           pin_mask,
                                           gpio_init->mode);
    if (ret != IM_OK) {
        hal_gpio_cancel_shadow_update(gpio_init->gpiox);
        return ret;
    }

    ret = hal_gpio_apply_init_attributes(gpio_init->gpiox, gpio_init);
    if (ret != IM_OK) {
        hal_gpio_cancel_shadow_update(gpio_init->gpiox);
        return ret;
    }

    hal_gpio_finish_shadow_update(gpio_init->gpiox);

    hal_gpio_mark_irq_disabled_mask(gpio_init->gpiox, pin_mask, false);

    return IM_OK;
}

static error_code_t hal_gpio_restore_default(gpio_regs_t *gpiox, uint32_t pin_mask)
{
    hal_gpio_init_t gpio_init;

    hal_gpio_struct_init(&gpio_init);
    gpio_init.gpiox = gpiox;
    gpio_init.pin_mask = pin_mask;
    return hal_gpio_configure(&gpio_init);
}

error_code_t hal_gpio_init(const hal_gpio_init_t *gpio_init)
{
    IM_HAL_PARAM_CHECK(gpio_init != NULL);
    IM_HAL_PARAM_CHECK(hal_gpio_pin_mask_is_valid(gpio_init->gpiox,
                                                  gpio_init->pin_mask));
    IM_HAL_PARAM_CHECK(hal_gpio_mode_is_valid(gpio_init->mode));
    IM_HAL_PARAM_CHECK(hal_gpio_pull_is_valid(gpio_init->pull));
    IM_HAL_PARAM_CHECK(
        hal_gpio_drive_strength_is_valid(gpio_init->drive_strength));
    IM_HAL_PARAM_CHECK(hal_gpio_speed_is_valid(gpio_init->speed));

    if (!hal_gpio_supports_drive_strength(gpio_init->gpiox) &&
        (gpio_init->drive_strength != HAL_GPIO_DRIVE_STRENGTH_10MA)) {
        return IM_ERR_UNSUPPORTED;
    }

    if (!hal_gpio_supports_slew_rate(gpio_init->gpiox) &&
        (gpio_init->speed != HAL_GPIO_SPEED_LOW)) {
        return IM_ERR_UNSUPPORTED;
    }

    if (!hal_gpio_supports_schmitt(gpio_init->gpiox) && gpio_init->schmitt) {
        return IM_ERR_UNSUPPORTED;
    }

    return hal_gpio_configure(gpio_init);
}

error_code_t hal_gpio_deinit(const hal_gpio_init_t *gpio_init)
{
    IM_HAL_PARAM_CHECK(gpio_init != NULL);
    IM_HAL_PARAM_CHECK(hal_gpio_pin_mask_is_valid(gpio_init->gpiox,
                                                  gpio_init->pin_mask));

    ll_gpio_set_pin_mask(gpio_init->gpiox, gpio_init->pin_mask);
    ll_gpio_clear_interrupt_flag(gpio_init->gpiox, gpio_init->pin_mask);
    hal_gpio_mark_irq_disabled_mask(gpio_init->gpiox,
                                    gpio_init->pin_mask,
                                    true);

    return hal_gpio_restore_default(gpio_init->gpiox, gpio_init->pin_mask);
}

error_code_t hal_gpio_read_pin(const gpio_regs_t *gpiox,
                               uint32_t pin_mask,
                               hal_gpio_pin_state_t *pin_state_out)
{
    IM_HAL_PARAM_CHECK(pin_state_out != NULL);
    IM_HAL_PARAM_CHECK(hal_gpio_pin_mask_is_valid(gpiox, pin_mask));

    *pin_state_out = (ll_gpio_read_input_port(gpiox) & pin_mask) != 0U ?
                     HAL_GPIO_PIN_SET :
                     HAL_GPIO_PIN_RESET;
    return IM_OK;
}

error_code_t hal_gpio_write_pin(gpio_regs_t *gpiox,
                                uint32_t pin_mask,
                                hal_gpio_pin_state_t pin_state)
{
    IM_HAL_PARAM_CHECK(hal_gpio_pin_mask_is_valid(gpiox, pin_mask));
    IM_HAL_PARAM_CHECK((pin_state == HAL_GPIO_PIN_RESET) ||
                       (pin_state == HAL_GPIO_PIN_SET));

    if (!hal_gpio_pin_mask_is_output(gpiox, pin_mask)) {
        return IM_ERR_UNSUPPORTED;
    }

    if (pin_state == HAL_GPIO_PIN_SET) {
        ll_gpio_write_high(gpiox, pin_mask);
    } else {
        ll_gpio_write_low(gpiox, pin_mask);
    }

    return IM_OK;
}

error_code_t hal_gpio_set_direction_output(gpio_regs_t *gpiox, uint32_t pin_mask)
{
    IM_HAL_PARAM_CHECK(hal_gpio_pin_mask_is_valid(gpiox, pin_mask));

    ll_gpio_disable_interrupt_select(gpiox, pin_mask);
    ll_gpio_set_pin_mask(gpiox, pin_mask);
    ll_gpio_clear_pattern_1(gpiox, pin_mask);
    return IM_OK;
}

error_code_t hal_gpio_set_direction_input(gpio_regs_t *gpiox, uint32_t pin_mask)
{
    IM_HAL_PARAM_CHECK(hal_gpio_pin_mask_is_valid(gpiox, pin_mask));

    ll_gpio_disable_interrupt_select(gpiox, pin_mask);
    ll_gpio_set_pin_mask(gpiox, pin_mask);
    ll_gpio_clear_pattern_0(gpiox, pin_mask);
    ll_gpio_set_pattern_1(gpiox, pin_mask);
    return IM_OK;
}

error_code_t hal_gpio_toggle_pin(gpio_regs_t *gpiox, uint32_t pin_mask)
{
    uint32_t current_level;
    uint32_t set_mask;
    uint32_t clear_mask;

    IM_HAL_PARAM_CHECK(hal_gpio_pin_mask_is_valid(gpiox, pin_mask));

    if (!hal_gpio_pin_mask_is_output(gpiox, pin_mask)) {
        return IM_ERR_UNSUPPORTED;
    }

    current_level = ll_gpio_read_input_port(gpiox);
    set_mask = pin_mask & ~current_level;
    clear_mask = pin_mask & current_level;

    if (set_mask != 0U) {
        ll_gpio_write_high(gpiox, set_mask);
    }
    if (clear_mask != 0U) {
        ll_gpio_write_low(gpiox, clear_mask);
    }

    return IM_OK;
}

error_code_t hal_gpio_request_pin(const gpio_regs_t *gpiox,
                                  uint32_t pin_mask,
                                  const char *owner_name)
{
    hal_gpio_port_state_t *port_state;
    uint32_t pin_index;
    uint32_t pin_bit;
    uintptr_t irq_state;

    IM_HAL_PARAM_CHECK(hal_gpio_single_pin_mask_is_valid(gpiox, pin_mask));
    IM_HAL_PARAM_CHECK(owner_name != NULL);
    hal_gpio_get_port_state_and_pin_index(gpiox,
                                          pin_mask,
                                          &port_state,
                                          &pin_index);
    pin_bit = hal_gpio_pin_bit(pin_index);

    irq_state = hal_gpio_lock();

    if ((port_state->pin_requested_mask & pin_bit) != 0U) {
        hal_gpio_unlock(irq_state);

        return IM_ERR_BUSY;
    }

    port_state->pin_requested_mask |= pin_bit;
    port_state->pin_owner_names[pin_index] = owner_name;

    hal_gpio_unlock(irq_state);

    return IM_OK;
}

error_code_t hal_gpio_release_pin(const gpio_regs_t *gpiox, uint32_t pin_mask)
{
    hal_gpio_port_state_t *port_state;
    uint32_t pin_index;
    uint32_t pin_bit;
    uintptr_t irq_state;

    IM_HAL_PARAM_CHECK(hal_gpio_single_pin_mask_is_valid(gpiox, pin_mask));
    hal_gpio_get_port_state_and_pin_index(gpiox,
                                          pin_mask,
                                          &port_state,
                                          &pin_index);
    pin_bit = hal_gpio_pin_bit(pin_index);

    irq_state = hal_gpio_lock();

    if ((port_state->pin_requested_mask & pin_bit) == 0U) {
        hal_gpio_unlock(irq_state);

        return IM_ERR_NOT_READY;
    }

    port_state->pin_requested_mask &= ~pin_bit;
    port_state->pin_owner_names[pin_index] = NULL;

    hal_gpio_unlock(irq_state);

    return IM_OK;
}

error_code_t hal_gpio_is_pin_requested(const gpio_regs_t *gpiox,
                                       uint32_t pin_mask,
                                       bool *is_requested_out)
{
    hal_gpio_port_state_t *port_state;
    uint32_t pin_index;
    uint32_t pin_bit;
    uintptr_t irq_state;

    IM_HAL_PARAM_CHECK(is_requested_out != NULL);
    IM_HAL_PARAM_CHECK(hal_gpio_single_pin_mask_is_valid(gpiox, pin_mask));
    hal_gpio_get_port_state_and_pin_index(gpiox,
                                          pin_mask,
                                          &port_state,
                                          &pin_index);
    pin_bit = hal_gpio_pin_bit(pin_index);

    irq_state = hal_gpio_lock();

    *is_requested_out = (port_state->pin_requested_mask & pin_bit) != 0U;

    hal_gpio_unlock(irq_state);

    return IM_OK;
}

error_code_t hal_gpio_get_pin_owner_name(const gpio_regs_t *gpiox,
                                         uint32_t pin_mask,
                                         const char **owner_name_out)
{
    hal_gpio_port_state_t *port_state;
    uint32_t pin_index;
    uint32_t pin_bit;
    uintptr_t irq_state;

    IM_HAL_PARAM_CHECK(owner_name_out != NULL);
    IM_HAL_PARAM_CHECK(hal_gpio_single_pin_mask_is_valid(gpiox, pin_mask));
    hal_gpio_get_port_state_and_pin_index(gpiox,
                                          pin_mask,
                                          &port_state,
                                          &pin_index);
    pin_bit = hal_gpio_pin_bit(pin_index);

    irq_state = hal_gpio_lock();

    if ((port_state->pin_requested_mask & pin_bit) == 0U) {
        *owner_name_out = NULL;

        hal_gpio_unlock(irq_state);

        return IM_ERR_NOT_READY;
    }

    *owner_name_out = port_state->pin_owner_names[pin_index];

    hal_gpio_unlock(irq_state);

    return IM_OK;
}

error_code_t hal_gpio_get_function_state(const gpio_regs_t *gpiox,
                                         uint32_t pin_mask,
                                         hal_gpio_pin_function_state_t *state_out)
{
    uint32_t int_bits;
    uint32_t mask_bits;
    uint32_t pat1_bits;
    uint32_t pat0_bits;
    error_code_t ret;

    IM_HAL_PARAM_CHECK(state_out != NULL);
    IM_HAL_PARAM_CHECK(hal_gpio_single_pin_mask_is_valid(gpiox, pin_mask));

    int_bits = ll_gpio_get_interrupt_select(gpiox);
    mask_bits = ll_gpio_get_pin_mask_bits(gpiox);
    pat1_bits = ll_gpio_get_pattern_1_bits(gpiox);
    pat0_bits = ll_gpio_get_pattern_0_bits(gpiox);

    ret = hal_gpio_decode_function_state((int_bits & pin_mask) != 0U,
                                         (mask_bits & pin_mask) != 0U,
                                         (pat1_bits & pin_mask) != 0U,
                                         (pat0_bits & pin_mask) != 0U,
                                         state_out);
    if (ret != IM_OK) {
        return ret;
    }

    return IM_OK;
}

error_code_t hal_gpio_set_pull(gpio_regs_t *gpiox,
                               uint32_t pin_mask,
                               hal_gpio_pull_t pull)
{
    error_code_t ret;

    IM_HAL_PARAM_CHECK(hal_gpio_pin_mask_is_valid(gpiox, pin_mask));
    IM_HAL_PARAM_CHECK(hal_gpio_pull_is_valid(pull));

    hal_gpio_begin_shadow_update(gpiox);
    ret = hal_gpio_apply_pull_mode(gpiox, pin_mask, pull);
    return hal_gpio_complete_shadow_update(gpiox, ret);
}

error_code_t hal_gpio_get_pull(const gpio_regs_t *gpiox,
                               uint32_t pin_mask,
                               hal_gpio_pull_t *pull_out)
{
    bool pull_up_enabled;
    bool pull_down_enabled;

    IM_HAL_PARAM_CHECK(pull_out != NULL);
    IM_HAL_PARAM_CHECK(hal_gpio_single_pin_mask_is_valid(gpiox, pin_mask));

    pull_up_enabled = (ll_gpio_get_pull_up_bits(gpiox) & pin_mask) != 0U;
    pull_down_enabled = (ll_gpio_get_pull_down_bits(gpiox) & pin_mask) != 0U;

    if (pull_up_enabled && pull_down_enabled) {
        return IM_ERR_UNSUPPORTED;
    }
    if (pull_up_enabled) {
        *pull_out = HAL_GPIO_PULL_UP;
    } else if (pull_down_enabled) {
        *pull_out = HAL_GPIO_PULL_DOWN;
    } else {
        *pull_out = HAL_GPIO_PULL_NONE;
    }

    return IM_OK;
}

error_code_t hal_gpio_set_drive_strength(gpio_regs_t *gpiox,
                                         uint32_t pin_mask,
                                         hal_gpio_drive_strength_t drive_strength)
{
    error_code_t ret;

    IM_HAL_PARAM_CHECK(hal_gpio_pin_mask_is_valid(gpiox, pin_mask));
    IM_HAL_PARAM_CHECK(hal_gpio_drive_strength_is_valid(drive_strength));
    IM_HAL_PARAM_CHECK_RETURN(hal_gpio_supports_drive_strength(gpiox),
                              IM_ERR_UNSUPPORTED);

    hal_gpio_begin_shadow_update(gpiox);
    ret = hal_gpio_apply_drive_strength(gpiox,
                                        pin_mask,
                                        drive_strength);
    return hal_gpio_complete_shadow_update(gpiox, ret);
}

error_code_t hal_gpio_get_drive_strength(const gpio_regs_t *gpiox,
                                         uint32_t pin_mask,
                                         hal_gpio_drive_strength_t *drive_strength_out)
{
    uint32_t value;

    IM_HAL_PARAM_CHECK(drive_strength_out != NULL);
    IM_HAL_PARAM_CHECK(hal_gpio_single_pin_mask_is_valid(gpiox, pin_mask));
    IM_HAL_PARAM_CHECK_RETURN(hal_gpio_supports_drive_strength(gpiox),
                              IM_ERR_UNSUPPORTED);

    value = (ll_gpio_get_drive_strength_bit_0_bits(gpiox) & pin_mask) != 0U ? 1U : 0U;
    value |= (ll_gpio_get_drive_strength_bit_1_bits(gpiox) & pin_mask) != 0U ? 2U : 0U;
    *drive_strength_out = (hal_gpio_drive_strength_t)value;
    return IM_OK;
}

error_code_t hal_gpio_set_speed(gpio_regs_t *gpiox,
                                uint32_t pin_mask,
                                hal_gpio_speed_t speed)
{
    error_code_t ret;

    IM_HAL_PARAM_CHECK(hal_gpio_pin_mask_is_valid(gpiox, pin_mask));
    IM_HAL_PARAM_CHECK(hal_gpio_speed_is_valid(speed));
    IM_HAL_PARAM_CHECK_RETURN(hal_gpio_supports_slew_rate(gpiox),
                              IM_ERR_UNSUPPORTED);

    hal_gpio_begin_shadow_update(gpiox);
    ret = hal_gpio_apply_slew_rate(gpiox, pin_mask, speed);
    return hal_gpio_complete_shadow_update(gpiox, ret);
}

error_code_t hal_gpio_get_speed(const gpio_regs_t *gpiox,
                                uint32_t pin_mask,
                                hal_gpio_speed_t *speed_out)
{
    IM_HAL_PARAM_CHECK(speed_out != NULL);
    IM_HAL_PARAM_CHECK(hal_gpio_single_pin_mask_is_valid(gpiox, pin_mask));
    IM_HAL_PARAM_CHECK_RETURN(hal_gpio_supports_slew_rate(gpiox),
                              IM_ERR_UNSUPPORTED);

    *speed_out = (ll_gpio_get_slew_rate_bits(gpiox) & pin_mask) != 0U ?
                 HAL_GPIO_SPEED_HIGH :
                 HAL_GPIO_SPEED_LOW;
    return IM_OK;
}

error_code_t hal_gpio_set_schmitt(gpio_regs_t *gpiox,
                                  uint32_t pin_mask,
                                  bool is_enabled)
{
    error_code_t ret;

    IM_HAL_PARAM_CHECK(hal_gpio_pin_mask_is_valid(gpiox, pin_mask));
    IM_HAL_PARAM_CHECK_RETURN(hal_gpio_supports_schmitt(gpiox),
                              IM_ERR_UNSUPPORTED);

    hal_gpio_begin_shadow_update(gpiox);
    ret = hal_gpio_apply_schmitt(gpiox, pin_mask, is_enabled);
    return hal_gpio_complete_shadow_update(gpiox, ret);
}

error_code_t hal_gpio_get_schmitt(const gpio_regs_t *gpiox,
                                  uint32_t pin_mask,
                                  bool *is_enabled_out)
{
    IM_HAL_PARAM_CHECK(is_enabled_out != NULL);
    IM_HAL_PARAM_CHECK(hal_gpio_single_pin_mask_is_valid(gpiox, pin_mask));
    IM_HAL_PARAM_CHECK_RETURN(hal_gpio_supports_schmitt(gpiox),
                              IM_ERR_UNSUPPORTED);

    *is_enabled_out = (ll_gpio_get_schmitt_bits(gpiox) & pin_mask) != 0U;
    return IM_OK;
}

error_code_t hal_gpio_register_irq_callback(gpio_regs_t *gpiox,
                                            uint32_t pin_mask,
                                            hal_gpio_irq_callback_t callback,
                                            void *user_ctx)
{
    hal_gpio_irq_context_t *irq_context;
    uint32_t pin_index;
    uintptr_t irq_state;

    IM_HAL_PARAM_CHECK(hal_gpio_single_pin_mask_is_valid(gpiox, pin_mask));

    pin_index = hal_gpio_get_single_pin_index(pin_mask);
    irq_context = hal_gpio_get_irq_context(gpiox, pin_index);
    IM_HAL_INTERNAL_CHECK_RETURN(irq_context != NULL, IM_ERR_NOT_READY);

    irq_state = hal_gpio_lock();

    irq_context->callback = callback;
    irq_context->user_ctx = user_ctx;

    hal_gpio_unlock(irq_state);

    return IM_OK;
}

error_code_t hal_gpio_enable_irq(gpio_regs_t *gpiox,
                                 uint32_t pin_mask,
                                 hal_gpio_irq_trigger_t trigger)
{
    hal_gpio_irq_context_t *irq_context;
    hal_gpio_port_state_t *port_state;
    hal_gpio_irq_trigger_t programmed_trigger;
    hal_gpio_pin_function_state_t function_state;
    hal_gpio_pin_state_t pin_state;
    uint32_t pin_index;
    uintptr_t irq_state;
    error_code_t ret;
    bool current_level;

    IM_HAL_PARAM_CHECK(hal_gpio_single_pin_mask_is_valid(gpiox, pin_mask));
    IM_HAL_PARAM_CHECK(hal_gpio_irq_trigger_is_valid(trigger));
    IM_HAL_PARAM_CHECK(trigger != HAL_GPIO_IRQ_TRIGGER_NONE);

    pin_index = hal_gpio_get_single_pin_index(pin_mask);
    irq_context = hal_gpio_get_irq_context(gpiox, pin_index);
    IM_HAL_INTERNAL_CHECK_RETURN(irq_context != NULL, IM_ERR_NOT_READY);
    port_state = hal_gpio_get_port_state(gpiox);
    IM_HAL_INTERNAL_CHECK_RETURN(port_state != NULL, IM_ERR_NOT_READY);

    ret = hal_gpio_get_function_state(gpiox, pin_mask, &function_state);
    if (ret != IM_OK) {
        return ret;
    }
    if (!function_state.is_interrupt &&
        (function_state.function != HAL_GPIO_FUNCTION_INPUT)) {
        return IM_ERR_UNSUPPORTED;
    }

    programmed_trigger = trigger;
    if (trigger == HAL_GPIO_IRQ_TRIGGER_EDGE_BOTH) {
        ret = hal_gpio_read_pin(gpiox, pin_mask, &pin_state);
        if (ret != IM_OK) {
            return ret;
        }
        current_level = pin_state == HAL_GPIO_PIN_SET;
        programmed_trigger = current_level ?
                             HAL_GPIO_IRQ_TRIGGER_EDGE_FALLING :
                             HAL_GPIO_IRQ_TRIGGER_EDGE_RISING;
    }

    hal_gpio_begin_shadow_update(gpiox);
    ret = hal_gpio_configure_irq_mode(gpiox,
                                      pin_mask,
                                      programmed_trigger);
    if (ret != IM_OK) {
        hal_gpio_cancel_shadow_update(gpiox);
        return ret;
    }
    hal_gpio_finish_shadow_update(gpiox);

    ll_gpio_clear_interrupt_flag(gpiox, pin_mask);

    irq_state = hal_gpio_lock();

    irq_context->trigger = trigger;
    irq_context->is_enabled = true;
    port_state->local_irq_enabled_mask |= pin_mask;

    hal_gpio_unlock(irq_state);

    ll_gpio_clear_pin_mask(gpiox, pin_mask);
    return IM_OK;
}

error_code_t hal_gpio_disable_irq(gpio_regs_t *gpiox, uint32_t pin_mask)
{
    hal_gpio_irq_context_t *irq_context;
    hal_gpio_port_state_t *port_state;
    uint32_t pin_index;
    uintptr_t irq_state;

    IM_HAL_PARAM_CHECK(hal_gpio_single_pin_mask_is_valid(gpiox, pin_mask));

    pin_index = hal_gpio_get_single_pin_index(pin_mask);
    irq_context = hal_gpio_get_irq_context(gpiox, pin_index);
    IM_HAL_INTERNAL_CHECK_RETURN(irq_context != NULL, IM_ERR_NOT_READY);
    port_state = hal_gpio_get_port_state(gpiox);
    IM_HAL_INTERNAL_CHECK_RETURN(port_state != NULL, IM_ERR_NOT_READY);

    ll_gpio_set_pin_mask(gpiox, pin_mask);
    ll_gpio_clear_interrupt_flag(gpiox, pin_mask);

    irq_state = hal_gpio_lock();

    irq_context->trigger = HAL_GPIO_IRQ_TRIGGER_NONE;
    irq_context->is_enabled = false;
    port_state->local_irq_enabled_mask &= ~pin_mask;

    hal_gpio_unlock(irq_state);

    return IM_OK;
}

void hal_gpio_dump_functions(void)
{
#if CONFIG_SDK_ENABLE_DEBUG_HELPERS
    hal_gpio_dump_port_functions(GPIOA);
    hal_gpio_dump_port_functions(GPIOB);
    hal_gpio_dump_port_functions(GPIOC);
    hal_gpio_dump_port_functions(GPIOD);
    hal_gpio_dump_port_functions(GPIOE);
#endif
}

void hal_gpio_irq_handler(uint32_t irq_id, void *user_ctx)
{
    gpio_regs_t *gpiox;
    uint32_t pending_mask;

    gpiox = (gpio_regs_t *)user_ctx;
    if (!hal_gpio_port_irq_matches(irq_id, gpiox)) {
        return;
    }

    pending_mask = hal_gpio_get_pending_irq_mask(gpiox);

    while (pending_mask != 0U) {
        uint32_t pin_index;
        uint32_t pin_mask;
        hal_gpio_irq_context_t *irq_context;
        hal_gpio_irq_snapshot_t snapshot;
        hal_gpio_pin_state_t pin_state;
        uintptr_t irq_state;
        bool level;

        pin_index = hal_gpio_find_first_pending_pin(pending_mask);
        if (pin_index >= HAL_GPIO_PINS_PER_PORT) {
            break;
        }

        pin_mask = hal_gpio_pin_bit(pin_index);
        irq_context = hal_gpio_get_irq_context(gpiox, pin_index);

        snapshot.callback = NULL;
        snapshot.user_ctx = NULL;
        snapshot.trigger = HAL_GPIO_IRQ_TRIGGER_NONE;
        snapshot.is_enabled = false;

        if (irq_context != NULL) {
            irq_state = hal_gpio_lock();

            snapshot.callback = irq_context->callback;
            snapshot.user_ctx = irq_context->user_ctx;
            snapshot.trigger = irq_context->trigger;
            snapshot.is_enabled = irq_context->is_enabled;

            hal_gpio_unlock(irq_state);
        }

        if (snapshot.is_enabled) {
            ll_gpio_clear_interrupt_flag(gpiox, pin_mask);

            if (hal_gpio_read_pin(gpiox, pin_mask, &pin_state) != IM_OK) {
                pending_mask &= ~pin_mask;
                continue;
            }
            level = pin_state == HAL_GPIO_PIN_SET;

            if (snapshot.trigger == HAL_GPIO_IRQ_TRIGGER_EDGE_BOTH) {
                hal_gpio_begin_shadow_update(gpiox);
                (void)hal_gpio_configure_irq_mode(gpiox,
                                                  pin_mask,
                                                  level ?
                                                  HAL_GPIO_IRQ_TRIGGER_EDGE_FALLING :
                                                  HAL_GPIO_IRQ_TRIGGER_EDGE_RISING);
                hal_gpio_finish_shadow_update(gpiox);
                ll_gpio_clear_pin_mask(gpiox, pin_mask);
            }

            if (snapshot.callback != NULL) {
                snapshot.callback(gpiox, pin_mask, level, snapshot.user_ctx);
            }
        }

        pending_mask &= ~pin_mask;
    }
}
