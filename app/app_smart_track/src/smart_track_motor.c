#include <stdlib.h>
#include <string.h>
#include <math.h>
#include <stdbool.h>
#include "im_config.h"
#include "im_log.h"
#include "smart_track_motor.h"
#include "smart_track_motor_cfg.h"
#include "im_step_motor.h"
#if defined(CONFIG_BOARD_G32S103_GIMBAL)
#include "board_motor.h"
#endif

#define MODEL_INPUT_WIDTH 640

#define MAX(a, b) ((a) > (b) ? (a) : (b))
#define MIN(a, b) ((a) < (b) ? (a) : (b))

#if !defined(CONFIG_BOARD_G32S103_GIMBAL)
static const im_step_motor_port_config_t g_motor_port_config = {
    .phase_a = {
        .pwm_group = 4U,
        .pwm_side = IM_STEP_MOTOR_PWM_SIDE_N,
    },
    .phase_b = {
        .pwm_group = 4U,
        .pwm_side = IM_STEP_MOTOR_PWM_SIDE_P,
    },
    .phase_c = {
        .pwm_group = 3U,
        .pwm_side = IM_STEP_MOTOR_PWM_SIDE_N,
    },
    .phase_d = {
        .pwm_group = 3U,
        .pwm_side = IM_STEP_MOTOR_PWM_SIDE_P,
    },
    .pwm_frequency_hz = 20000U,
    .tcu_channel = 6U,
    .tcu_tick_hz = 1000000U,
};
#endif /* !CONFIG_BOARD_G32S103_GIMBAL */

static im_step_motor_t g_motor;
static uint64_t g_last_positive_steps;
static uint64_t g_last_negative_steps;
static error_code_t g_last_motor_error;

static void jz_smart_track_motor_check(error_code_t ret)
{
    if (ret != IM_OK && ret != g_last_motor_error) {
        IM_LOGE("motor error ret=%d\n", (int)ret);
    }
    g_last_motor_error = ret;
}
static bool g_motor_ready;
static const motor_control_config_t *g_motor_control_config;
static int8_t motor_left_dir;
static int8_t motor_right_dir;
static uint32_t g_motor_steps_per_rev[2];
#if defined(CONFIG_SMART_TRACK_POWER)
static uint32_t s_manual_period_us;
#endif

typedef struct {
    int track_id;                   /* 电机跟踪的目标id */
    int last_diff;                  /* 上一次的中心点差值 */
    bool is_centered;               /* 是否处于居中状态 */
    control_level_t control_level;  /* 当前控制档位，按目标宽度切换 */
    int lost_cnt;                   /* 跟踪目标丢失累计帧数 */
    bool lost_retrack_pending;      /* 跟丢超时后等待自动重新跟踪最大人形 */
    int64_t last_total_steps;       /* 上一帧读取到的累计微步数 */
    int frame_delta_pixels;         /* 前后两帧之间估算的像素偏差 */
    int speed_period;               /* 当前下发的TCU周期 */
    bool speed_period_valid;
} motor_ctx_t;

static motor_ctx_t motor_ctx = {
    .track_id = 0,
    .last_diff = 0,
    .is_centered = false,
    .control_level = CONTROL_LEVEL_INVALID,
    .lost_cnt = 0,
    .lost_retrack_pending = true,
    .last_total_steps = 0,
    .frame_delta_pixels = 0,
    .speed_period = 0,
    .speed_period_valid = false,
};

static im_step_motor_direction_t jz_smart_track_motor_direction(int8_t dir)
{
    return (dir > 0) ? IM_STEP_MOTOR_DIRECTION_POSITIVE : IM_STEP_MOTOR_DIRECTION_NEGATIVE;
}

static float jz_smart_track_motor_pixels_to_angle(int pixels)
{
    return ((float)pixels * g_motor_control_config->sweep_angle_deg) / MODEL_INPUT_WIDTH;
}

