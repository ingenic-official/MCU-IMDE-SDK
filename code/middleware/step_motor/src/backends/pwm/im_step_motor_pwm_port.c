#include "im_step_motor_internal.h"

#include <stdbool.h>
#include <string.h>

#include "hal_cpm.h"
#include "hal_pwm.h"
#include "im_irq.h"
#include "im_log.h"
#include "irqflags.h"
#include "ll_tcu.h"
#include "pwm_regs.h"
#include "tcu_regs.h"

#ifndef CONFIG_MIDDLEWARE_STEP_MOTOR_MAX_INSTANCES
#define CONFIG_MIDDLEWARE_STEP_MOTOR_MAX_INSTANCES 4
#endif

#define IM_STEP_MOTOR_TCU_COUNTER_MAX      0xFFFFU
#define IM_STEP_MOTOR_PWM_SOURCE_CLOCK_HZ  (40000000U)
#define IM_STEP_MOTOR_PWM_MODULE_CLOCK_HZ  (200000000U)

typedef struct {
    im_step_motor_tick_callback_t callback;
    void *callback_arg;
} im_step_motor_port_tcu_owner_t;

/* Resources shared by all step motor instances on this SoC. */
typedef struct {
    hal_pwm_handle_t pwm;
    bool pwm_clock_enabled;
    bool pwm_source_clock_enabled;
    bool tcu_clock_enabled;
    bool irq_registered;
    uint32_t pwm_group_mask;
    uint32_t tcu_channel_mask;
    uint16_t active_instances;
    im_step_motor_port_tcu_owner_t owners[TCU_CHANNEL_COUNT];
} im_step_motor_port_global_t;

static im_step_motor_port_global_t s_global;

static uint32_t im_step_motor_port_route_group(const im_step_motor_pwm_route_t *route)
{
    if (route->pwm_group >= HAL_PWM_GROUP_COUNT) {
        return 0U;
    }
    return 1UL << route->pwm_group;
}

static error_code_t im_step_motor_port_validate_config(const im_step_motor_port_config_t *config)
{
    /* Keep route pointers in logical A/B/C/D order for common validation. */
    const im_step_motor_pwm_route_t *routes[IM_STEP_MOTOR_PWM_OUTPUT_COUNT];
    uint32_t groups = 0U;
    uint8_t sides[HAL_PWM_GROUP_COUNT] = {0U};
    uint8_t group_count = 0U;
    uint8_t i;

    if (config == NULL) {
        return IM_ERR_INVALID_PARAM;
    }
    routes[0] = &config->phase_a;
    routes[1] = &config->phase_b;
    routes[2] = &config->phase_c;
    routes[3] = &config->phase_d;
    if ((config->pwm_frequency_hz == 0U) ||
        (config->tcu_tick_hz == 0U) ||
        (config->tcu_channel >= TCU_CHANNEL_COUNT)) {
        return IM_ERR_INVALID_PARAM;
    }

    for (i = 0U; i < IM_STEP_MOTOR_PWM_OUTPUT_COUNT; i++) {
        const im_step_motor_pwm_route_t *route = routes[i];

        if ((im_step_motor_port_route_group(route) == 0U) ||
            (route->pwm_side > IM_STEP_MOTOR_PWM_SIDE_N)) {
            return IM_ERR_INVALID_PARAM;
        }
        groups |= im_step_motor_port_route_group(route);
        if ((sides[route->pwm_group] & (1U << route->pwm_side)) != 0U) {
            return IM_ERR_INVALID_PARAM;
        }
        sides[route->pwm_group] |= (uint8_t)(1U << route->pwm_side);
    }

    for (i = 0U; i < HAL_PWM_GROUP_COUNT; i++) {
        if ((groups & (1UL << i)) == 0U) {
            continue;
        }
        group_count++;
    }

    return ((group_count >= 2U) &&
            (group_count <= IM_STEP_MOTOR_PWM_OUTPUT_COUNT)) ?
           IM_OK : IM_ERR_INVALID_PARAM;
}

