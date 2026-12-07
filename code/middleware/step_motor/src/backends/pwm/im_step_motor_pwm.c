#include "im_step_motor_pwm.h"

#include <string.h>

#include "im_step_motor_internal.h"

#define IM_STEP_MOTOR_MIN_PERIOD_US 1U
#define IM_STEP_MOTOR_INITIAL_PERIOD_US 200U
#define IM_STEP_MOTOR_SINE_MAX      5100

/* Quarter-wave lookup table for the 256-step electrical angle. */
static const int16_t s_sine_quarter[] = {
       0,  120,  260,  381,  500,  620,  739,  880,
    1000, 1120, 1240, 1361, 1480, 1600, 1721, 1840,
    1960, 2060, 2180, 2301, 2400, 2520, 2619, 2720,
    2841, 2940, 3040, 3140, 3241, 3340, 3421, 3520,
    3601, 3700, 3781, 3860, 3940, 4020, 4100, 4160,
    4240, 4300, 4380, 4440, 4499, 4560, 4620, 4660,
    4719, 4761, 4800, 4840, 4880, 4920, 4941, 4980,
    5000, 5020, 5040, 5060, 5079, 5079, 5100, 5100,
    5100,
};

_Static_assert((sizeof(s_sine_quarter) / sizeof(s_sine_quarter[0])) ==
               (IM_STEP_MOTOR_MICROSTEP_COUNT / 4U + 1U),
               "step motor sine table must cover one quarter wave");

static error_code_t im_step_motor_validate_config(const im_step_motor_config_t *config)
{
    if ((config == NULL) ||
        (config->steps_per_revolution_positive == 0U) ||
        (config->steps_per_revolution_negative == 0U) ||
        (config->ramp_start_period_us == 0U) ||
        (config->ramp_period_step_us == 0U) ||
        (config->hold_duty_scale > config->start_align_duty_scale) ||
        (config->start_align_duty_scale > config->run_duty_scale) ||
        ((config->hold_duty_scale < config->run_duty_scale) &&
         (config->drive_ramp_step_scale == 0U)) ||
        ((config->hold_duty_scale < config->run_duty_scale) &&
         (config->stop_ramp_step_scale == 0U))) {
        return IM_ERR_INVALID_PARAM;
    }

    return IM_OK;
}

static error_code_t im_step_motor_validate(const im_step_motor_pwm_t *motor)
{
    const im_step_motor_pwm_t *ctx;

    if (motor == NULL) {
        return IM_ERR_INVALID_PARAM;
    }
    ctx = motor;
    if (ctx->state == IM_STEP_MOTOR_STATE_UNINITIALIZED) {
        return IM_ERR_NOT_READY;
    }
    return IM_OK;
}

static uintptr_t im_step_motor_critical_enter(const im_step_motor_pwm_t *ctx)
{
    return im_step_motor_port_critical_enter(&ctx->port);
}

static void im_step_motor_critical_exit(const im_step_motor_pwm_t *ctx,
                                        uintptr_t critical_state)
{
    im_step_motor_port_critical_exit(&ctx->port, critical_state);
}

static bool im_step_motor_is_motion_active(const im_step_motor_pwm_t *ctx)
{
    return ctx->state == IM_STEP_MOTOR_STATE_PRECHARGE ||
           ctx->state == IM_STEP_MOTOR_STATE_ACCELERATING ||
           ctx->state == IM_STEP_MOTOR_STATE_RUNNING ||
           ctx->state == IM_STEP_MOTOR_STATE_DECELERATING;
}

static bool im_step_motor_is_busy(const im_step_motor_pwm_t *ctx)
{
    return ctx->command_active || im_step_motor_is_motion_active(ctx);
}

/*
 * Generate the four bridge compare values for one electrical phase index.
 * The common-mode offset keeps all bridge outputs in a valid edge-aligned
 * PWM range while the signed differences A-C and B-D carry the two coil
 * current commands, matching the legacy SDK's logical output order.
 */
