#include "im_step_motor_gpio.h"

#include <stddef.h>
#include <string.h>

#include "irqflags.h"

/* Logical bits A/B/C/D, identical to the uploaded GPIO demo's right sequence. */
static const uint8_t s_half_step_masks[IM_STEP_MOTOR_GPIO_PHASE_COUNT] = {
    0x09U, 0x01U, 0x03U, 0x02U, 0x06U, 0x04U, 0x0CU, 0x08U,
};

static error_code_t im_step_motor_gpio_finish(im_step_motor_gpio_t *motor)
{
    error_code_t ret;

    im_step_motor_gpio_port_timer_stop(&motor->port);
    ret = im_step_motor_gpio_port_apply(&motor->port, 0U);
    motor->status.busy = false;
    motor->status.continuous = false;
    motor->status.output_mask = 0U;
    motor->finish_pending = false;
    if (ret != IM_OK) {
        motor->status.error_code = ret;
    }
    return ret;
}

static void im_step_motor_gpio_tick(void *arg)
{
    im_step_motor_gpio_t *motor = arg;
    uint8_t index;
    error_code_t ret;

    if (!motor->status.busy) {
        return;
    }
    if (motor->finish_pending) {
        /* Do not truncate the final phase to a zero-width pulse. */
        (void)im_step_motor_gpio_finish(motor);
        return;
    }

    if (motor->pending_period_us != motor->status.step_period_us) {
        ret = im_step_motor_gpio_port_period_update(&motor->port,
                                                    motor->pending_period_us);
        if (ret != IM_OK) {
            (void)im_step_motor_gpio_finish(motor);
            motor->status.error_code = ret;
            return;
        }
        motor->status.step_period_us = motor->pending_period_us;
    }

    if (!motor->phase_valid) {
        index = motor->status.direction == IM_STEP_MOTOR_GPIO_DIRECTION_POSITIVE ?
                0U : 7U;
    } else if (motor->status.direction == IM_STEP_MOTOR_GPIO_DIRECTION_POSITIVE) {
        index = (uint8_t)((motor->status.phase_index + 1U) & 7U);
    } else {
        index = (uint8_t)((motor->status.phase_index + 7U) & 7U);
    }
    ret = im_step_motor_gpio_port_apply(&motor->port, s_half_step_masks[index]);
    if (ret != IM_OK) {
        (void)im_step_motor_gpio_finish(motor);
        motor->status.error_code = ret;
        return;
    }
    motor->phase_valid = true;
    motor->status.phase_index = index;
    motor->status.output_mask = s_half_step_masks[index];
    motor->status.steps_completed++;
    if (motor->status.direction == IM_STEP_MOTOR_GPIO_DIRECTION_POSITIVE) {
        motor->status.total_positive_steps++;
    } else {
        motor->status.total_negative_steps++;
    }
    if (!motor->status.continuous) {
        motor->status.remaining_steps--;
        if (motor->status.remaining_steps == 0U) {
            motor->finish_pending = true;
        }
    }
}

error_code_t im_step_motor_gpio_init(
    im_step_motor_gpio_t *motor,
    const im_step_motor_gpio_port_config_t *port_config)
{
    error_code_t ret;

    if (motor == NULL || port_config == NULL) {
        return IM_ERR_INVALID_PARAM;
    }
    if (motor->initialized) {
        return IM_ERR_BUSY;
    }
    memset(motor, 0, sizeof(*motor));
    ret = im_step_motor_gpio_port_init(&motor->port, port_config,
                                       im_step_motor_gpio_tick, motor);
    if (ret == IM_OK) {
        motor->initialized = true;
    }
    return ret;
}