/* Return the PWM source clock, using the FPGA fixed clock when CPM is stubbed. */
static error_code_t im_step_motor_port_pwm_source_clock_get(uint32_t *source_hz)
{
#if defined(CONFIG_CPM_ENABLE_STUB)
    *source_hz = IM_STEP_MOTOR_PWM_SOURCE_CLOCK_HZ;
    return IM_OK;
#else
    return hal_cpm_clk_get_rate_hz(HAL_CPM_ID_CLK_CGU_PWM, source_hz);
#endif
}

static error_code_t im_step_motor_port_pwm_div_solve(
    const im_step_motor_port_config_t *config,
    uint8_t *clk_div_out,
    uint16_t *period_count_out)
{
    uint32_t source_hz;
    uint64_t best_diff = UINT64_MAX;
    uint32_t best_period = 0U;
    uint8_t best = 0U;
    uint8_t exponent;
    error_code_t ret = im_step_motor_port_pwm_source_clock_get(&source_hz);

    if (ret != IM_OK || source_hz == 0U) {
        return IM_ERR_NOT_READY;
    }

    /* Search dividers while keeping the full-duty threshold (2 * WTH) 16-bit. */
    for (exponent = 0U; exponent <= (uint8_t)HAL_PWM_CLK_DIV_128; exponent++) {
        uint64_t divider = 1ULL << exponent;
        uint64_t denominator = 2ULL * config->pwm_frequency_hz * divider;
        uint64_t period = ((uint64_t)source_hz + (denominator / 2ULL)) /
                          denominator;
        uint64_t actual;
        uint64_t diff;
        if ((period == 0U) || (period > (UINT16_MAX / 2U))) {
            continue;
        }
        actual = source_hz / (2ULL * divider * period);
        diff = actual > config->pwm_frequency_hz ?
               actual - config->pwm_frequency_hz :
               config->pwm_frequency_hz - actual;
        if ((diff < best_diff) ||
            ((diff == best_diff) && (period > best_period))) {
            best_diff = diff;
            best = exponent;
            best_period = (uint32_t)period;
        }
    }
    if (best_period == 0U) {
        return IM_ERR_INVALID_PARAM;
    }

    *clk_div_out = best;
    *period_count_out = (uint16_t)best_period;
    return IM_OK;
}

/* Configure one TCU channel for periodic FULL-match motion interrupts. */
static void im_step_motor_port_tcu_channel_config(uint8_t channel, uint32_t prescaler)
{
    uint32_t channel_mask = TCU_CHANNEL_FLAG(channel);

    ll_tcu_cnt_disable(TCU, channel_mask);
    ll_tcu_clock_disable(TCU, channel_mask);
    ll_tcu_interrupt_disable(TCU, TCU_FLAG_FULL(channel));
    ll_tcu_interrupt_status_clear(TCU, TCU_FLAG_FULL(channel));
    ll_tcu_full_set(TCU, channel, 1U);
    ll_tcu_half_set(TCU, channel, 0U);
    ll_tcu_count_set(TCU, channel, 0U);
    ll_tcu_control_set(TCU, channel, 0U);
    ll_tcu_prescaler_set(TCU, channel, prescaler);
    ll_tcu_count_mode_set(TCU, channel, TCU_COUNT_MODE_FULL);
    ll_tcu_extal_enable(TCU, channel);
    ll_tcu_clock_edge_set(TCU, channel, TCU_EDGE_POSITIVE);
    ll_tcu_capture_source_set(TCU, channel, TCU_CAPTURE_SEL_CLOCK);
}

static void im_step_motor_port_tcu_channel_reset(uint8_t channel)
{
    uint32_t channel_mask = TCU_CHANNEL_FLAG(channel);
    ll_tcu_cnt_disable(TCU, channel_mask);
    ll_tcu_clock_disable(TCU, channel_mask);
    ll_tcu_interrupt_disable(TCU, TCU_FLAG_FULL(channel));
    ll_tcu_interrupt_status_clear(TCU, TCU_FLAG_FULL(channel));
    ll_tcu_full_set(TCU, channel, 0U);
    ll_tcu_half_set(TCU, channel, 0U);
    ll_tcu_count_set(TCU, channel, 0U);
    ll_tcu_control_set(TCU, channel, 0U);
    ll_tcu_prescaler_set(TCU, channel, 0U);
}