static im_step_motor_pwm_output_t im_step_motor_phase_output_at(
    uint16_t phase_index,
    uint16_t duty_scale)
{
    uint16_t index = phase_index & (IM_STEP_MOTOR_MICROSTEP_COUNT - 1U);
    uint16_t quadrant = index / 64U;
    uint16_t offset = index % 64U;
    int16_t sine = s_sine_quarter[offset];
    int16_t cosine = s_sine_quarter[64U - offset];
    int16_t coil_a;
    int16_t coil_b;
    int32_t scaled_a;
    int32_t scaled_b;
    int32_t max_component;
    int32_t base_twice;
    im_step_motor_pwm_output_t output;

    switch (quadrant) {
    case 0U:
        coil_a = sine;
        coil_b = cosine;
        break;
    case 1U:
        coil_a = cosine;
        coil_b = (int16_t)-sine;
        break;
    case 2U:
        coil_a = (int16_t)-sine;
        coil_b = (int16_t)-cosine;
        break;
    default:
        coil_a = (int16_t)-cosine;
        coil_b = sine;
        break;
    }

    scaled_a = ((int32_t)coil_a * duty_scale) / IM_STEP_MOTOR_SINE_MAX;
    scaled_b = ((int32_t)coil_b * duty_scale) / IM_STEP_MOTOR_SINE_MAX;
    max_component = scaled_a;
    if (-scaled_a > max_component) {
        max_component = -scaled_a;
    }
    if (scaled_b > max_component) {
        max_component = scaled_b;
    }
    if (-scaled_b > max_component) {
        max_component = -scaled_b;
    }
    base_twice = (2 * (int32_t)IM_STEP_MOTOR_DUTY_SCALE_MAX) -
                 max_component;
    output.phase_a = (uint16_t)((base_twice + scaled_a + 1) / 2);
    output.phase_b = (uint16_t)((base_twice + scaled_b + 1) / 2);
    output.phase_c = (uint16_t)((base_twice - scaled_a + 1) / 2);
    output.phase_d = (uint16_t)((base_twice - scaled_b + 1) / 2);
    return output;
}

static im_step_motor_pwm_output_t im_step_motor_phase_output(
    const im_step_motor_pwm_t *ctx, uint16_t duty_scale)
{
    return im_step_motor_phase_output_at(ctx->phase_index, duty_scale);
}

/*
 * Generate the final holding waveform from the last actual running phase.
 * Unlike the running waveform, holding scales all four compare values so
 * hold_duty_scale is the maximum single-output duty.
 */
static im_step_motor_pwm_output_t im_step_motor_hold_output(const im_step_motor_pwm_t *ctx)
{
    im_step_motor_pwm_output_t full_output = im_step_motor_phase_output_at(
        ctx->last_output_phase_index, IM_STEP_MOTOR_DUTY_SCALE_MAX);
    im_step_motor_pwm_output_t output;
    uint32_t hold_scale = ctx->config.hold_duty_scale;

    output.phase_a = (uint16_t)(((uint32_t)full_output.phase_a * hold_scale) /
                                IM_STEP_MOTOR_DUTY_SCALE_MAX);
    output.phase_b = (uint16_t)(((uint32_t)full_output.phase_b * hold_scale) /
                                IM_STEP_MOTOR_DUTY_SCALE_MAX);
    output.phase_c = (uint16_t)(((uint32_t)full_output.phase_c * hold_scale) /
                                IM_STEP_MOTOR_DUTY_SCALE_MAX);
    output.phase_d = (uint16_t)(((uint32_t)full_output.phase_d * hold_scale) /
                                IM_STEP_MOTOR_DUTY_SCALE_MAX);

    /* Preserve a non-zero compare value when holding is enabled. */
    if (hold_scale > 0U) {
        if (full_output.phase_a > 0U && output.phase_a == 0U) {
            output.phase_a = 1U;
        }
        if (full_output.phase_b > 0U && output.phase_b == 0U) {
            output.phase_b = 1U;
        }
        if (full_output.phase_c > 0U && output.phase_c == 0U) {
            output.phase_c = 1U;
        }
        if (full_output.phase_d > 0U && output.phase_d == 0U) {
            output.phase_d = 1U;
        }
    }

    return output;
}

/* Match the legacy current-ramp bands for both startup and stopping. */
static uint16_t im_step_motor_duty_ramp_step(uint16_t duty, uint16_t high_duty_step)
{
    if (duty <= IM_STEP_MOTOR_DUTY_20) {
        return IM_STEP_MOTOR_DUTY_0_3;
    }
    if (duty <= IM_STEP_MOTOR_DUTY_50) {
        return IM_STEP_MOTOR_DUTY_0_5;
    }
    if (duty <= IM_STEP_MOTOR_DUTY_70) {
        return IM_STEP_MOTOR_DUTY_1;
    }
    return high_duty_step;
}

static void im_step_motor_duty_ramp_up(im_step_motor_pwm_t *ctx, uint16_t target)
{
    uint16_t step;
    uint32_t next;

    if (ctx->current_duty_scale >= target) {
        return;
    }

    step = im_step_motor_duty_ramp_step(ctx->current_duty_scale,
                                        ctx->config.drive_ramp_step_scale);
    next = (uint32_t)ctx->current_duty_scale + step;
    ctx->current_duty_scale = next >= target ? target : (uint16_t)next;
}

