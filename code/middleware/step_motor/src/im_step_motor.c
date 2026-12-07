#include "im_config.h"
#include "im_step_motor.h"

#include <math.h>
#include <stddef.h>
#include <string.h>

#include "im_log.h"
#include "irqflags.h"
#if defined(CONFIG_MIDDLEWARE_STEP_MOTOR_BACKEND_GPIO)
#include "im_step_motor_gpio.h"
#else
#include "im_step_motor_pwm.h"
#endif

#ifndef CONFIG_MIDDLEWARE_STEP_MOTOR_MAX_INSTANCES
#define CONFIG_MIDDLEWARE_STEP_MOTOR_MAX_INSTANCES 4
#endif

struct im_step_motor_context {
    im_step_motor_t *owner;
    im_step_motor_config_t config;
    uint32_t max_interval_us;
    uint32_t requested_period_us;
    uint32_t target_interval_us;
    uint32_t command_steps;
    bool period_limited;
    int64_t position_offset;
    im_step_motor_event_callback_t callback;
    void *callback_arg;
#if defined(CONFIG_MIDDLEWARE_STEP_MOTOR_BACKEND_GPIO)
    im_step_motor_gpio_t backend;
#else
    im_step_motor_pwm_t backend;
#endif
};

static struct im_step_motor_context s_contexts[CONFIG_MIDDLEWARE_STEP_MOTOR_MAX_INSTANCES];

error_code_t im_step_motor_caps_get(im_step_motor_caps_t *caps_out)
{
    if (caps_out == NULL) {
        return IM_ERR_INVALID_PARAM;
    }
#if defined(CONFIG_MIDDLEWARE_STEP_MOTOR_BACKEND_GPIO)
    *caps_out = (im_step_motor_caps_t){
        .backend = IM_STEP_MOTOR_BACKEND_GPIO_HALF_STEP,
        .name = "GPIO half-step",
        .step_quantum = 32U,
        .min_step_interval_us = IM_STEP_MOTOR_GPIO_MIN_PERIOD_US,
        .supports_continuous = true,
        .default_stop_mode = IM_STEP_MOTOR_STOP_DISABLE_OUTPUT,
    };
#else
    *caps_out = (im_step_motor_caps_t){
        .backend = IM_STEP_MOTOR_BACKEND_PWM,
        .name = "PWM sine microstep",
        .step_quantum = 1U,
        .min_step_interval_us = 1U,
        .supports_hold = true,
        .supports_duty = true,
        .supports_precharge = true,
        .supports_acceleration = true,
        .supports_continuous = true,
        .supports_callbacks = true,
        .default_stop_mode = IM_STEP_MOTOR_STOP_DECELERATED,
    };
#endif
    return IM_OK;
}

static error_code_t motor_context_get(const im_step_motor_t *motor,
                                      struct im_step_motor_context **out)
{
    size_t i;
    if (motor == NULL || out == NULL) {
        return IM_ERR_INVALID_PARAM;
    }
    for (i = 0U; i < sizeof(s_contexts) / sizeof(s_contexts[0]); i++) {
        if (motor->context == &s_contexts[i] && s_contexts[i].owner == motor) {
            *out = &s_contexts[i];
            return IM_OK;
        }
    }
    return IM_ERR_NOT_READY;
}

#if !defined(CONFIG_MIDDLEWARE_STEP_MOTOR_BACKEND_GPIO)
static void motor_pwm_event(im_step_motor_pwm_t *backend,
                            im_step_motor_event_t event, void *arg)
{
    struct im_step_motor_context *ctx = arg;
    (void)backend;
    if (ctx->callback != NULL) {
        ctx->callback(ctx->owner, event, ctx->callback_arg);
    }
}
#endif