static uint32_t im_step_motor_port_period_to_count(
    const im_step_motor_port_context_t *ctx,
    uint32_t period_us)
{
    uint64_t count = ((uint64_t)period_us * ctx->tcu_period_tick_hz + 999999ULL) / 1000000ULL;

    if (count == 0U) {
        count = 1U;
    }
    if (count > IM_STEP_MOTOR_TCU_COUNTER_MAX) {
        count = IM_STEP_MOTOR_TCU_COUNTER_MAX;
    }
    return (uint32_t)count;
}

static uint16_t im_step_motor_port_duty_to_threshold(
    const im_step_motor_port_context_t *ctx,
    uint16_t duty)
{
    /* Edge-aligned full duty spans the complete 2 * WTH counter cycle. */
    uint32_t cycle_count = 2U * ctx->pwm_period_count;

    return (uint16_t)(((uint32_t)duty * cycle_count) / IM_STEP_MOTOR_DUTY_SCALE_MAX);
}

/* Dispatch pending TCU FULL events to the owning motor instances. */
static void im_step_motor_port_tcu_irq(uint32_t irq_id, void *arg)
{
    uint32_t event_mask;
    uint8_t channel;
    (void)irq_id;
    (void)arg;

    event_mask = ll_tcu_interrupt_pending_get(TCU);
    for (channel = 0U; channel < TCU_CHANNEL_COUNT; channel++) {
        if ((event_mask & TCU_FLAG_FULL(channel)) == 0U) {
            continue;
        }

        ll_tcu_interrupt_status_clear(TCU, TCU_FLAG_FULL(channel));
        if (s_global.owners[channel].callback != NULL) {
            s_global.owners[channel].callback(s_global.owners[channel].callback_arg);
        }
    }
}

/* Acquire SoC-wide clocks, PWM state, and the shared TCU interrupt. */
static error_code_t im_step_motor_port_global_acquire(void)
{
    error_code_t ret;
    bool was_enabled;

    if (s_global.active_instances != 0U) {
        return IM_OK;
    }
    ret = hal_cpm_clk_is_enabled(HAL_CPM_ID_GATE_PWM, &was_enabled);
    if (ret != IM_OK) {
        return ret;
    }
    if (!was_enabled) {
        ret = hal_cpm_clk_enable(HAL_CPM_ID_GATE_PWM);
        if (ret != IM_OK) {
            return ret;
        }
        s_global.pwm_clock_enabled = true;
    }
#if !defined(CONFIG_CPM_ENABLE_STUB)
    /* Set the shared source clock before any PWM group starts counting. */
    ret = hal_cpm_clk_enable(HAL_CPM_ID_CLK_CGU_PWM);
    if (ret != IM_OK) {
        goto fail_pwm;
    }
    s_global.pwm_source_clock_enabled = true;
    ret = hal_cpm_clk_set_rate_hz(HAL_CPM_ID_CLK_CGU_PWM,
                                 IM_STEP_MOTOR_PWM_MODULE_CLOCK_HZ);
    if (ret != IM_OK) {
        goto fail_pwm;
    }
#endif
    ret = hal_cpm_clk_is_enabled(HAL_CPM_ID_GATE_TCU, &was_enabled);
    if (ret != IM_OK) {
        goto fail_pwm;
    }
    if (!was_enabled) {
        ret = hal_cpm_clk_enable(HAL_CPM_ID_GATE_TCU);
        if (ret != IM_OK) {
            goto fail_pwm;
        }
        s_global.tcu_clock_enabled = true;
    }
    ret = hal_pwm_init(&s_global.pwm, PWM);
    if (ret != IM_OK) {
        goto fail_tcu_clock;
    }
    ret = sys_irq_request(IRQ_TCU,
                         im_step_motor_port_tcu_irq,
                         "step_motor_tcu",
                         NULL);
    if (ret != IM_OK) {
        goto fail_tcu_clock;
    }
    ret = sys_irq_enable(IRQ_TCU);
    if (ret != IM_OK) {
        goto fail_irq;
    }
    s_global.irq_registered = true;
    return IM_OK;

fail_irq:
    sys_irq_release(IRQ_TCU);
fail_tcu_clock:
    if (s_global.tcu_clock_enabled) {
        hal_cpm_clk_disable(HAL_CPM_ID_GATE_TCU);
        s_global.tcu_clock_enabled = false;
    }
fail_pwm:
    if (s_global.pwm_source_clock_enabled) {
        hal_cpm_clk_disable(HAL_CPM_ID_CLK_CGU_PWM);
        s_global.pwm_source_clock_enabled = false;
    }
    if (s_global.pwm_clock_enabled) {
        hal_cpm_clk_disable(HAL_CPM_ID_GATE_PWM);
        s_global.pwm_clock_enabled = false;
    }
    return ret;
}