static void im_step_motor_duty_ramp_down(im_step_motor_pwm_t *ctx, uint16_t target)
{
    uint16_t step;

    if (ctx->current_duty_scale <= target) {
        ctx->current_duty_scale = target;
        return;
    }
    step = im_step_motor_duty_ramp_step(ctx->current_duty_scale,
                                        ctx->config.stop_ramp_step_scale);
    if ((uint16_t)(ctx->current_duty_scale - target) <= step) {
        ctx->current_duty_scale = target;
    } else {
        ctx->current_duty_scale = (uint16_t)(ctx->current_duty_scale - step);
    }
}

static error_code_t im_step_motor_hold_apply(im_step_motor_pwm_t *ctx)
{
    im_step_motor_pwm_output_t output = im_step_motor_hold_output(ctx);
    error_code_t ret = im_step_motor_port_pwm_apply(&ctx->port, &output);

    if (ret == IM_OK) {
        ctx->current_duty_scale = ctx->config.hold_duty_scale;
    }

    return ret;
}

static void im_step_motor_notify(im_step_motor_pwm_t *motor,
                                 im_step_motor_pwm_t *ctx,
                                 im_step_motor_event_t event)
{
    if (ctx->callback != NULL) {
        ctx->callback(motor, event, ctx->callback_arg);
    }
}

static void im_step_motor_fail(im_step_motor_pwm_t *motor,
                               im_step_motor_pwm_t *ctx,
                               error_code_t error)
{
    /* Stop hardware first, then publish the terminal error state. */
    im_step_motor_port_timer_stop(&ctx->port);
    im_step_motor_port_output_disable(&ctx->port);
    ctx->output_enabled = false;
    ctx->finish_pending = false;
    ctx->state = IM_STEP_MOTOR_STATE_ERROR;
    ctx->error_code = error;
    im_step_motor_notify(motor, ctx, IM_STEP_MOTOR_EVENT_ERROR);
}

static uint32_t im_step_motor_next_period(const im_step_motor_pwm_t *ctx)
{
    uint32_t period = ctx->current_period_us;

    /*
     * A finite move must leave enough microsteps for deceleration.  A stop
     * request uses the same slow-period target before the motor is held.
     */
    if (ctx->stop_requested ||
        (ctx->remaining_steps > 0U &&
         ctx->remaining_steps <=
             (ctx->config.ramp_start_period_us -
              (period < ctx->config.ramp_start_period_us ? period :
               ctx->config.ramp_start_period_us) +
              ctx->config.ramp_period_step_us - 1U) /
                 ctx->config.ramp_period_step_us)) {
        if (period < ctx->config.ramp_start_period_us) {
            uint32_t next = period + ctx->config.ramp_period_step_us;

            return next > ctx->config.ramp_start_period_us ?
                   ctx->config.ramp_start_period_us : next;
        }

        return period;
    }

    if (period > ctx->target_period_us) {
        uint32_t delta = period - ctx->target_period_us;

        return delta <= ctx->config.ramp_period_step_us ?
               ctx->target_period_us : period - ctx->config.ramp_period_step_us;
    }

    if (period < ctx->target_period_us) {
        uint32_t delta = ctx->target_period_us - period;

        return delta <= ctx->config.ramp_period_step_us ?
               ctx->target_period_us : period + ctx->config.ramp_period_step_us;
    }

    return period;
}

/*
 * TCU callback for one motion tick.  The callback writes the current phase,
 * updates duty for the next tick, advances the angle, and schedules that tick.
 */