error_code_t im_step_motor_init(im_step_motor_t *motor,
    const im_step_motor_config_t *config,
    const im_step_motor_port_config_t *port_config)
{
    struct im_step_motor_context *ctx = NULL;
    im_step_motor_caps_t caps;
    uintptr_t flags;
    uint64_t max_interval;
    size_t i;
    error_code_t ret;

    if (motor == NULL || config == NULL || port_config == NULL ||
        config->steps_per_revolution_positive == 0U ||
        config->steps_per_revolution_negative == 0U ||
        port_config->tcu_tick_hz == 0U) {
        return IM_ERR_INVALID_PARAM;
    }
    (void)im_step_motor_caps_get(&caps);
    if (config->hold_after_init && !caps.supports_hold) {
        return IM_ERR_UNSUPPORTED;
    }
    max_interval = (65535ULL * 1000000ULL) / port_config->tcu_tick_hz;
    if (max_interval < caps.min_step_interval_us || max_interval > UINT32_MAX) {
        return IM_ERR_INVALID_PARAM;
    }
    local_irq_save(flags);
    if (motor->context != NULL) {
        local_irq_restore(flags);
        return IM_ERR_ALREADY_EXISTS;
    }
    for (i = 0U; i < sizeof(s_contexts) / sizeof(s_contexts[0]); i++) {
        if (s_contexts[i].owner == NULL) {
            ctx = &s_contexts[i];
            memset(ctx, 0, sizeof(*ctx));
            ctx->owner = motor;
            break;
        }
    }
    local_irq_restore(flags);
    if (ctx == NULL) {
        return IM_ERR_NO_MEMORY;
    }
    ctx->config = *config;
    ctx->max_interval_us = (uint32_t)max_interval;
#if defined(CONFIG_MIDDLEWARE_STEP_MOTOR_BACKEND_GPIO)
    im_step_motor_gpio_port_config_t gpio_port = {
        .phase_a = port_config->gpio_phase_a,
        .phase_b = port_config->gpio_phase_b,
        .phase_c = port_config->gpio_phase_c,
        .phase_d = port_config->gpio_phase_d,
        .drive_strength = port_config->phase_drive_strength,
        .manage_phase_pins = port_config->manage_phase_pins,
        .tcu_channel = port_config->tcu_channel,
        .tcu_tick_hz = port_config->tcu_tick_hz,
    };
    ret = im_step_motor_gpio_init(&ctx->backend, &gpio_port);
#else
    /* Keep the existing PWM ramp and idle timer behavior unchanged. */
    if (config->ramp_start_period_us > ctx->max_interval_us ||
        ctx->max_interval_us < 200U) {
        ret = IM_ERR_INVALID_PARAM;
    } else {
        ret = im_step_motor_pwm_init(&ctx->backend, config, port_config);
    }
    if (ret == IM_OK) {
        ret = im_step_motor_pwm_callback_register(&ctx->backend, motor_pwm_event, ctx);
        if (ret != IM_OK) {
            (void)im_step_motor_pwm_deinit(&ctx->backend);
        }
    }
#endif
    if (ret != IM_OK) {
        IM_LOGE("motor backend=%s init failed ret=%d", caps.name, (int)ret);
        local_irq_save(flags);
        memset(ctx, 0, sizeof(*ctx));
        local_irq_restore(flags);
        return ret;
    }
    local_irq_save(flags);
    motor->context = ctx;
    local_irq_restore(flags);
    IM_LOGI("motor backend=%s | quantum=%u logical steps/output | min=%u max=%u us/output | default stop=%u",
            caps.name, (unsigned int)caps.step_quantum,
            (unsigned int)caps.min_step_interval_us, (unsigned int)ctx->max_interval_us,
            (unsigned int)caps.default_stop_mode);
    return IM_OK;
}

error_code_t im_step_motor_deinit(im_step_motor_t *motor)
{
    struct im_step_motor_context *ctx;
    uintptr_t flags;
    error_code_t ret = motor_context_get(motor, &ctx);
    if (ret != IM_OK) {
        return ret;
    }
#if defined(CONFIG_MIDDLEWARE_STEP_MOTOR_BACKEND_GPIO)
    ret = im_step_motor_gpio_deinit(&ctx->backend);
#else
    ret = im_step_motor_pwm_deinit(&ctx->backend);
    if (ret == IM_ERR_BUSY) {
        return ret;
    }
#endif
    local_irq_save(flags);
    motor->context = NULL;
    memset(ctx, 0, sizeof(*ctx));
    local_irq_restore(flags);
    return ret;
}

static error_code_t motor_period_convert(const struct im_step_motor_context *ctx,
    uint32_t period_us, uint32_t *native_interval, bool *limited)
{
    im_step_motor_caps_t caps;
    uint64_t interval;
    if (period_us == 0U) {
        return IM_ERR_INVALID_PARAM;
    }
    (void)im_step_motor_caps_get(&caps);
    interval = (uint64_t)period_us * caps.step_quantum;
    *limited = interval < caps.min_step_interval_us || interval > ctx->max_interval_us;
    if (*limited && !ctx->config.allow_period_clamp) {
        return IM_ERR_INVALID_PARAM;
    }
    if (interval < caps.min_step_interval_us) {
        interval = caps.min_step_interval_us;
    } else if (interval > ctx->max_interval_us) {
        interval = ctx->max_interval_us;
    }
    *native_interval = (uint32_t)interval;
    return IM_OK;
}