/* Release shared resources after the final motor instance is deinitialized. */
static void im_step_motor_port_global_release(void)
{
    if ((s_global.active_instances != 0U) ||
        (s_global.pwm_group_mask != 0U) ||
        (s_global.tcu_channel_mask != 0U)) {
        return;
    }
    if (s_global.irq_registered) {
        sys_irq_disable(IRQ_TCU);
        sys_irq_release(IRQ_TCU);
        s_global.irq_registered = false;
    }
    if (s_global.tcu_clock_enabled) {
        hal_cpm_clk_disable(HAL_CPM_ID_GATE_TCU);
        s_global.tcu_clock_enabled = false;
    }
    if (s_global.pwm_source_clock_enabled) {
        hal_cpm_clk_disable(HAL_CPM_ID_CLK_CGU_PWM);
        s_global.pwm_source_clock_enabled = false;
    }
    if (s_global.pwm_clock_enabled) {
        hal_cpm_clk_disable(HAL_CPM_ID_GATE_PWM);
        s_global.pwm_clock_enabled = false;
    }
}

static error_code_t motor_pwm_pins_release(im_step_motor_port_context_t *ctx)
{
    error_code_t first = IM_OK;
    error_code_t ret;
    uint8_t i;
    for (i = 0U; i < ctx->configured_phase_pins; i++) {
        im_gpio_pin_config_t pin = {
            .port = ctx->phase_pins[i].port,
            .pin_index = ctx->phase_pins[i].pin_index,
            .function = ctx->phase_pins[i].active_level ?
                IM_GPIO_FUNCTION_OUTPUT_LOW : IM_GPIO_FUNCTION_OUTPUT_HIGH,
            .pull = IM_GPIO_PULL_NONE,
            .slew = IM_GPIO_SLEW_LOW,
            .drive_strength = IM_GPIO_DRIVE_STRENGTH_10MA,
        };
        ret = im_gpio_configure_pin(&pin);
        if (first == IM_OK && ret != IM_OK) {
            first = ret;
        }
    }
    while (ctx->requested_phase_pins > 0U) {
        const im_gpio_signal_t *pin = &ctx->phase_pins[--ctx->requested_phase_pins];
        ret = im_gpio_release_pin(pin->port, pin->pin_index);
        if (first == IM_OK && ret != IM_OK) {
            first = ret;
        }
    }
    ctx->configured_phase_pins = 0U;
    return first;
}