static void im_step_motor_pwm_tick(void *arg)
{
    im_step_motor_pwm_t *motor = (im_step_motor_pwm_t *)arg;
    im_step_motor_pwm_t *ctx;
    im_step_motor_pwm_output_t output;
    uint32_t next_period_us;
    error_code_t ret;

    if (motor == NULL) {
        return;
    }

    ctx = motor;
    if (ctx->state == IM_STEP_MOTOR_STATE_UNINITIALIZED ||
        ctx->state == IM_STEP_MOTOR_STATE_ERROR ||
        ctx->command_active || !ctx->output_enabled ||
        !im_step_motor_is_motion_active(ctx)) {
        return;
    }

    if (ctx->finish_pending ||
        (ctx->stop_requested &&
         ctx->current_period_us >= ctx->config.ramp_start_period_us)) {
        im_step_motor_event_t event = ctx->stop_requested ?
            IM_STEP_MOTOR_EVENT_STOPPED : IM_STEP_MOTOR_EVENT_MOVE_COMPLETE;

        /* Lock the last output phase once the final interval or stop ramp ends. */
        ret = im_step_motor_hold_apply(ctx);
        if (ret != IM_OK) {
            im_step_motor_fail(motor, ctx, ret);
            return;
        }
        ctx->finish_pending = false;
        ctx->stop_requested = false;
        ctx->precharge_ticks = 0U;
        ctx->state = IM_STEP_MOTOR_STATE_HOLDING;
        /* Keep the TCU running while held, as in the legacy SDK. */
        im_step_motor_notify(motor, ctx, event);
        return;
    }

    if (!ctx->stop_requested && ctx->precharge_ticks > 0U) {
        /* Build starting torque without advancing the electrical phase. */
        ctx->state = IM_STEP_MOTOR_STATE_PRECHARGE;
        ctx->precharge_ticks--;
        output = im_step_motor_phase_output_at(
            ctx->last_output_phase_index, ctx->current_duty_scale);
        ret = im_step_motor_port_pwm_apply(&ctx->port, &output);
        if (ret != IM_OK) {
            im_step_motor_fail(motor, ctx, ret);
            return;
        }
        im_step_motor_duty_ramp_up(ctx, ctx->config.start_align_duty_scale);
        if (ctx->precharge_ticks == 0U &&
            ctx->current_duty_scale < ctx->config.start_align_duty_scale) {
            ctx->precharge_ticks = 1U;
        }
        return;
    }

    output = im_step_motor_phase_output(ctx, ctx->current_duty_scale);
    ret = im_step_motor_port_pwm_apply(&ctx->port, &output);
    if (ret != IM_OK) {
        im_step_motor_fail(motor, ctx, ret);
        return;
    }

    /* Save the phase that was actually written before advancing the index. */
    ctx->last_output_phase_index = ctx->phase_index;

    /* As in the legacy SDK, adjust the drive duty after writing this step. */
    if (ctx->stop_requested) {
        im_step_motor_duty_ramp_down(ctx, ctx->config.hold_duty_scale);
    } else {
        im_step_motor_duty_ramp_up(ctx, ctx->config.run_duty_scale);
    }

    if (ctx->direction == IM_STEP_MOTOR_DIRECTION_POSITIVE) {
        ctx->phase_index = (uint16_t)((ctx->phase_index + 1U) & 0xFFU);
        ctx->position_steps++;
        ctx->total_positive_steps++;
    } else {
        ctx->phase_index = (ctx->phase_index == 0U) ? 255U :
                           (uint16_t)(ctx->phase_index - 1U);
        ctx->position_steps--;
        ctx->total_negative_steps++;
    }

    if (ctx->remaining_steps > 0U) {
        ctx->remaining_steps--;
        if (ctx->remaining_steps == 0U) {
            /* As in the legacy SDK, apply hold on the next tick, not this one. */
            ctx->finish_pending = true;
            return;
        }
    }

    next_period_us = im_step_motor_next_period(ctx);
    if (next_period_us != ctx->current_period_us) {
        ctx->current_period_us = next_period_us;
        ret = im_step_motor_port_period_update(&ctx->port, next_period_us);
        if (ret != IM_OK) {
            im_step_motor_fail(motor, ctx, ret);
            return;
        }
    }
    if (ctx->stop_requested || ctx->current_period_us != ctx->target_period_us) {
        ctx->state =
            ctx->stop_requested ? IM_STEP_MOTOR_STATE_DECELERATING :
            (ctx->current_period_us > ctx->target_period_us ?
             IM_STEP_MOTOR_STATE_ACCELERATING :
             IM_STEP_MOTOR_STATE_DECELERATING);
    } else {
        ctx->state = IM_STEP_MOTOR_STATE_RUNNING;
    }
}