static int jz_smart_track_motor_angle_to_pixels(float delta_angle_deg)
{
    return (int)lroundf((delta_angle_deg * MODEL_INPUT_WIDTH) / g_motor_control_config->sweep_angle_deg);
}

static void jz_smart_track_motor_reset_speed_control(void)
{
    motor_ctx.speed_period = 0;
    motor_ctx.speed_period_valid = false;
}

static error_code_t jz_smart_track_motor_hw_stop(void)
{
    error_code_t ret = IM_OK;

    if (g_motor_ready) {
        ret = im_step_motor_stop(&g_motor, IM_STEP_MOTOR_STOP_DEFAULT);
        jz_smart_track_motor_check(ret);
    }
    return ret;
}

static void jz_smart_track_motor_hw_move(int8_t dir, float angle_deg, int speed_period_us)
{
    if (!g_motor_ready) {
        return;
    }
    if (speed_period_us <= 0) {
        speed_period_us = (int)MOTOR_CFG_TCU_PERIOD_MIN;
    }
    jz_smart_track_motor_check(im_step_motor_move_angle(&g_motor,
        jz_smart_track_motor_direction(dir), angle_deg, (uint32_t)speed_period_us));
}

static float jz_smart_track_motor_s_curve(float x)
{
    /* 五次平滑曲线：两端一阶、二阶导数均为0。 */
    return x * x * x * (x * (x * 6.0f - 15.0f) + 10.0f);
}

static int jz_smart_track_motor_get_target_speed_period(int abs_diff,
                                                        int control_start_th,
                                                        const control_level_config_t *level_config)
{
    int target_speed = level_config->speed;
    int start_speed = target_speed + g_motor_control_config->slow_speed_offset;
    int speed_span = MAX(1, g_motor_control_config->full_speed_diff - control_start_th);
    float ratio;
    float curve;

    ratio = (float)(abs_diff - control_start_th) / (float)speed_span;
    if (ratio < 0.0f) {
        ratio = 0.0f;
    } else if (ratio > 1.0f) {
        ratio = 1.0f;
    }

    curve = jz_smart_track_motor_s_curve(ratio);
    return (int)lroundf((float)start_speed -
                        (float)(start_speed - target_speed) * curve);
}

static int jz_smart_track_motor_filter_speed_period(int target_speed,
                                                    int start_speed)
{
    int cur_speed = motor_ctx.speed_period;

    if (!motor_ctx.speed_period_valid) {
        motor_ctx.speed_period = start_speed;
        motor_ctx.speed_period_valid = true;
        return motor_ctx.speed_period;
    }

    if (cur_speed > target_speed) {
        cur_speed = MAX(target_speed, cur_speed - g_motor_control_config->speed_change_per_frame);
    } else if (cur_speed < target_speed) {
        cur_speed = MIN(target_speed, cur_speed + g_motor_control_config->speed_change_per_frame);
    }

    motor_ctx.speed_period = cur_speed;
    return cur_speed;
}

static control_level_t jz_smart_track_motor_get_control_level_by_width(int obj_width)
{
    if (obj_width >= g_motor_control_config->near_enter_width) {
        return CONTROL_LEVEL_NEAR;
    }
    if (obj_width >= g_motor_control_config->mid_near_enter_width) {
        return CONTROL_LEVEL_MID_NEAR;
    }
    if (obj_width >= g_motor_control_config->mid_far_enter_width) {
        return CONTROL_LEVEL_MID_FAR;
    }
    return CONTROL_LEVEL_FAR;
}