static error_code_t motor_pwm_pins_acquire(im_step_motor_port_context_t *ctx,
                                          const im_step_motor_port_config_t *config)
{
    uint8_t i;
    error_code_t ret;
    if (!config->manage_phase_pins) {
        return IM_OK; /* BSP owns and has configured the static PWM pinmux. */
    }
    ctx->phase_pins[0] = config->gpio_phase_a;
    ctx->phase_pins[1] = config->gpio_phase_b;
    ctx->phase_pins[2] = config->gpio_phase_c;
    ctx->phase_pins[3] = config->gpio_phase_d;
    for (i = 0U; i < IM_STEP_MOTOR_PWM_OUTPUT_COUNT; i++) {
        const im_gpio_signal_t *phase = &ctx->phase_pins[i];
        im_gpio_pin_config_t pin = {
            .port = phase->port,
            .pin_index = phase->pin_index,
            .function = config->pwm_pin_function,
            .pull = IM_GPIO_PULL_NONE,
            .slew = IM_GPIO_SLEW_LOW,
            .drive_strength = config->phase_drive_strength,
        };
        ret = im_gpio_request_pin(phase->port, phase->pin_index, "step_motor_pwm");
        if (ret != IM_OK) {
            IM_LOGE("motor PWM request failed port=%u pin=%u ret=%d",
                    (unsigned int)phase->port, (unsigned int)phase->pin_index, (int)ret);
            return ret;
        }
        ctx->requested_phase_pins++;
        ctx->configured_phase_pins++;
        ret = im_gpio_configure_pin(&pin);
        if (ret != IM_OK) {
            IM_LOGE("motor PWM pinmux failed port=%u pin=%u ret=%d",
                    (unsigned int)phase->port, (unsigned int)phase->pin_index, (int)ret);
            return ret;
        }
    }
    return IM_OK;
}

error_code_t im_step_motor_port_init(
    im_step_motor_port_context_t *port,
    const im_step_motor_port_config_t *config,
    im_step_motor_tick_callback_t tick_callback,
    void *tick_arg)
{
    im_step_motor_port_context_t *ctx = port;
    uint32_t tcu_rate = EXTAL_CLOCK_HZ;
    uint32_t divider;
    uint32_t groups_initialized = 0U;
    bool channel_configured = false;
    uint8_t pwm_clk_div;
    uint8_t i;
    error_code_t ret;
    uintptr_t flags;

    if ((port == NULL) || (tick_callback == NULL)) {
        return IM_ERR_INVALID_PARAM;
    }
    if (config == NULL) {
        return IM_ERR_INVALID_PARAM;
    }
    ret = im_step_motor_port_validate_config(config);
    if (ret != IM_OK) {
        return ret;
    }
    memset(ctx, 0, sizeof(*ctx));
    ctx->pwm_routes[0] = config->phase_a;
    ctx->pwm_routes[1] = config->phase_b;
    ctx->pwm_routes[2] = config->phase_c;
    ctx->pwm_routes[3] = config->phase_d;
    ctx->tcu_channel = config->tcu_channel;
    ctx->group_mask =
        im_step_motor_port_route_group(&ctx->pwm_routes[0]) |
        im_step_motor_port_route_group(&ctx->pwm_routes[1]) |
        im_step_motor_port_route_group(&ctx->pwm_routes[2]) |
        im_step_motor_port_route_group(&ctx->pwm_routes[3]);
    ret = im_step_motor_port_global_acquire();
    if (ret != IM_OK) {
        return ret;
    }
    local_irq_save(flags);
    if ((s_global.active_instances >=
         CONFIG_MIDDLEWARE_STEP_MOTOR_MAX_INSTANCES) ||
        ((s_global.tcu_channel_mask &
          TCU_CHANNEL_FLAG(ctx->tcu_channel)) != 0U) ||
        ((s_global.pwm_group_mask & ctx->group_mask) != 0U)) {
        local_irq_restore(flags);
        im_step_motor_port_global_release();
        return IM_ERR_BUSY;
    }
    s_global.tcu_channel_mask |= TCU_CHANNEL_FLAG(ctx->tcu_channel);
    s_global.pwm_group_mask |= ctx->group_mask;
    s_global.active_instances++;
    local_irq_restore(flags);
    ret = motor_pwm_pins_acquire(ctx, config);
    if (ret != IM_OK) {
        goto fail_init;
    }
    if ((tcu_rate == 0U) || (config->tcu_tick_hz > tcu_rate) ||
        (tcu_rate % config->tcu_tick_hz) != 0U) {
        ret = IM_ERR_INVALID_PARAM;
        goto fail_init;
    }
    divider = tcu_rate / config->tcu_tick_hz;
    if (ll_tcu_prescaler_div_to_tpre(divider) > TCU_PRESCALER_TPRE_MASK ||
        ll_tcu_prescaler_tpre_to_div(ll_tcu_prescaler_div_to_tpre(divider)) != divider) {
        ret = IM_ERR_INVALID_PARAM;
        goto fail_init;
    }
    ctx->tcu_period_tick_hz = tcu_rate / divider;
    im_step_motor_port_tcu_channel_config(ctx->tcu_channel, ll_tcu_prescaler_div_to_tpre(divider));
    channel_configured = true;
    ret = im_step_motor_port_pwm_div_solve(config, &pwm_clk_div, &ctx->pwm_period_count);
    if (ret != IM_OK) {
        goto fail_init;
    }
    for (i = 0U; i < IM_STEP_MOTOR_PWM_OUTPUT_COUNT; i++) {
        hal_pwm_init_config_t pwm_config = {
            .clk_div = (hal_pwm_clk_div_t)pwm_clk_div,
            .mode = HAL_PWM_MODE_EDGE_ALIGNED,
            .init_level = HAL_PWM_PH_NH,
            .idle_level = HAL_PWM_PL_NL,
            .param = {
                .period_count = ctx->pwm_period_count,
                .p_threshold = 1U,
                .n_threshold = 1U,
                .p_dead_time = 0U,
                .n_dead_time = 0U,
            },
        };
        uint32_t group = im_step_motor_port_route_group(&ctx->pwm_routes[i]);
        if ((groups_initialized & group) != 0U) {
            continue;
        }
        ret = hal_pwm_group_init(&s_global.pwm, (hal_pwm_group_t)group, &pwm_config);
        if (ret != IM_OK) {
            goto fail_init;
        }
        groups_initialized |= group;
    }
    local_irq_save(flags);
    s_global.owners[ctx->tcu_channel].callback = tick_callback;
    s_global.owners[ctx->tcu_channel].callback_arg = tick_arg;
    local_irq_restore(flags);
    return IM_OK;

fail_init:
    (void)motor_pwm_pins_release(ctx);
    if (groups_initialized != 0U) {
        hal_pwm_disable(&s_global.pwm, groups_initialized);
    }
    if (channel_configured) {
        im_step_motor_port_tcu_channel_reset(ctx->tcu_channel);
    }
    local_irq_save(flags);
    s_global.tcu_channel_mask &= ~TCU_CHANNEL_FLAG(ctx->tcu_channel);
    s_global.pwm_group_mask &= ~ctx->group_mask;
    if (s_global.active_instances > 0U) {
        s_global.active_instances--;
    }
    local_irq_restore(flags);
    im_step_motor_port_global_release();
    return ret;
}

