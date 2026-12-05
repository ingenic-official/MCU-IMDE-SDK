#include "im_step_motor_gpio_port.h"

#include <stddef.h>
#include <string.h>

#include "hal_cpm.h"
#include "im_irq.h"
#include "im_log.h"
#include "irqflags.h"
#include "ll_tcu.h"

/* This implementation owns IRQ_TCU and supports one application-owned motor. */
static im_step_motor_gpio_port_context_t *s_owner;

static uint32_t im_step_motor_gpio_channel_events(uint8_t channel)
{
    return TCU_FLAG_FULL(channel) | TCU_FLAG_HALF(channel) |
           TCU_FLAG_CAPTURE(channel);
}

static void im_step_motor_gpio_tcu_irq(uint32_t irq_id, void *arg)
{
    im_step_motor_gpio_port_context_t *port = arg;
    uint32_t event = TCU_FLAG_FULL(port->tcu_channel);
    (void)irq_id;

    if ((ll_tcu_interrupt_pending_get(TCU) & event) != 0U) {
        ll_tcu_interrupt_status_clear(TCU, event);
        if (port->timer_running) {
            port->tick_callback(port->tick_arg);
        }
    }
}

static void im_step_motor_gpio_channel_config(
    im_step_motor_gpio_port_context_t *port, uint32_t prescaler)
{
    uint8_t channel = port->tcu_channel;
    uint32_t mask = TCU_CHANNEL_FLAG(channel);
    uint32_t events = im_step_motor_gpio_channel_events(channel);

    /* Never call hal_tcu_init(): it resets every channel in the controller. */
    ll_tcu_cnt_disable(TCU, mask);
    ll_tcu_clock_disable(TCU, mask);
    ll_tcu_interrupt_disable(TCU, events);
    ll_tcu_interrupt_status_clear(TCU, events);
    ll_tcu_control_set(TCU, channel, 0U);
    ll_tcu_full_set(TCU, channel, 1U);
    ll_tcu_half_set(TCU, channel, 0U);
    ll_tcu_count_set(TCU, channel, 0U);
    ll_tcu_prescaler_set(TCU, channel, prescaler);
    ll_tcu_count_mode_set(TCU, channel, TCU_COUNT_MODE_FULL);
    ll_tcu_extal_enable(TCU, channel);
    ll_tcu_clock_edge_set(TCU, channel, TCU_EDGE_POSITIVE);
    ll_tcu_capture_source_set(TCU, channel, TCU_CAPTURE_SEL_CLOCK);
    port->channel_configured = true;
}

void im_step_motor_gpio_port_timer_stop(im_step_motor_gpio_port_context_t *port)
{
    uint32_t mask;
    uint32_t events;

    if (port == NULL || port != s_owner || !port->channel_configured) {
        return;
    }
    mask = TCU_CHANNEL_FLAG(port->tcu_channel);
    events = im_step_motor_gpio_channel_events(port->tcu_channel);
    ll_tcu_cnt_disable(TCU, mask);
    ll_tcu_clock_disable(TCU, mask);
    ll_tcu_interrupt_disable(TCU, events);
    ll_tcu_interrupt_status_clear(TCU, events);
    ll_tcu_count_set(TCU, port->tcu_channel, 0U);
    port->timer_running = false;
}

error_code_t im_step_motor_gpio_port_timer_start(
    im_step_motor_gpio_port_context_t *port, uint32_t period_us)
{
    uint64_t count;
    uint32_t mask;

    if (port == NULL || port != s_owner || !port->channel_configured) {
        return IM_ERR_NOT_READY;
    }
    if (period_us == 0U) {
        return IM_ERR_INVALID_PARAM;
    }
    count = ((uint64_t)period_us * port->tcu_tick_hz + 999999ULL) / 1000000ULL;
    if (count == 0U || count > TCU_COUNTER_MAX) {
        return IM_ERR_INVALID_PARAM;
    }
    if (port->timer_running) {
        return IM_ERR_BUSY;
    }
    im_step_motor_gpio_port_timer_stop(port);
    mask = TCU_CHANNEL_FLAG(port->tcu_channel);
    ll_tcu_full_set(TCU, port->tcu_channel, (uint32_t)count);
    ll_tcu_interrupt_status_clear(TCU, TCU_FLAG_FULL(port->tcu_channel));
    port->timer_running = true;
    ll_tcu_interrupt_enable(TCU, TCU_FLAG_FULL(port->tcu_channel));
    ll_tcu_clock_enable(TCU, mask);
    ll_tcu_cnt_enable(TCU, mask);
    return IM_OK;
}

error_code_t im_step_motor_gpio_port_period_update(
    im_step_motor_gpio_port_context_t *port, uint32_t period_us)
{
    uint64_t count;

    if (port == NULL || port != s_owner || !port->timer_running) {
        return IM_ERR_NOT_READY;
    }
    count = ((uint64_t)period_us * port->tcu_tick_hz + 999999ULL) / 1000000ULL;
    if (period_us == 0U || count == 0U || count > TCU_COUNTER_MAX) {
        return IM_ERR_INVALID_PARAM;
    }
    ll_tcu_full_set(TCU, port->tcu_channel, (uint32_t)count);
    return IM_OK;
}