static const control_level_config_t *jz_smart_track_motor_get_control_level_config(int obj_width,
                                                                                   int obj_height)
{
    control_level_t prev_level = motor_ctx.control_level;
    control_level_t next_level = prev_level;

    if (obj_width <= 0) {
        motor_ctx.control_level = CONTROL_LEVEL_INVALID;
        return &g_motor_control_config->control_level_configs[CONTROL_LEVEL_FAR];
    }

    if (prev_level == CONTROL_LEVEL_INVALID) {
        next_level = jz_smart_track_motor_get_control_level_by_width(obj_width);
    } else {
        switch (prev_level) {
        case CONTROL_LEVEL_NEAR:
            if (obj_width >= g_motor_control_config->near_exit_width) {
                next_level = CONTROL_LEVEL_NEAR;
            } else if (obj_height > g_motor_control_config->near_keep_height) {
                next_level = CONTROL_LEVEL_NEAR;
            } else if (obj_width >= g_motor_control_config->mid_near_exit_width) {
                next_level = CONTROL_LEVEL_MID_NEAR;
            } else if (obj_width >= g_motor_control_config->mid_far_exit_width) {
                next_level = CONTROL_LEVEL_MID_FAR;
            } else {
                next_level = CONTROL_LEVEL_FAR;
            }
            break;

        case CONTROL_LEVEL_MID_NEAR:
            if (obj_width >= g_motor_control_config->near_enter_width) {
                next_level = CONTROL_LEVEL_NEAR;
            } else if (obj_width >= g_motor_control_config->mid_near_exit_width) {
                next_level = CONTROL_LEVEL_MID_NEAR;
            } else if (obj_width >= g_motor_control_config->mid_far_exit_width) {
                next_level = CONTROL_LEVEL_MID_FAR;
            } else {
                next_level = CONTROL_LEVEL_FAR;
            }
            break;

        case CONTROL_LEVEL_MID_FAR:
            if (obj_width >= g_motor_control_config->near_enter_width) {
                next_level = CONTROL_LEVEL_NEAR;
            } else if (obj_width >= g_motor_control_config->mid_near_enter_width) {
                next_level = CONTROL_LEVEL_MID_NEAR;
            } else if (obj_width >= g_motor_control_config->mid_far_exit_width) {
                next_level = CONTROL_LEVEL_MID_FAR;
            } else {
                next_level = CONTROL_LEVEL_FAR;
            }
            break;

        case CONTROL_LEVEL_FAR:
        default:
            next_level = jz_smart_track_motor_get_control_level_by_width(obj_width);
            break;
        }
    }

    if (next_level != prev_level) {
        const char *prev_name = (prev_level >= CONTROL_LEVEL_NEAR && prev_level < CONTROL_LEVEL_MAX)
                                ? g_motor_control_config->control_level_configs[prev_level].name : "none";
        IM_LOGI("motor control level change | width=%d | %s -> %s\n",
                obj_width, prev_name, g_motor_control_config->control_level_configs[next_level].name);
    }

    motor_ctx.control_level = next_level;
    return &g_motor_control_config->control_level_configs[next_level];
}

static int jz_smart_track_motor_calc_pixels(int diff_val, int control_start_th, float gain)
{
    int abs_diff = abs(diff_val);
    int motor_pixels;

    if (abs_diff <= control_start_th) {
        return 0;
    }

    motor_pixels = (int)lroundf((float)abs_diff * gain);
    motor_pixels = MAX(0, motor_pixels);

    return motor_pixels;
}