static error_code_t motor_command(im_step_motor_t *motor,
    im_step_motor_direction_t direction, uint32_t steps,
    uint32_t period_us, bool continuous)
{
    struct im_step_motor_context *ctx;
    im_step_motor_caps_t caps;
    uint64_t accepted;
    uint32_t interval;
    bool limited;
    uintptr_t flags;
    error_code_t ret = motor_context_get(motor, &ctx);
    if (ret != IM_OK) {
        return ret;
    }
    if ((direction != IM_STEP_MOTOR_DIRECTION_POSITIVE &&
         direction != IM_STEP_MOTOR_DIRECTION_NEGATIVE) ||
        (!continuous && steps == 0U)) {
        return IM_ERR_INVALID_PARAM;
    }
    (void)im_step_motor_caps_get(&caps);
    if (continuous && !caps.supports_continuous) {
        return IM_ERR_UNSUPPORTED;
    }
    accepted = continuous ? 0U :
        (((uint64_t)steps + caps.step_quantum / 2U) / caps.step_quantum) * caps.step_quantum;
    if (!continuous && accepted == 0U) {
        accepted = caps.step_quantum;
    }
    if (accepted > UINT32_MAX) {
        return IM_ERR_INVALID_PARAM;
    }
    ret = motor_period_convert(ctx, period_us, &interval, &limited);
    if (ret != IM_OK) {
        return ret;
    }
    /* Backends provide their own interrupt protection for motion updates. */
#if defined(CONFIG_MIDDLEWARE_STEP_MOTOR_BACKEND_GPIO)
    /* The GPIO AD,A,AB,... sequence rotates opposite to the PWM sine table. */
    im_step_motor_gpio_direction_t gpio_direction =
        direction == IM_STEP_MOTOR_DIRECTION_POSITIVE ?
        IM_STEP_MOTOR_GPIO_DIRECTION_NEGATIVE : IM_STEP_MOTOR_GPIO_DIRECTION_POSITIVE;
    ret = continuous ?
        im_step_motor_gpio_run(&ctx->backend, gpio_direction, interval) :
        im_step_motor_gpio_move_update(&ctx->backend, gpio_direction,
            (uint32_t)(accepted / caps.step_quantum), interval);
#else
    ret = continuous ?
        im_step_motor_pwm_run(&ctx->backend, direction, interval) :
        im_step_motor_pwm_move_steps(&ctx->backend, direction, (uint32_t)accepted, interval);
#endif
    if (ret == IM_OK) {
        /* Publish accepted metadata in a short critical section. */
        local_irq_save(flags);
        ctx->requested_period_us = period_us;
        ctx->target_interval_us = interval;
        ctx->period_limited = limited;
        ctx->command_steps = (uint32_t)accepted;
        local_irq_restore(flags);
    }
    return ret;
}

error_code_t im_step_motor_run(im_step_motor_t *motor,
    im_step_motor_direction_t direction, uint32_t target_period_us)
{
    return motor_command(motor, direction, 0U, target_period_us, true);
}

error_code_t im_step_motor_move_steps(im_step_motor_t *motor,
    im_step_motor_direction_t direction, uint32_t step_count, uint32_t target_period_us)
{
    return motor_command(motor, direction, step_count, target_period_us, false);
}

error_code_t im_step_motor_move_update(im_step_motor_t *motor,
    im_step_motor_direction_t direction, uint32_t step_count, uint32_t target_period_us)
{
    return motor_command(motor, direction, step_count, target_period_us, false);
}