error_code_t im_step_motor_gpio_port_apply(
    im_step_motor_gpio_port_context_t *port, uint8_t phase_mask)
{
    error_code_t first_error = IM_OK;
    error_code_t ret;
    uint8_t i;

    if (port == NULL || port != s_owner || port->configured_pins != 4U) {
        return IM_ERR_NOT_READY;
    }
    if ((phase_mask & 0xF0U) != 0U) {
        return IM_ERR_INVALID_PARAM;
    }
    /* Switch departing outputs off before energizing any new output. */
    for (i = 0U; i < 4U; i++) {
        if ((phase_mask & (1U << i)) == 0U) {
            ret = im_gpio_signal_disable(&port->phases[i]);
            if (ret != IM_OK && first_error == IM_OK) {
                first_error = ret;
            }
        }
    }
    if (first_error != IM_OK) {
        return first_error;
    }
    for (i = 0U; i < 4U; i++) {
        if ((phase_mask & (1U << i)) != 0U) {
            ret = im_gpio_signal_enable(&port->phases[i]);
            if (ret != IM_OK && first_error == IM_OK) {
                first_error = ret;
            }
        }
    }
    return first_error;
}

static error_code_t im_step_motor_gpio_port_release(
    im_step_motor_gpio_port_context_t *port)
{
    error_code_t first_error = IM_OK;
    error_code_t ret;
    uintptr_t flags;
    uint8_t i;

    im_step_motor_gpio_port_timer_stop(port);
    if (port->irq_registered) {
        ret = sys_irq_disable(IRQ_TCU);
        if (ret != IM_OK) {
            first_error = ret;
        }
        ret = sys_irq_release(IRQ_TCU);
        if (ret != IM_OK && first_error == IM_OK) {
            first_error = ret;
        }
        port->irq_registered = false;
    }
    if (port->channel_configured) {
        ll_tcu_full_set(TCU, port->tcu_channel, 0U);
        ll_tcu_half_set(TCU, port->tcu_channel, 0U);
        ll_tcu_control_set(TCU, port->tcu_channel, 0U);
        ll_tcu_prescaler_set(TCU, port->tcu_channel, 0U);
        port->channel_configured = false;
    }
    /* Leave configured pins at their inactive output level, not floating. */
    for (i = 0U; i < port->configured_pins; i++) {
        ret = im_gpio_signal_disable(&port->phases[i]);
        if (ret != IM_OK && first_error == IM_OK) {
            first_error = ret;
        }
    }
    while (port->requested_pins > 0U) {
        const im_gpio_signal_t *phase = &port->phases[--port->requested_pins];
        ret = im_gpio_release_pin(phase->port, phase->pin_index);
        if (ret != IM_OK && first_error == IM_OK) {
            first_error = ret;
        }
    }
    port->configured_pins = 0U;
    if (port->tcu_clock_enabled) {
        ret = hal_cpm_clk_disable(HAL_CPM_ID_GATE_TCU);
        if (ret != IM_OK && first_error == IM_OK) {
            first_error = ret;
        }
        port->tcu_clock_enabled = false;
    }
    local_irq_save(flags);
    s_owner = NULL;
    local_irq_restore(flags);
    return first_error;
}