static void jz_smart_track_motor_control(int diff_val, int obj_width, int control_start_th,
                                         const control_level_config_t *level_config)
{
    int motor_pixels;
    int abs_diff = abs(diff_val);
    float motor_angle_deg;
    float gain;
    int dir;
    int speed;
    int target_speed;
    int start_speed;

    /* Only the IM_LOGD() calls below use it; they compile out when the build
     * log level is below debug. */
    (void)obj_width;

    motor_ctx.is_centered = false;
    dir = diff_val < 0 ? motor_left_dir : motor_right_dir;

    /*
     * level_config->speed保留为当前控制档的最快TCU周期，不直接下发。
     * 根据目标偏差生成S曲线目标周期；一次新运动从慢周期开始，后续每帧
     * 仅按限定步进逼近目标，避免检测框跳变导致电机速度突变。
     */
    target_speed = jz_smart_track_motor_get_target_speed_period(abs_diff,
                                                                control_start_th,
                                                                level_config);
    /* 首次进入新运动时的起步周期：在当前档最快周期上叠加慢速偏移。 */
    start_speed = level_config->speed + g_motor_control_config->slow_speed_offset;
    /* 后续帧从已下发周期逐步逼近目标，限制单帧变化量以平滑加减速。 */
    speed = jz_smart_track_motor_filter_speed_period(target_speed, start_speed);

    gain = level_config->base_gain;
    if (motor_ctx.control_level == CONTROL_LEVEL_NEAR &&
        (abs_diff <= control_start_th + g_motor_control_config->near_center_diff)) {
        gain = MIN(gain, g_motor_control_config->near_center_gain);
    }

    motor_pixels = jz_smart_track_motor_calc_pixels(diff_val, control_start_th, gain);
    motor_angle_deg = jz_smart_track_motor_pixels_to_angle(motor_pixels);

    if (motor_pixels <= 0 || motor_angle_deg <= 0.0f) {
        jz_smart_track_motor_reset_speed_control();
        jz_smart_track_motor_hw_stop();
        return;
    }

    if (diff_val > 0) {
        IM_LOGD("motor move right | level=%s | width=%d | gain=%.2f | diff=%d | start_th=%d | cmd_px=%d | cmd_angle=%.2f | speed=%d\n",
                level_config->name, obj_width, gain, diff_val,
                control_start_th, motor_pixels, motor_angle_deg, speed);
    } else {
        IM_LOGD("motor move left | level=%s | width=%d | gain=%.2f | diff=%d | start_th=%d | cmd_px=%d | cmd_angle=%.2f | speed=%d\n",
                level_config->name, obj_width, gain, diff_val,
                control_start_th, motor_pixels, motor_angle_deg, speed);
    }

    jz_smart_track_motor_hw_move((int8_t)dir, motor_angle_deg, speed);
}

static void set_motor_control(IVSRect track_box)
{
    const control_level_config_t *level_config;
    int obj_width = track_box.br.x - track_box.ul.x;
    int obj_height = track_box.br.y - track_box.ul.y;
    int control_start_th;
    int obj_center_x;
    int screen_center_x;
    int current_diff;
    int abs_diff;
    int center_enter_th;
    int center_exit_th;

    if (!g_motor_ready) {
        return;
    }
    if (obj_width <= 0) {
        jz_smart_track_motor_reset_speed_control();
        jz_smart_track_motor_hw_stop();
        return;
    }

    level_config = jz_smart_track_motor_get_control_level_config(obj_width, obj_height);

    obj_center_x = track_box.ul.x + (obj_width + 1) / 2;
    screen_center_x = MODEL_INPUT_WIDTH / 2;
    current_diff = obj_center_x - screen_center_x;
    abs_diff = abs(current_diff);
    center_enter_th = MAX(level_config->enter_cap, (int)lroundf((float)obj_width * level_config->enter_ratio));
    center_exit_th = MAX(level_config->exit_cap, (int)lroundf((float)obj_width * level_config->exit_ratio));
    control_start_th = motor_ctx.is_centered ? center_exit_th : center_enter_th;

    IM_LOGD("max obj:x=%d, width=%d -> center x=%d | lcdx=%d | diff=%d | diff_change=%d | level=%s | centered=%d | in_th=%d out_th=%d ctrl_th=%d\n",
            track_box.ul.x, obj_width, obj_center_x, screen_center_x, current_diff,
            abs(current_diff - motor_ctx.last_diff),
            level_config->name, motor_ctx.is_centered, center_enter_th, center_exit_th, control_start_th);

    if (motor_ctx.is_centered) {
        if (abs_diff <= center_exit_th) {
            jz_smart_track_motor_reset_speed_control();
            jz_smart_track_motor_hw_stop();
            return;
        }
        motor_ctx.is_centered = false;
    } else {
        if (abs_diff <= center_enter_th) {
            motor_ctx.is_centered = true;
            motor_ctx.last_diff = current_diff;
            jz_smart_track_motor_reset_speed_control();
            jz_smart_track_motor_hw_stop();
            IM_LOGI("obj centered, motor hold. diff=%d\n", current_diff);
            return;
        }
    }

    jz_smart_track_motor_control(current_diff, obj_width, control_start_th, level_config);
    motor_ctx.last_diff = current_diff;
}