error_code_t im_step_motor_move_angle(im_step_motor_t *motor,
    im_step_motor_direction_t direction, float angle_degrees, uint32_t target_period_us)
{
    struct im_step_motor_context *ctx;
    im_step_motor_caps_t caps;
    double steps;
    uint64_t native_steps;
    uint32_t calibration;
    error_code_t ret = motor_context_get(motor, &ctx);
    if (ret != IM_OK) {
        return ret;
    }
    if (!isfinite(angle_degrees)) {
        return IM_ERR_INVALID_PARAM;
    }
    if (angle_degrees <= 0.0f) {
        return im_step_motor_stop(motor, IM_STEP_MOTOR_STOP_DEFAULT);
    }
    if (direction != IM_STEP_MOTOR_DIRECTION_POSITIVE &&
        direction != IM_STEP_MOTOR_DIRECTION_NEGATIVE) {
        return IM_ERR_INVALID_PARAM;
    }
    (void)im_step_motor_caps_get(&caps);
    calibration = direction == IM_STEP_MOTOR_DIRECTION_POSITIVE ?
        ctx->config.steps_per_revolution_positive : ctx->config.steps_per_revolution_negative;
    steps = ((double)angle_degrees * calibration) / (360.0 * caps.step_quantum);
    if (!isfinite(steps) || steps > UINT32_MAX / caps.step_quantum) {
        return IM_ERR_INVALID_PARAM;
    }
    native_steps = (uint64_t)(steps + 0.5);
    if (native_steps == 0U) {
        native_steps = 1U;
    }
    if (native_steps * caps.step_quantum > UINT32_MAX) {
        return IM_ERR_INVALID_PARAM;
    }
    return motor_command(motor, direction, (uint32_t)(native_steps * caps.step_quantum),
                          target_period_us, false);
}

error_code_t im_step_motor_stop(im_step_motor_t *motor, im_step_motor_stop_mode_t mode)
{
    struct im_step_motor_context *ctx;
    im_step_motor_caps_t caps;
    error_code_t ret = motor_context_get(motor, &ctx);
    if (ret != IM_OK) {
        return ret;
    }
    (void)im_step_motor_caps_get(&caps);
    if (mode == IM_STEP_MOTOR_STOP_DEFAULT) {
        mode = caps.default_stop_mode;
    }
    if (mode != IM_STEP_MOTOR_STOP_DISABLE_OUTPUT &&
        mode != IM_STEP_MOTOR_STOP_IMMEDIATE_HOLD &&
        mode != IM_STEP_MOTOR_STOP_DECELERATED) {
        return IM_ERR_INVALID_PARAM;
    }
    if ((mode == IM_STEP_MOTOR_STOP_IMMEDIATE_HOLD && !caps.supports_hold) ||
        (mode == IM_STEP_MOTOR_STOP_DECELERATED && !caps.supports_acceleration)) {
        return IM_ERR_UNSUPPORTED;
    }
#if defined(CONFIG_MIDDLEWARE_STEP_MOTOR_BACKEND_GPIO)
    return im_step_motor_gpio_stop(&ctx->backend);
#else
    return im_step_motor_pwm_stop(&ctx->backend, mode);
#endif
}

error_code_t im_step_motor_period_update(im_step_motor_t *motor, uint32_t target_period_us)
{
    struct im_step_motor_context *ctx;
    uint32_t interval;
    bool limited;
    uintptr_t flags;
    error_code_t ret = motor_context_get(motor, &ctx);
    if (ret != IM_OK) {
        return ret;
    }
    ret = motor_period_convert(ctx, target_period_us, &interval, &limited);
    if (ret != IM_OK) {
        return ret;
    }
    local_irq_save(flags);
#if defined(CONFIG_MIDDLEWARE_STEP_MOTOR_BACKEND_GPIO)
    ret = im_step_motor_gpio_period_update(&ctx->backend, interval);
#else
    ret = im_step_motor_pwm_period_update(&ctx->backend, interval);
#endif
    if (ret == IM_OK) {
        ctx->requested_period_us = target_period_us;
        ctx->target_interval_us = interval;
        ctx->period_limited = limited;
    }
    local_irq_restore(flags);
    return ret;
}

error_code_t im_step_motor_output_enable(im_step_motor_t *motor)
{
    struct im_step_motor_context *ctx;
    error_code_t ret = motor_context_get(motor, &ctx);
    if (ret != IM_OK) {
        return ret;
    }
#if defined(CONFIG_MIDDLEWARE_STEP_MOTOR_BACKEND_GPIO)
    return IM_ERR_UNSUPPORTED;
#else
    return im_step_motor_pwm_output_enable(&ctx->backend);
#endif
}

error_code_t im_step_motor_output_disable(im_step_motor_t *motor)
{
    return im_step_motor_stop(motor, IM_STEP_MOTOR_STOP_DISABLE_OUTPUT);
}