error_code_t im_step_motor_gpio_port_init(
    im_step_motor_gpio_port_context_t *port,
    const im_step_motor_gpio_port_config_t *config,
    im_step_motor_gpio_tick_callback_t tick_callback,
    void *tick_arg)
{
    const im_gpio_signal_t *phases[4];
    uint32_t divider;
    uint32_t prescaler;
    uintptr_t flags;
    error_code_t ret;
    bool was_enabled;
    uint8_t i;
    uint8_t j;

    if (port == NULL || config == NULL || tick_callback == NULL ||
        config->tcu_channel >= TCU_CHANNEL_COUNT || config->tcu_tick_hz == 0U ||
        config->tcu_tick_hz > EXTAL_CLOCK_HZ ||
        (EXTAL_CLOCK_HZ % config->tcu_tick_hz) != 0U) {
        return IM_ERR_INVALID_PARAM;
    }
    divider = EXTAL_CLOCK_HZ / config->tcu_tick_hz;
    prescaler = ll_tcu_prescaler_div_to_tpre(divider);
    if (prescaler > TCU_PRESCALER_TPRE_MASK ||
        ll_tcu_prescaler_tpre_to_div(prescaler) != divider) {
        return IM_ERR_INVALID_PARAM;
    }
    phases[0] = &config->phase_a;
    phases[1] = &config->phase_b;
    phases[2] = &config->phase_c;
    phases[3] = &config->phase_d;
    for (i = 0U; i < 4U; i++) {
        if (phases[i]->port <= IM_GPIO_PORT_INVALID ||
            phases[i]->port > IM_GPIO_PORT_E ||
            phases[i]->pin_index >= IM_GPIO_PIN_COUNT) {
            return IM_ERR_INVALID_PARAM;
        }
        for (j = 0U; j < i; j++) {
            if (phases[i]->port == phases[j]->port &&
                phases[i]->pin_index == phases[j]->pin_index) {
                return IM_ERR_INVALID_PARAM;
            }
        }
    }
    local_irq_save(flags);
    if (s_owner != NULL) {
        local_irq_restore(flags);
        return IM_ERR_BUSY;
    }
    s_owner = port;
    local_irq_restore(flags);
    memset(port, 0, sizeof(*port));
    port->tcu_channel = config->tcu_channel;
    port->tcu_tick_hz = config->tcu_tick_hz;
    port->drive_strength = config->drive_strength;
    port->tick_callback = tick_callback;
    port->tick_arg = tick_arg;
    for (i = 0U; i < 4U; i++) {
        port->phases[i] = *phases[i];
        if (!config->manage_phase_pins) {
            continue;
        }
        ret = im_gpio_request_pin(phases[i]->port, phases[i]->pin_index,
                                  "step_motor_gpio");
        if (ret != IM_OK) {
            IM_LOGE("motor GPIO request failed port=%u pin=%u ret=%d",
                    (unsigned int)phases[i]->port,
                    (unsigned int)phases[i]->pin_index, (int)ret);
            goto fail;
        }
        port->requested_pins++;
    }
    if (!config->manage_phase_pins) {
        /* BSP has configured the pads. Only write inactive levels; do not
         * request or reconfigure them. Cleanup must also turn them off,
         * but requested_pins stays zero so BSP ownership is never released. */
        port->configured_pins = 4U;
        ret = im_step_motor_gpio_port_apply(port, 0U);
        if (ret != IM_OK) {
            goto fail;
        }
    }
    ret = hal_cpm_clk_is_enabled(HAL_CPM_ID_GATE_TCU, &was_enabled);
    if (ret != IM_OK) {
        goto fail;
    }
    if (!was_enabled) {
        ret = hal_cpm_clk_enable(HAL_CPM_ID_GATE_TCU);
        if (ret != IM_OK) {
            goto fail;
        }
        port->tcu_clock_enabled = true;
    }
    /* Reserve the IRQ before touching any TCU configuration. */
    ret = sys_irq_request(IRQ_TCU, im_step_motor_gpio_tcu_irq,
                          "step_motor_gpio_tcu", port);
    if (ret != IM_OK) {
        IM_LOGE("motor GPIO TCU IRQ request failed ret=%d", (int)ret);
        goto fail;
    }
    port->irq_registered = true;
    if ((ll_tcu_cnt_status_get(TCU) & TCU_CHANNEL_FLAG_ALL) != 0U) {
        IM_LOGE("motor GPIO TCU busy channels=0x%02x",
                (unsigned int)(ll_tcu_cnt_status_get(TCU) & TCU_CHANNEL_FLAG_ALL));
        ret = IM_ERR_BUSY;
        goto fail;
    }
    /* We exclusively own the idle controller's IRQ. Do not depend on the
     * interrupt mask left by the SPL, or leave unused events unmasked. */
    ll_tcu_interrupt_disable(TCU, TCU_FLAG_CHANNEL_EVENT_MASK);
    ll_tcu_interrupt_status_clear(TCU, TCU_FLAG_CHANNEL_EVENT_MASK);
    if (config->manage_phase_pins) {
        for (i = 0U; i < 4U; i++) {
            im_gpio_pin_config_t pin_config = {
                .port = port->phases[i].port,
                .pin_index = port->phases[i].pin_index,
                .function = port->phases[i].active_level ?
                            IM_GPIO_FUNCTION_OUTPUT_LOW : IM_GPIO_FUNCTION_OUTPUT_HIGH,
                .pull = IM_GPIO_PULL_NONE,
                .slew = IM_GPIO_SLEW_LOW,
                .drive_strength = port->drive_strength,
                .schmitt = false,
            };
            /* Include a partly configured pin in failure cleanup. */
            port->configured_pins++;
            ret = im_gpio_configure_pin(&pin_config);
            if (ret != IM_OK) {
                goto fail;
            }
        }
    }
    im_step_motor_gpio_channel_config(port, prescaler);
    ret = sys_irq_enable(IRQ_TCU);
    if (ret != IM_OK) {
        goto fail;
    }
    return IM_OK;

fail:
    (void)im_step_motor_gpio_port_release(port);
    return ret;
}

error_code_t im_step_motor_gpio_port_deinit(im_step_motor_gpio_port_context_t *port)
{
    if (port == NULL || port != s_owner) {
        return IM_ERR_NOT_READY;
    }
    return im_step_motor_gpio_port_release(port);
}