void jz_smart_track_motor_control_track_box(IVSRect track_box)
{
    set_motor_control(track_box);
}

int jz_smart_track_motor_get_track_id(void)
{
    return motor_ctx.track_id;
}

int jz_smart_track_motor_get_lost_cnt(void)
{
    return motor_ctx.lost_cnt;
}

int jz_smart_track_motor_get_frame_delta_pixels(void)
{
    return motor_ctx.frame_delta_pixels;
}

bool jz_smart_track_motor_get_lost_retrack_pending(void)
{
    return motor_ctx.lost_retrack_pending;
}

void jz_smart_track_motor_update_step(void)
{
    int64_t total_steps = 0;
    int64_t delta_steps;
    float delta_angle_deg;

    if (!g_motor_ready) {
        return;
    }

    im_step_motor_status_t status;
    error_code_t ret = im_step_motor_status_get(&g_motor, &status);
    if (ret != IM_OK || status.error_code != IM_OK) {
        jz_smart_track_motor_check(ret != IM_OK ? ret : status.error_code);
        motor_ctx.frame_delta_pixels = 0;
        return;
    }
    uint64_t positive = status.total_positive_steps - g_last_positive_steps;
    uint64_t negative = status.total_negative_steps - g_last_negative_steps;
    uint64_t left_steps = motor_left_dir != 0 ? positive : negative;
    uint64_t right_steps = motor_right_dir != 0 ? positive : negative;

    /* MID counters use common logical units for both backends and survive
     * command replacement; keep both directions through intra-frame reversal. */
    delta_angle_deg = (float)((double)left_steps * 360.0 /
                             g_motor_steps_per_rev[motor_left_dir] -
                             (double)right_steps * 360.0 /
                             g_motor_steps_per_rev[motor_right_dir]);
    total_steps = status.position_steps;
    delta_steps = total_steps - motor_ctx.last_total_steps;
    g_last_positive_steps = status.total_positive_steps;
    g_last_negative_steps = status.total_negative_steps;

    motor_ctx.frame_delta_pixels = jz_smart_track_motor_angle_to_pixels(delta_angle_deg);
    motor_ctx.last_total_steps = total_steps;

    if (delta_steps != 0) {
        IM_LOGD("motor frame delta: steps=%lld angle=%.2f deg pixel=%d total=%lld\n",
                (long long)delta_steps, delta_angle_deg,
                motor_ctx.frame_delta_pixels,
                (long long)total_steps);
    }
}

void jz_smart_track_motor_clear_track(void)
{
    motor_ctx.track_id = 0;
    motor_ctx.lost_cnt = 0;
    motor_ctx.lost_retrack_pending = false;
}

void jz_smart_track_motor_on_target(int track_id, IVSRect track_box)
{
    motor_ctx.track_id = track_id;
    motor_ctx.lost_cnt = 0;
    motor_ctx.lost_retrack_pending = false;
    set_motor_control(track_box);
}