static error_code_t im_step_motor_start_motion(im_step_motor_pwm_t *motor,
                                               im_step_motor_direction_t direction,
                                               uint32_t steps,
                                               bool continuous,
                                               uint32_t target_period_us)
{
    im_step_motor_pwm_t *ctx = motor;
    im_step_motor_pwm_output_t output;
    uintptr_t critical_state;
    uint32_t applied_period_us;
    bool output_was_enabled;
    error_code_t ret;

    if ((direction > IM_STEP_MOTOR_DIRECTION_POSITIVE) ||
        (target_period_us < IM_STEP_MOTOR_MIN_PERIOD_US)) {
        return IM_ERR_INVALID_PARAM;
    }

    /* Reserve the instance before touching hardware outside the critical section. */
    critical_state = im_step_motor_critical_enter(ctx);
    if (ctx->state == IM_STEP_MOTOR_STATE_ERROR) {
        im_step_motor_critical_exit(ctx, critical_state);
        return IM_ERR_NOT_READY;
    }
    if (ctx->command_active) {
        im_step_motor_critical_exit(ctx, critical_state);
        return IM_ERR_BUSY;
    }
    if (im_step_motor_is_motion_active(ctx) && ctx->direction == direction) {
        /* Replace the remaining move without restarting, as in the legacy SDK. */
        ctx->target_period_us = target_period_us;
        ctx->remaining_steps = continuous ? 0U : steps;
        ctx->stop_requested = false;
        ctx->finish_pending = false;
        if (ctx->precharge_ticks > 0U ||
            ctx->current_duty_scale < ctx->config.start_align_duty_scale) {
            if (ctx->precharge_ticks == 0U) {
                /* Rebuild starting torque when a low-current stop is canceled. */
                ctx->precharge_ticks = 1U;
            }
            ctx->state = IM_STEP_MOTOR_STATE_PRECHARGE;
        } else if (ctx->current_period_us > target_period_us) {
            ctx->state = IM_STEP_MOTOR_STATE_ACCELERATING;
        } else if (ctx->current_period_us < target_period_us) {
            ctx->state = IM_STEP_MOTOR_STATE_DECELERATING;
        } else {
            ctx->state = IM_STEP_MOTOR_STATE_RUNNING;
        }
        im_step_motor_critical_exit(ctx, critical_state);
        return IM_OK;
    }
    /* Keep the free-running TCU count across restarts and direction changes. */
    applied_period_us = ctx->current_period_us;
    output_was_enabled = ctx->output_enabled;
    ctx->direction = direction;
    ctx->target_period_us = target_period_us;
    ctx->current_period_us =
        target_period_us < ctx->config.ramp_start_period_us ?
        ctx->config.ramp_start_period_us : target_period_us;
    ctx->remaining_steps = continuous ? 0U : steps;
    ctx->stop_requested = false;
    ctx->finish_pending = false;
    ctx->precharge_ticks = ctx->config.precharge_tick_count;
    ctx->current_duty_scale = ctx->config.hold_duty_scale;
    ctx->state = IM_STEP_MOTOR_STATE_PRECHARGE;
    ctx->command_active = true;
    output = im_step_motor_hold_output(ctx);
    im_step_motor_critical_exit(ctx, critical_state);

    if (!output_was_enabled) {
        ret = im_step_motor_port_output_enable(&ctx->port);
        if (ret != IM_OK) {
            goto start_fail;
        }
        critical_state = im_step_motor_critical_enter(ctx);
        ctx->output_enabled = true;
        im_step_motor_critical_exit(ctx, critical_state);
    }

    ret = im_step_motor_port_pwm_apply(&ctx->port, &output);
    if (ret != IM_OK) {
        goto start_fail;
    }
    if (applied_period_us != ctx->current_period_us) {
        ret = im_step_motor_port_period_update(&ctx->port, ctx->current_period_us);
        if (ret != IM_OK) {
            goto start_fail;
        }
        applied_period_us = ctx->current_period_us;
    }
    ret = im_step_motor_port_timer_start(&ctx->port);
    if (ret != IM_OK) {
        goto start_fail;
    }
    critical_state = im_step_motor_critical_enter(ctx);
    ctx->command_active = false;
    im_step_motor_critical_exit(ctx, critical_state);
    return ret;

start_fail:
    im_step_motor_port_timer_stop(&ctx->port);
    im_step_motor_port_output_disable(&ctx->port);
    critical_state = im_step_motor_critical_enter(ctx);
    ctx->output_enabled = false;
    ctx->state = IM_STEP_MOTOR_STATE_IDLE;
    /* Keep the cached period consistent with FULL if startup failed early. */
    ctx->current_period_us = applied_period_us;
    ctx->finish_pending = false;
    ctx->command_active = false;
    ctx->error_code = ret;
    im_step_motor_critical_exit(ctx, critical_state);
    return ret;
}

error_code_t im_step_motor_pwm_init(im_step_motor_pwm_t *motor,
                                const im_step_motor_config_t *config,
                                const im_step_motor_port_config_t *port_config)
{
    im_step_motor_pwm_t *ctx;
    error_code_t ret;

    if ((motor == NULL) || (port_config == NULL) ||
        (im_step_motor_validate_config(config) != IM_OK)) {
        return IM_ERR_INVALID_PARAM;
    }
    ctx = motor;
    if (ctx->state != IM_STEP_MOTOR_STATE_UNINITIALIZED) {
        return IM_ERR_ALREADY_EXISTS;
    }
    memset(ctx, 0, sizeof(*ctx));
    ctx->config = *config;
    ctx->direction = IM_STEP_MOTOR_DIRECTION_POSITIVE;
    ctx->current_period_us = IM_STEP_MOTOR_INITIAL_PERIOD_US;
    ctx->target_period_us = IM_STEP_MOTOR_INITIAL_PERIOD_US;
    ctx->state = config->hold_after_init ?
                 IM_STEP_MOTOR_STATE_HOLDING :
                 IM_STEP_MOTOR_STATE_IDLE;
    ctx->error_code = IM_OK;

    ret = im_step_motor_port_init(&ctx->port, port_config, im_step_motor_pwm_tick, motor);
    if (ret != IM_OK) {
        memset(ctx, 0, sizeof(*ctx));
        return ret;
    }
    if (config->hold_after_init) {
        ret = im_step_motor_hold_apply(ctx);
        if (ret != IM_OK) {
            im_step_motor_port_deinit(&ctx->port);
            memset(ctx, 0, sizeof(*ctx));
            return ret;
        }
        ret = im_step_motor_port_output_enable(&ctx->port);
        if (ret != IM_OK) {
            im_step_motor_port_deinit(&ctx->port);
            memset(ctx, 0, sizeof(*ctx));
            return ret;
        }
        ctx->output_enabled = true;
    }
    /* Start the idle TCU once; motion commands retain its current count. */
    ret = im_step_motor_port_period_update(&ctx->port, ctx->current_period_us);
    if (ret == IM_OK) {
        ret = im_step_motor_port_timer_start(&ctx->port);
    }
    if (ret != IM_OK) {
        im_step_motor_port_deinit(&ctx->port);
        memset(ctx, 0, sizeof(*ctx));
    }
    return ret;
}