error_code_t im_step_motor_status_get(const im_step_motor_t *motor,
                                      im_step_motor_status_t *status_out)
{
    struct im_step_motor_context *ctx;
    im_step_motor_caps_t caps;
    uintptr_t flags;
    error_code_t ret;
    if (status_out == NULL) {
        return IM_ERR_INVALID_PARAM;
    }
    ret = motor_context_get(motor, &ctx);
    if (ret != IM_OK) {
        return ret;
    }
    (void)im_step_motor_caps_get(&caps);
    local_irq_save(flags);
    memset(status_out, 0, sizeof(*status_out));
#if defined(CONFIG_MIDDLEWARE_STEP_MOTOR_BACKEND_GPIO)
    im_step_motor_gpio_status_t status;
    ret = im_step_motor_gpio_status_get(&ctx->backend, &status);
    if (ret == IM_OK) {
        status_out->busy = status.busy;
        status_out->state = status.error_code != IM_OK ? IM_STEP_MOTOR_STATE_ERROR :
            (status.busy ? IM_STEP_MOTOR_STATE_RUNNING : IM_STEP_MOTOR_STATE_IDLE);
        status_out->direction = status.direction == IM_STEP_MOTOR_GPIO_DIRECTION_NEGATIVE ?
            IM_STEP_MOTOR_DIRECTION_POSITIVE : IM_STEP_MOTOR_DIRECTION_NEGATIVE;
        status_out->output_enabled = status.output_mask != 0U;
        status_out->remaining_steps = status.remaining_steps * caps.step_quantum;
        status_out->total_positive_steps = status.total_negative_steps * caps.step_quantum;
        status_out->total_negative_steps = status.total_positive_steps * caps.step_quantum;
        status_out->position_steps = (int64_t)status_out->total_positive_steps -
                                    (int64_t)status_out->total_negative_steps;
        status_out->current_step_interval_us = status.step_period_us;
        status_out->current_period_us =
            (status.step_period_us + caps.step_quantum - 1U) / caps.step_quantum;
        status_out->error_code = status.error_code;
    }
#else
    ret = im_step_motor_pwm_status_get(&ctx->backend, status_out);
    status_out->current_step_interval_us = status_out->current_period_us;
    status_out->target_step_interval_us = status_out->target_period_us;
#endif
    if (ret == IM_OK) {
        status_out->step_quantum = caps.step_quantum;
        status_out->position_steps += ctx->position_offset;
        status_out->requested_period_us = ctx->requested_period_us;
#if defined(CONFIG_MIDDLEWARE_STEP_MOTOR_BACKEND_GPIO)
        status_out->target_step_interval_us = ctx->target_interval_us;
        status_out->target_period_us =
            (ctx->target_interval_us + caps.step_quantum - 1U) / caps.step_quantum;
#endif
        status_out->period_limited = ctx->period_limited;
        status_out->command_steps = ctx->command_steps;
    }
    local_irq_restore(flags);
    return ret;
}

error_code_t im_step_motor_position_get(const im_step_motor_t *motor,
                                        int64_t *position_steps_out)
{
    im_step_motor_status_t status;
    error_code_t ret;
    if (position_steps_out == NULL) {
        return IM_ERR_INVALID_PARAM;
    }
    ret = im_step_motor_status_get(motor, &status);
    if (ret == IM_OK) {
        *position_steps_out = status.position_steps;
    }
    return ret;
}

error_code_t im_step_motor_position_set(im_step_motor_t *motor, int64_t position_steps)
{
    struct im_step_motor_context *ctx;
    im_step_motor_status_t status;
    uintptr_t flags;
    error_code_t ret = motor_context_get(motor, &ctx);
    if (ret != IM_OK) {
        return ret;
    }
    local_irq_save(flags);
    ret = im_step_motor_status_get(motor, &status);
    if (ret == IM_OK && status.busy) {
        ret = IM_ERR_BUSY;
    }
    if (ret == IM_OK) {
        ctx->position_offset = position_steps -
            ((int64_t)status.total_positive_steps - (int64_t)status.total_negative_steps);
    }
    local_irq_restore(flags);
    return ret;
}

error_code_t im_step_motor_callback_register(im_step_motor_t *motor,
    im_step_motor_event_callback_t callback, void *user_data)
{
    struct im_step_motor_context *ctx;
    error_code_t ret = motor_context_get(motor, &ctx);
    if (ret != IM_OK) {
        return ret;
    }
#if defined(CONFIG_MIDDLEWARE_STEP_MOTOR_BACKEND_GPIO)
    (void)user_data;
    return callback == NULL ? IM_OK : IM_ERR_UNSUPPORTED;
#else
    uintptr_t flags;
    local_irq_save(flags);
    ctx->callback = callback;
    ctx->callback_arg = user_data;
    local_irq_restore(flags);
    return IM_OK;
#endif
}