void jz_smart_track_motor_on_target_lost(void)
{
    if (!g_motor_ready) {
        return;
    }
    if (motor_ctx.track_id == 0) {
        if (motor_ctx.lost_retrack_pending) {
            IM_LOGD("wait for largest person to retrack\n");
            return;
        }
        IM_LOGD("motor_track_id=0, no valid obj, motor stop\n");
        jz_smart_track_motor_stop();
        return;
    }

    motor_ctx.lost_cnt++;
    if (motor_ctx.lost_cnt <= g_motor_control_config->lost_hold_frames) {
        IM_LOGD("track lost %d/%d, hold motor, track_id=%d\n",
                motor_ctx.lost_cnt, g_motor_control_config->lost_hold_frames, motor_ctx.track_id);
        jz_smart_track_motor_hold();
    } else {
        IM_LOGD("track lost timeout, stop tracking, track_id=%d, retrack=%d\n",
                motor_ctx.track_id, g_motor_control_config->lost_retrack);
        jz_smart_track_motor_stop();
        motor_ctx.lost_retrack_pending = g_motor_control_config->lost_retrack != 0U;
    }
}

static uint16_t jz_smart_track_motor_duty_scale(float duty_percent)
{
    if (duty_percent <= 0.0f) {
        return 0U;
    }
    if (duty_percent > 100.0f) {
        duty_percent = 100.0f;
    }
    return (uint16_t)((duty_percent * (float)IM_STEP_MOTOR_FULL_DUTY) / 100.0f);
}

void jz_smart_track_motor_start(void)
{
    const jz_smart_track_motor_config_t *motor_config;
    im_step_motor_config_t driver_config = {0};
    im_step_motor_caps_t caps;
    error_code_t ret;

    if (g_motor_ready) {
        return;
    }
    if (jz_smart_track_motor_config_init() < 0) {
        IM_LOGE("smart track motor config init failed\n");
        return;
    }

    motor_config = jz_smart_track_motor_config_get();
    if (motor_config == NULL) {
        IM_LOGE("smart track motor config unavailable\n");
        return;
    }

    /* left_direction names the electrical direction of a left turn; the
     * positive direction is the one the calibration of that turn belongs to. */
    motor_left_dir = (motor_config->motor_driver.left_direction != 0U) ? 1 : 0;
    motor_right_dir = (int8_t)!motor_left_dir;
    g_motor_steps_per_rev[motor_left_dir] = motor_config->motor_driver.left_steps_per_rev;
    g_motor_steps_per_rev[motor_right_dir] = motor_config->motor_driver.right_steps_per_rev;

    ret = im_step_motor_caps_get(&caps);
    if (ret != IM_OK) {
        jz_smart_track_motor_check(ret);
        return;
    }
    driver_config.steps_per_revolution_positive =
        (motor_left_dir != 0) ? motor_config->motor_driver.left_steps_per_rev
                              : motor_config->motor_driver.right_steps_per_rev;
    driver_config.steps_per_revolution_negative =
        (motor_left_dir != 0) ? motor_config->motor_driver.right_steps_per_rev
                              : motor_config->motor_driver.left_steps_per_rev;
    driver_config.ramp_start_period_us = motor_config->motor_driver.slow_speed;
    driver_config.ramp_period_step_us = motor_config->motor_driver.speed_step;
    driver_config.hold_duty_scale = jz_smart_track_motor_duty_scale(motor_config->motor_driver.hold_duty);
    driver_config.start_align_duty_scale =
        jz_smart_track_motor_duty_scale(motor_config->motor_driver.start_move_duty);
    /* The old driver ramped to the full PWM period while stepping; keep that
     * full-load duty instead of exposing another tuning knob. */
    driver_config.run_duty_scale = IM_STEP_MOTOR_FULL_DUTY;
    driver_config.drive_ramp_step_scale =
        jz_smart_track_motor_duty_scale(motor_config->motor_driver.start_duty_step);
    driver_config.stop_ramp_step_scale =
        jz_smart_track_motor_duty_scale(motor_config->motor_driver.stop_duty_step);
    driver_config.precharge_tick_count = motor_config->motor_driver.precharge_ticks;
    driver_config.hold_after_init = caps.supports_hold;
    driver_config.allow_period_clamp = true; /* Explicit policy: retain INI speeds. */

    memset(&g_motor, 0, sizeof(g_motor));
#if defined(CONFIG_BOARD_G32S103_GIMBAL)
    im_step_motor_port_config_t port_config;
    ret = board_motor_get_port_config(&port_config);
    if (ret != IM_OK) {
        IM_LOGE("board motor port config failed ret=%d\n", (int)ret);
        return;
    }

    ret = im_step_motor_init(&g_motor, &driver_config, &port_config);
    if (ret != IM_OK) {
        IM_LOGE("step motor init failed ret=%d\n", (int)ret);
        return;
    }
#else
    ret = im_step_motor_init(&g_motor, &driver_config, &g_motor_port_config);
    if (ret != IM_OK) {
        IM_LOGE("step motor init failed ret=%d\n", (int)ret);
        return;
    }
#endif

    g_last_positive_steps = 0U;
    g_last_negative_steps = 0U;
    g_last_motor_error = IM_OK;
    g_motor_control_config = &motor_config->motor_control;
#if defined(CONFIG_SMART_TRACK_POWER)
    s_manual_period_us = motor_config->motor_driver.manual_period_us;
#endif
    motor_ctx.last_total_steps = 0;
    motor_ctx.frame_delta_pixels = 0;
    motor_ctx.control_level = CONTROL_LEVEL_INVALID;
    jz_smart_track_motor_reset_speed_control();
    g_motor_ready = true;
}