static error_code_t im_step_motor_gpio_command(
    im_step_motor_gpio_t *motor,
    im_step_motor_gpio_direction_t direction,
    uint32_t steps,
    uint32_t period_us,
    bool replace_active,
    bool continuous)
{
    uintptr_t flags;
    uint64_t count;
    error_code_t ret;

    if (motor == NULL || (!continuous && steps == 0U) ||
        period_us < IM_STEP_MOTOR_GPIO_MIN_PERIOD_US ||
        (direction != IM_STEP_MOTOR_GPIO_DIRECTION_POSITIVE &&
         direction != IM_STEP_MOTOR_GPIO_DIRECTION_NEGATIVE)) {
        return IM_ERR_INVALID_PARAM;
    }
    if (!motor->initialized) {
        return IM_ERR_NOT_READY;
    }
    count = ((uint64_t)period_us * motor->port.tcu_tick_hz + 999999ULL) / 1000000ULL;
    if (count == 0U || count > UINT16_MAX) {
        return IM_ERR_INVALID_PARAM;
    }
    local_irq_save(flags);
    if (motor->status.busy && !replace_active) {
        local_irq_restore(flags);
        return IM_ERR_BUSY;
    }
    if (motor->status.error_code != IM_OK) {
        ret = motor->status.error_code;
        local_irq_restore(flags);
        return ret;
    }
    if (motor->status.busy) {
        /* Retarget from the last emitted state at the next scheduled tick. */
        motor->status.remaining_steps = steps;
        motor->status.continuous = continuous;
        motor->status.direction = direction;
        motor->pending_period_us = period_us;
        motor->finish_pending = false;
        local_irq_restore(flags);
        return IM_OK;
    }
    motor->status.steps_completed = 0U;
    motor->status.remaining_steps = steps;
    motor->status.continuous = continuous;
    motor->status.step_period_us = period_us;
    motor->pending_period_us = period_us;
    motor->status.direction = direction;
    motor->finish_pending = false;
    motor->status.busy = true;
    ret = im_step_motor_gpio_port_timer_start(&motor->port, period_us);
    if (ret != IM_OK) {
        motor->status.busy = false;
        motor->status.remaining_steps = 0U;
    }
    local_irq_restore(flags);
    return ret;
}

error_code_t im_step_motor_gpio_move_steps(
    im_step_motor_gpio_t *motor,
    im_step_motor_gpio_direction_t direction,
    uint32_t steps,
    uint32_t period_us)
{
    return im_step_motor_gpio_command(motor, direction, steps, period_us, false, false);
}

error_code_t im_step_motor_gpio_move_update(
    im_step_motor_gpio_t *motor,
    im_step_motor_gpio_direction_t direction,
    uint32_t steps,
    uint32_t period_us)
{
    return im_step_motor_gpio_command(motor, direction, steps, period_us, true, false);
}

error_code_t im_step_motor_gpio_run(im_step_motor_gpio_t *motor,
    im_step_motor_gpio_direction_t direction, uint32_t period_us)
{
    return im_step_motor_gpio_command(motor, direction, 0U, period_us, true, true);
}

error_code_t im_step_motor_gpio_period_update(im_step_motor_gpio_t *motor,
    uint32_t period_us)
{
    uintptr_t flags;
    uint64_t count;
    if (motor == NULL || !motor->initialized) {
        return motor == NULL ? IM_ERR_INVALID_PARAM : IM_ERR_NOT_READY;
    }
    count = ((uint64_t)period_us * motor->port.tcu_tick_hz + 999999ULL) / 1000000ULL;
    if (period_us < IM_STEP_MOTOR_GPIO_MIN_PERIOD_US || count == 0U ||
        count > UINT16_MAX) {
        return IM_ERR_INVALID_PARAM;
    }
    local_irq_save(flags);
    if (!motor->status.busy || motor->status.error_code != IM_OK) {
        local_irq_restore(flags);
        return IM_ERR_NOT_READY;
    }
    motor->pending_period_us = period_us;
    local_irq_restore(flags);
    return IM_OK;
}

error_code_t im_step_motor_gpio_stop(im_step_motor_gpio_t *motor)
{
    uintptr_t flags;
    error_code_t ret;

    if (motor == NULL) {
        return IM_ERR_INVALID_PARAM;
    }
    if (!motor->initialized) {
        return IM_ERR_NOT_READY;
    }
    local_irq_save(flags);
    ret = im_step_motor_gpio_finish(motor);
    motor->status.remaining_steps = 0U;
    local_irq_restore(flags);
    return ret;
}

error_code_t im_step_motor_gpio_status_get(
    const im_step_motor_gpio_t *motor,
    im_step_motor_gpio_status_t *status_out)
{
    uintptr_t flags;

    if (motor == NULL || status_out == NULL) {
        return IM_ERR_INVALID_PARAM;
    }
    if (!motor->initialized) {
        return IM_ERR_NOT_READY;
    }
    local_irq_save(flags);
    *status_out = motor->status;
    local_irq_restore(flags);
    return IM_OK;
}

error_code_t im_step_motor_gpio_deinit(im_step_motor_gpio_t *motor)
{
    error_code_t ret;
    error_code_t release_ret;

    if (motor == NULL) {
        return IM_ERR_INVALID_PARAM;
    }
    if (!motor->initialized) {
        return IM_ERR_NOT_READY;
    }
    ret = im_step_motor_gpio_stop(motor);
    release_ret = im_step_motor_gpio_port_deinit(&motor->port);
    motor->initialized = false;
    return ret != IM_OK ? ret : release_ret;
}
