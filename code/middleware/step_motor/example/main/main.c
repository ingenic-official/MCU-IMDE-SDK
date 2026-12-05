#include "im_step_motor.h"
#include "im_log.h"
#include "board_motor.h"
#include "os.h"

/* The application owns the instance object; the middleware manages its fields. */
static im_step_motor_t s_motor0;

/* BSP owns the pads; the motor Port owns PWM/TCU/IRQ resources. */
static im_step_motor_port_config_t s_port_config;

static error_code_t step_motor_example_init(void)
{
    error_code_t ret;
    im_step_motor_caps_t caps;

    /* Common logical-step calibration; PWM duty/ramp fields are inactive on GPIO. */
    im_step_motor_config_t motor_config = {
        .steps_per_revolution_positive = 132800U,
        .steps_per_revolution_negative = 132000U,
        .ramp_start_period_us = 1000U,
        .ramp_period_step_us = 20U,
        .hold_duty_scale = IM_STEP_MOTOR_DUTY_1, /* 1% max hold PWM. */
        .start_align_duty_scale = IM_STEP_MOTOR_DUTY_12,
        .run_duty_scale = IM_STEP_MOTOR_DUTY_90,
        .drive_ramp_step_scale = IM_STEP_MOTOR_DUTY_1,
        .stop_ramp_step_scale = IM_STEP_MOTOR_DUTY_0_3,
        .precharge_tick_count = 3U,
        .hold_after_init = false,
        .allow_period_clamp = false,
    };
    ret = im_step_motor_caps_get(&caps);
    if (ret != IM_OK) {
        return ret;
    }
    IM_LOGI("step motor backend=%s quantum=%lu min_interval_us=%lu hold=%u",
            caps.name, (unsigned long)caps.step_quantum,
            (unsigned long)caps.min_step_interval_us, (unsigned int)caps.supports_hold);
    motor_config.hold_after_init = caps.supports_hold;
    ret = board_motor_get_port_config(&s_port_config);
    if (ret != IM_OK) {
        return ret;
    }
    return im_step_motor_init(&s_motor0, &motor_config, &s_port_config);
}

static error_code_t step_motor_example_wait(void)
{
    const uint64_t end = timeout_to_systick_us(10000U);
    im_step_motor_state_t last_state = IM_STEP_MOTOR_STATE_UNINITIALIZED;
    im_step_motor_status_t status;
    error_code_t ret;
    bool reported_command = false;

    /* Polling works on both backends; GPIO does not support event callbacks. */
    while (1) {
        ret = im_step_motor_status_get(&s_motor0, &status);
        if (ret != IM_OK) {
            return ret;
        }
        if (status.error_code != IM_OK) {
            return status.error_code;
        }
        if (!reported_command) {
            IM_LOGI("motor command: accepted_steps=%lu logical_period_us=%lu native_target_us=%lu limited=%u",
                    (unsigned long)status.command_steps,
                    (unsigned long)status.requested_period_us,
                    (unsigned long)status.target_step_interval_us,
                    (unsigned int)status.period_limited);
            reported_command = true;
        }
        if (status.state != last_state) {
            IM_LOGI("motor state=%u remaining=%lu native_current_us=%lu",
                    (unsigned int)status.state, (unsigned long)status.remaining_steps,
                    (unsigned long)status.current_step_interval_us);
            last_state = status.state;
        }
        if (!status.busy) {
            IM_LOGI("motor move complete: position=%lld positive=%llu negative=%llu",
                    (long long)status.position_steps,
                    (unsigned long long)status.total_positive_steps,
                    (unsigned long long)status.total_negative_steps);
            return IM_OK;
        }
        if (systick_us_to_timeout(end) == 0U) {
            IM_LOGE("%s", "motor wait timed out after 10000 ms");
            return IM_ERR_TIMEOUT;
        }
        os_msleep(10U);
    }
}

int main(void)
{
    error_code_t ret;
    error_code_t cleanup_ret;

    /* Initialization and motion commands are intentionally visible in logs. */
    IM_LOGI("%s", "step motor example start");
    ret = step_motor_example_init();
    IM_LOGI("%s, ret=%d", "step motor init", (int)ret);
    if (ret == IM_OK) {
        /* 4000 logical steps = 125 GPIO half-steps; 50 us -> 1600 us/half-step. */
        IM_LOGI("%s", "motor move: negative, 4000 logical steps, 50 us/logical step");
        ret = im_step_motor_move_steps(&s_motor0, IM_STEP_MOTOR_DIRECTION_NEGATIVE, 4000U, 50U);
        if (ret == IM_OK) {
            ret = step_motor_example_wait();
        }

        /* Always turn off excitation, including command/runtime/timeout errors.
         * Neither stop nor deinit releases the BSP-owned motor pads. */
        cleanup_ret = im_step_motor_stop(&s_motor0, IM_STEP_MOTOR_STOP_DISABLE_OUTPUT);
        if (cleanup_ret != IM_OK) {
            IM_LOGE("motor output disable failed ret=%d", (int)cleanup_ret);
            if (ret == IM_OK) {
                ret = cleanup_ret;
            }
        }
        cleanup_ret = im_step_motor_deinit(&s_motor0);
        if (cleanup_ret != IM_OK) {
            IM_LOGE("motor deinit failed ret=%d", (int)cleanup_ret);
            if (ret == IM_OK) {
                ret = cleanup_ret;
            }
        }
    }
    if (ret != IM_OK) {
        IM_LOGE("step motor example failed ret=%d", (int)ret);
    } else {
        IM_LOGI("%s", "step motor example complete; outputs off, motor deinitialized");
    }

    while (1) {
        os_msleep(10U);
    }
}