void jz_smart_track_motor_hold(void)
{
    motor_ctx.is_centered = false;
    jz_smart_track_motor_reset_speed_control();
    jz_smart_track_motor_hw_stop();
}

static error_code_t jz_smart_track_motor_stop_internal(void)
{
    motor_ctx.track_id = 0;
    motor_ctx.last_diff = 0;
    motor_ctx.is_centered = false;
    motor_ctx.control_level = CONTROL_LEVEL_INVALID;
    motor_ctx.lost_cnt = 0;
    motor_ctx.lost_retrack_pending = false;
    jz_smart_track_motor_reset_speed_control();
    return jz_smart_track_motor_hw_stop();
}

void jz_smart_track_motor_stop(void)
{
    /* Legacy callers rely on the driver error being logged. */
    jz_smart_track_motor_stop_internal();
}

#if defined(CONFIG_SMART_TRACK_POWER)
error_code_t jz_smart_track_motor_stop_checked(void)
{
    return jz_smart_track_motor_stop_internal();
}

error_code_t jz_smart_track_motor_manual_start(bool turn_left, uint8_t turn_count)
{
    im_step_motor_direction_t direction;
    error_code_t ret;

    if (!g_motor_ready) {
        return IM_ERR_NOT_READY;
    }
    direction = jz_smart_track_motor_direction(turn_left ? motor_left_dir : motor_right_dir);
    if (turn_count == 0U) {
        ret = im_step_motor_run(&g_motor, direction, s_manual_period_us);
    } else {
        ret = im_step_motor_move_angle(&g_motor, direction, 360.0f * turn_count,
                                       s_manual_period_us);
    }
    jz_smart_track_motor_check(ret);
    return ret;
}

error_code_t jz_smart_track_motor_is_busy(bool *is_busy)
{
    im_step_motor_status_t status;
    error_code_t ret;

    if (is_busy == NULL) {
        return IM_ERR_INVALID_PARAM;
    }
    if (!g_motor_ready) {
        return IM_ERR_NOT_READY;
    }
    ret = im_step_motor_status_get(&g_motor, &status);
    if (ret != IM_OK) {
        return ret;
    }
    if (status.error_code != IM_OK) {
        return status.error_code;
    }
    *is_busy = status.busy;
    return IM_OK;
}
#endif

void jz_smart_track_motor_uninit(void)
{
    if (!g_motor_ready) {
        return;
    }
    jz_smart_track_motor_check(im_step_motor_deinit(&g_motor));
    g_motor_ready = false;
}