error_code_t im_step_motor_port_timer_stop(im_step_motor_port_context_t *port)
{
    im_step_motor_port_context_t *ctx = port;
    if (ctx == NULL) {
        return IM_ERR_NOT_READY;
    }
    ll_tcu_cnt_disable(TCU, TCU_CHANNEL_FLAG(ctx->tcu_channel));
    ll_tcu_clock_disable(TCU, TCU_CHANNEL_FLAG(ctx->tcu_channel));
    ll_tcu_interrupt_disable(TCU, TCU_FLAG_FULL(ctx->tcu_channel));
    ctx->timer_running = false;
    return IM_OK;
}

error_code_t im_step_motor_port_deinit(im_step_motor_port_context_t *port)
{
    im_step_motor_port_context_t *ctx = port;
    uintptr_t flags;

    if (ctx == NULL) {
        return IM_ERR_NOT_READY;
    }
    im_step_motor_port_timer_stop(port);
    hal_pwm_disable(&s_global.pwm, ctx->group_mask);
    im_step_motor_port_tcu_channel_reset(ctx->tcu_channel);
    local_irq_save(flags);
    s_global.owners[ctx->tcu_channel].callback = NULL;
    s_global.owners[ctx->tcu_channel].callback_arg = NULL;
    s_global.tcu_channel_mask &= ~TCU_CHANNEL_FLAG(ctx->tcu_channel);
    s_global.pwm_group_mask &= ~ctx->group_mask;
    if (s_global.active_instances > 0U) {
        s_global.active_instances--;
    }
    local_irq_restore(flags);
    im_step_motor_port_global_release();
    return motor_pwm_pins_release(ctx);
}