error_code_t im_step_motor_pwm_deinit(im_step_motor_pwm_t *motor)
{
    im_step_motor_pwm_t *ctx;
    uintptr_t critical_state;
    error_code_t ret;

    ret = im_step_motor_validate(motor);
    if (ret != IM_OK) {
        return ret;
    }
    ctx = motor;
    critical_state = im_step_motor_critical_enter(ctx);
    if (ctx->command_active) {
        im_step_motor_critical_exit(ctx, critical_state);
        return IM_ERR_BUSY;
    }
    ctx->command_active = true;
    ctx->output_enabled = false;
    ctx->state = IM_STEP_MOTOR_STATE_IDLE;
    ctx->remaining_steps = 0U;
    ctx->stop_requested = false;
    ctx->finish_pending = false;
    im_step_motor_critical_exit(ctx, critical_state);
    im_step_motor_port_timer_stop(&ctx->port);
    im_step_motor_port_output_disable(&ctx->port);
    ret = im_step_motor_port_deinit(&ctx->port);
    memset(ctx, 0, sizeof(*ctx));
    return ret;
}

error_code_t im_step_motor_pwm_run(im_step_motor_pwm_t *motor,
                               im_step_motor_direction_t direction,
                               uint32_t target_period_us)
{
    error_code_t ret = im_step_motor_validate(motor);

    if (ret != IM_OK) {
        return ret;
    }

    return im_step_motor_start_motion(motor, direction, 0U, true, target_period_us);
}

error_code_t im_step_motor_pwm_move_steps(im_step_motor_pwm_t *motor,
                                      im_step_motor_direction_t direction,
                                      uint32_t step_count,
                                      uint32_t target_period_us)
{
    error_code_t ret = im_step_motor_validate(motor);

    if (ret != IM_OK) {
        return ret;
    }
    if (step_count == 0U) {
        return IM_ERR_INVALID_PARAM;
    }

    return im_step_motor_start_motion(motor, direction, step_count, false, target_period_us);
}

error_code_t im_step_motor_pwm_move_angle(im_step_motor_pwm_t *motor,
                                      im_step_motor_direction_t direction,
                                      float angle_degrees,
                                      uint32_t target_period_us)
{
    const im_step_motor_pwm_t *ctx;
    uint32_t steps_per_revolution;
    uint32_t steps;
    uintptr_t critical_state;
    error_code_t ret = im_step_motor_validate(motor);

    if (ret != IM_OK) {
        return ret;
    }
    if (angle_degrees <= 0.0f) {
        /* Match the legacy API: a non-positive angle requests a stop. */
        return im_step_motor_pwm_stop(motor, IM_STEP_MOTOR_STOP_DECELERATED);
    }
    if (direction > IM_STEP_MOTOR_DIRECTION_POSITIVE) {
        return IM_ERR_INVALID_PARAM;
    }
    ctx = motor;
    critical_state = im_step_motor_critical_enter(ctx);
    steps_per_revolution =
        direction == IM_STEP_MOTOR_DIRECTION_POSITIVE ?
        ctx->config.steps_per_revolution_positive :
        ctx->config.steps_per_revolution_negative;
    im_step_motor_critical_exit(ctx, critical_state);
    steps = (uint32_t)((angle_degrees * steps_per_revolution) / 360.0f + 0.5f);
    return im_step_motor_pwm_move_steps(motor, direction, steps == 0U ? 1U : steps, target_period_us);
}