error_code_t im_step_motor_port_pwm_apply(
    im_step_motor_port_context_t *port,
    const im_step_motor_pwm_output_t *output)
{
    im_step_motor_port_context_t *ctx = port;
    uint16_t duties[IM_STEP_MOTOR_PWM_OUTPUT_COUNT];
    uint16_t p_threshold[HAL_PWM_GROUP_COUNT] = {0U};
    uint16_t n_threshold[HAL_PWM_GROUP_COUNT] = {0U};
    uint8_t i;

    if ((ctx == NULL) || (output == NULL)) {
        return IM_ERR_NOT_READY;
    }
    duties[0] = output->phase_a;
    duties[1] = output->phase_b;
    duties[2] = output->phase_c;
    duties[3] = output->phase_d;
    for (i = 0U; i < IM_STEP_MOTOR_PWM_OUTPUT_COUNT; i++) {
        uint16_t threshold = im_step_motor_port_duty_to_threshold(ctx, duties[i]);

        if (ctx->pwm_routes[i].pwm_side == IM_STEP_MOTOR_PWM_SIDE_P) {
            p_threshold[ctx->pwm_routes[i].pwm_group] = threshold;
        } else {
            n_threshold[ctx->pwm_routes[i].pwm_group] = threshold;
        }
    }
    for (i = 0U; i < HAL_PWM_GROUP_COUNT; i++) {
        if ((ctx->group_mask & (1UL << i)) != 0U) {
            /* Keep the motion-tick path real-time by updating PWM through LL. */
            ll_pwm_set_pn_threshold(s_global.pwm.instance, i, p_threshold[i], n_threshold[i]);
        }
    }
    /* Trigger the shadow-register transfer without entering the HAL layer. */
    ll_pwm_compare_param_update(s_global.pwm.instance, ctx->group_mask);
    return IM_OK;
}

error_code_t im_step_motor_port_period_update(
    im_step_motor_port_context_t *port,
    uint32_t period_us)
{
    im_step_motor_port_context_t *ctx = port;
    if ((ctx == NULL) || (period_us == 0U)) {
        return IM_ERR_INVALID_PARAM;
    }
    ll_tcu_full_set(TCU, ctx->tcu_channel, im_step_motor_port_period_to_count(ctx, period_us));
    return IM_OK;
}

error_code_t im_step_motor_port_timer_start(im_step_motor_port_context_t *port)
{
    im_step_motor_port_context_t *ctx = port;
    if (ctx == NULL) {
        return IM_ERR_NOT_READY;
    }
    /* Motion restarts must not reset the count or discard a pending tick. */
    if (ctx->timer_running) {
        return IM_OK;
    }
    ll_tcu_interrupt_status_clear(TCU, TCU_FLAG_FULL(ctx->tcu_channel));
    ll_tcu_interrupt_enable(TCU, TCU_FLAG_FULL(ctx->tcu_channel));
    ll_tcu_clock_enable(TCU, TCU_CHANNEL_FLAG(ctx->tcu_channel));
    ll_tcu_cnt_enable(TCU, TCU_CHANNEL_FLAG(ctx->tcu_channel));
    ctx->timer_running = true;
    return IM_OK;
}

error_code_t im_step_motor_port_output_enable(im_step_motor_port_context_t *port)
{
    im_step_motor_port_context_t *ctx = port;
    if (ctx == NULL) {
        return IM_ERR_NOT_READY;
    }
    return hal_pwm_enable(&s_global.pwm, ctx->group_mask);
}

error_code_t im_step_motor_port_output_disable(im_step_motor_port_context_t *port)
{
    im_step_motor_port_context_t *ctx = port;
    if (ctx == NULL) {
        return IM_ERR_NOT_READY;
    }
    return hal_pwm_disable(&s_global.pwm, ctx->group_mask);
}

uintptr_t im_step_motor_port_critical_enter(const im_step_motor_port_context_t *port)
{
    uintptr_t flags;
    (void)port;
    local_irq_save(flags);
    return flags;
}

void im_step_motor_port_critical_exit(const im_step_motor_port_context_t *port, uintptr_t flags)
{
    (void)port;
    local_irq_restore(flags);
}