error_code_t im_step_motor_pwm_stop(im_step_motor_pwm_t *motor,
                                im_step_motor_stop_mode_t mode)
{
    im_step_motor_pwm_t *ctx;
    uintptr_t critical_state;
    bool was_busy;
    error_code_t ret = im_step_motor_validate(motor);

    if (ret != IM_OK) {
        return ret;
    }
    if (mode > IM_STEP_MOTOR_STOP_DISABLE_OUTPUT) {
        return IM_ERR_INVALID_PARAM;
    }

    ctx = motor;
    critical_state = im_step_motor_critical_enter(ctx);
    if (ctx->command_active) {
        im_step_motor_critical_exit(ctx, critical_state);
        return IM_ERR_BUSY;
    }
    was_busy = im_step_motor_is_busy(ctx);

    if (mode == IM_STEP_MOTOR_STOP_DISABLE_OUTPUT) {
        /* Stop phase advancement and remove PWM drive; keep the TCU counting. */
        ctx->output_enabled = false;
        ctx->state = IM_STEP_MOTOR_STATE_IDLE;
        ctx->remaining_steps = 0U;
        ctx->stop_requested = false;
        ctx->finish_pending = false;
        ctx->command_active = true;
        im_step_motor_critical_exit(ctx, critical_state);
        ret = im_step_motor_port_output_disable(&ctx->port);
        critical_state = im_step_motor_critical_enter(ctx);
        ctx->command_active = false;
        im_step_motor_critical_exit(ctx, critical_state);
        if (ret == IM_OK) {
            im_step_motor_notify(motor, ctx, IM_STEP_MOTOR_EVENT_OUTPUT_DISABLED);
        }
        return ret;
    }
    if (mode == IM_STEP_MOTOR_STOP_IMMEDIATE_HOLD) {
        /* Stop stepping now and apply the final-phase holding waveform. */
        ctx->remaining_steps = 0U;
        ctx->stop_requested = false;
        ctx->finish_pending = false;
        ctx->state = IM_STEP_MOTOR_STATE_HOLDING;
        ctx->command_active = true;
        im_step_motor_critical_exit(ctx, critical_state);
        ret = im_step_motor_hold_apply(ctx);
        critical_state = im_step_motor_critical_enter(ctx);
        ctx->command_active = false;
        im_step_motor_critical_exit(ctx, critical_state);
        if (ret == IM_OK) {
            im_step_motor_notify(motor, ctx, IM_STEP_MOTOR_EVENT_STOPPED);
        }
        return ret;
    }
    if (!was_busy) {
        /* An idle motor has no ramp to finish; only refresh its hold output. */
        ctx->state = IM_STEP_MOTOR_STATE_HOLDING;
        im_step_motor_critical_exit(ctx, critical_state);
        return im_step_motor_hold_apply(ctx);
    }
    /* Match the legacy stop target; switch to hold once this period is reached. */
    ctx->stop_requested = true;
    ctx->remaining_steps = 0U;
    ctx->target_period_us =
        ctx->current_period_us < ctx->config.ramp_start_period_us ?
        ctx->config.ramp_start_period_us : ctx->current_period_us;
    ctx->state = IM_STEP_MOTOR_STATE_DECELERATING;
    ctx->command_active = false;
    im_step_motor_critical_exit(ctx, critical_state);
    return IM_OK;
}

error_code_t im_step_motor_pwm_period_update(im_step_motor_pwm_t *motor,
                                         uint32_t target_period_us)
{
    im_step_motor_pwm_t *ctx;
    error_code_t ret = im_step_motor_validate(motor);

    if (ret != IM_OK) {
        return ret;
    }
    if (target_period_us < IM_STEP_MOTOR_MIN_PERIOD_US) {
        return IM_ERR_INVALID_PARAM;
    }

    ctx = motor;
    {
        uintptr_t critical_state = im_step_motor_critical_enter(ctx);
        if (!im_step_motor_is_motion_active(ctx)) {
            im_step_motor_critical_exit(ctx, critical_state);
            return IM_ERR_NOT_READY;
        }
        ctx->target_period_us = target_period_us;
        im_step_motor_critical_exit(ctx, critical_state);
    }
    return IM_OK;
}

error_code_t im_step_motor_pwm_output_enable(im_step_motor_pwm_t *motor)
{
    im_step_motor_pwm_t *ctx;
    error_code_t ret = im_step_motor_validate(motor);

    if (ret != IM_OK) {
        return ret;
    }

    ctx = motor;
    {
        uintptr_t critical_state = im_step_motor_critical_enter(ctx);
        if (im_step_motor_is_busy(ctx)) {
            im_step_motor_critical_exit(ctx, critical_state);
            return IM_ERR_BUSY;
        }
        ctx->command_active = true;
        im_step_motor_critical_exit(ctx, critical_state);
    }
    ret = im_step_motor_hold_apply(ctx);
    if (ret == IM_OK) {
        ret = im_step_motor_port_output_enable(&ctx->port);
    }
    {
        uintptr_t critical_state = im_step_motor_critical_enter(ctx);
        ctx->command_active = false;
        if (ret == IM_OK) {
            ctx->output_enabled = true;
            ctx->state = IM_STEP_MOTOR_STATE_HOLDING;
        }
        im_step_motor_critical_exit(ctx, critical_state);
    }
    return ret;
}

error_code_t im_step_motor_pwm_output_disable(im_step_motor_pwm_t *motor)
{
    im_step_motor_pwm_t *ctx;
    error_code_t ret = im_step_motor_validate(motor);

    if (ret != IM_OK) {
        return ret;
    }

    ctx = motor;
    {
        uintptr_t critical_state = im_step_motor_critical_enter(ctx);
        if (ctx->command_active) {
            im_step_motor_critical_exit(ctx, critical_state);
            return IM_ERR_BUSY;
        }
        ctx->output_enabled = false;
        ctx->state = IM_STEP_MOTOR_STATE_IDLE;
        ctx->remaining_steps = 0U;
        ctx->stop_requested = false;
        ctx->finish_pending = false;
        ctx->command_active = true;
        im_step_motor_critical_exit(ctx, critical_state);
    }
    ret = im_step_motor_port_output_disable(&ctx->port);
    {
        uintptr_t critical_state = im_step_motor_critical_enter(ctx);
        ctx->command_active = false;
        im_step_motor_critical_exit(ctx, critical_state);
    }
    if (ret == IM_OK) {
        im_step_motor_notify(motor, ctx, IM_STEP_MOTOR_EVENT_OUTPUT_DISABLED);
    }
    return ret;
}

error_code_t im_step_motor_pwm_status_get(const im_step_motor_pwm_t *motor,
                                      im_step_motor_status_t *status_out)
{
    const im_step_motor_pwm_t *ctx;
    error_code_t ret;

    if (status_out == NULL) {
        return IM_ERR_INVALID_PARAM;
    }
    ret = im_step_motor_validate(motor);
    if (ret != IM_OK) {
        return ret;
    }
    ctx = motor;
    {
        uintptr_t critical_state = im_step_motor_critical_enter(ctx);
        status_out->state = ctx->state;
        status_out->direction = ctx->direction;
        status_out->output_enabled = ctx->output_enabled;
        status_out->busy = im_step_motor_is_motion_active(ctx);
        status_out->current_period_us = ctx->current_period_us;
        status_out->target_period_us = ctx->target_period_us;
        status_out->remaining_steps = ctx->remaining_steps;
        status_out->position_steps = ctx->position_steps;
        status_out->total_positive_steps = ctx->total_positive_steps;
        status_out->total_negative_steps = ctx->total_negative_steps;
        status_out->error_code = ctx->error_code;
        im_step_motor_critical_exit(ctx, critical_state);
    }
    return IM_OK;
}

error_code_t im_step_motor_pwm_position_get(const im_step_motor_pwm_t *motor,
                                        int64_t *position_steps_out)
{
    const im_step_motor_pwm_t *ctx;
    error_code_t ret;

    if (position_steps_out == NULL) {
        return IM_ERR_INVALID_PARAM;
    }
    ret = im_step_motor_validate(motor);
    if (ret != IM_OK) {
        return ret;
    }
    ctx = motor;
    {
        uintptr_t critical_state = im_step_motor_critical_enter(ctx);
        *position_steps_out = ctx->position_steps;
        im_step_motor_critical_exit(ctx, critical_state);
    }
    return IM_OK;
}

error_code_t im_step_motor_pwm_position_set(im_step_motor_pwm_t *motor,
                                        int64_t position_steps)
{
    im_step_motor_pwm_t *ctx;
    error_code_t ret = im_step_motor_validate(motor);

    if (ret != IM_OK) {
        return ret;
    }

    ctx = motor;
    {
        uintptr_t critical_state = im_step_motor_critical_enter(ctx);
        if (im_step_motor_is_motion_active(ctx)) {
            im_step_motor_critical_exit(ctx, critical_state);
            return IM_ERR_BUSY;
        }
        ctx->position_steps = position_steps;
        im_step_motor_critical_exit(ctx, critical_state);
    }
    return IM_OK;
}

error_code_t im_step_motor_pwm_callback_register(im_step_motor_pwm_t *motor,
                                             im_step_motor_pwm_event_callback_t callback,
                                             void *user_data)
{
    im_step_motor_pwm_t *ctx;
    error_code_t ret = im_step_motor_validate(motor);

    if (ret != IM_OK) {
        return ret;
    }

    ctx = motor;
    {
        uintptr_t critical_state = im_step_motor_critical_enter(ctx);
        ctx->callback = callback;
        ctx->callback_arg = user_data;
        im_step_motor_critical_exit(ctx, critical_state);
    }
    return IM_OK;
}
