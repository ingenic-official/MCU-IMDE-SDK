/**
 * @file smart_track_motor_cfg.h
 * @brief Customer motor configuration loaded from the flash filesystem.
 */
#ifndef __SMART_TRACK_MOTOR_CFG_H__
#define __SMART_TRACK_MOTOR_CFG_H__

#include <stdint.h>

#include "smart_track_motor.h"

/** INI file holding the customer motor configuration; it lives on the mounted
 *  flash filesystem next to the other application resources. */
#define MOTOR_CFG_INI_PATH          "/fs/smart_track/config/motor.ini"
/** Maximum size of the INI payload read from the file. */
#define MOTOR_CFG_MAX_PAYLOAD_SIZE  (2U * 1024U)

/** Accepted TCU period range, in microseconds. */
#define MOTOR_CFG_TCU_PERIOD_MIN    1U
#define MOTOR_CFG_TCU_PERIOD_MAX    0xffffU
/** Legacy normalized PWM scale used only to validate INI percentages. */
#define MOTOR_CFG_DUTY_SCALE_MAX    65535U

/**
 * @brief Control level derived from the target width.
 */
typedef enum {
    CONTROL_LEVEL_INVALID = -1, /**< Invalid level. */
    CONTROL_LEVEL_NEAR = 0,     /**< Near level; defaults to targets closer than 1 m. */
    CONTROL_LEVEL_MID_NEAR,     /**< Mid-near level; defaults to 1 m to 2 m. */
    CONTROL_LEVEL_MID_FAR,      /**< Mid-far level; defaults to 2 m to 3 m. */
    CONTROL_LEVEL_FAR,          /**< Far level; defaults to targets farther than 3 m. */
    CONTROL_LEVEL_MAX,          /**< Number of control levels. */
} control_level_t;

/**
 * @brief Per-level motor control parameters.
 */
typedef struct {
    /** Level name; used in log output only. */
    const char *name;
    /** Fastest TCU period for this level; a smaller value turns the motor faster. */
    int speed;
    /** Base gain that converts a target pixel error into motor rotation pixels. */
    float base_gain;
    /** Centered-state entry threshold as a fraction of the target width. */
    float enter_ratio;
    /** Minimum absolute centered-entry threshold, in pixels. */
    int enter_cap;
    /** Centered-state exit threshold as a fraction of the target width. */
    float exit_ratio;
    /** Minimum absolute centered-exit threshold, in pixels. */
    int exit_cap;
} control_level_config_t;

/**
 * @brief Target tracking control configuration.
 */
typedef struct {
    /** Entry threshold for the near level, in pixels of target width. */
    int near_enter_width;
    /** Exit threshold for the near level, in pixels of target width. */
    int near_exit_width;
    /** Entry threshold for the mid-near level, in pixels of target width. */
    int mid_near_enter_width;
    /** Exit threshold for the mid-near level, in pixels of target width. */
    int mid_near_exit_width;
    /** Entry threshold for the mid-far level, in pixels of target width. */
    int mid_far_enter_width;
    /** Exit threshold for the mid-far level, in pixels of target width. */
    int mid_far_exit_width;
    /** Target height that keeps the near level while leaving it, in pixels. */
    int near_keep_height;
    /** Maximum control gain applied when a near target is close to the image centre. */
    float near_center_gain;
    /** Extra error range, in pixels, in which near_center_gain applies near the image centre. */
    int near_center_diff;
    /** Maximum number of frames the motor is held after the target is lost. */
    int lost_hold_frames;
    /** Automatically track the largest person after the lost timeout: 0 off, 1 on. */
    uint8_t lost_retrack;
    /** Horizontal angle covered by the image, in degrees. */
    float sweep_angle_deg;
    /** Error, in pixels, at which the current level runs at full speed. */
    int full_speed_diff;
    /** Extra slow-speed offset used when starting and near the centre. */
    int slow_speed_offset;
    /** Maximum speed adjustment between two consecutive vision frames. */
    int speed_change_per_frame;
    /** Parameters of each control level. */
    control_level_config_t control_level_configs[CONTROL_LEVEL_MAX];
} motor_control_config_t;

/**
 * @brief Motor driver section of the INI file.
 *
 * Duty-cycle values keep the legacy percentage notation; they are scaled to
 * the im_step_motor 0..65535 range in smart_track_motor.c.
 */
typedef struct {
    /** Driver direction for a left turn, 0 or 1; a right turn uses the opposite. */
    uint8_t left_direction;
    /** Total microsteps for one full right turn of the output shaft. */
    uint32_t right_steps_per_rev;
    /** Total microsteps for one full left turn of the output shaft. */
    uint32_t left_steps_per_rev;
    /** Start/stop slow-speed period, in microseconds; a larger value is slower. */
    uint16_t slow_speed;
    /** Maximum speed change per microstep, in microseconds. */
    uint16_t speed_step;
    /** Duty cycle, in percent, above which the driver starts stepping. */
    float start_move_duty;
    /** Duty-cycle increment, in percent, when starting in the high-duty range. */
    float start_duty_step;
    /** Duty-cycle decrement, in percent, when stopping in the high-duty range. */
    float stop_duty_step;
    /** Hold duty cycle after stopping, in percent. */
    float hold_duty;
    /** TCU interrupts used to build the coil current before stepping. */
    uint8_t precharge_ticks;
    /** Manual pan period per logical step in us (`manual_speed`); defaults to slow_speed. */
    uint16_t manual_period_us;
} motor_driver_config_t;

/**
 * @brief Complete motor configuration.
 */
typedef struct {
    motor_control_config_t motor_control; /**< Tracking control configuration. */
    motor_driver_config_t motor_driver;   /**< Step-motor driver configuration. */
} jz_smart_track_motor_config_t;

/**
 * @brief Initialise and validate the motor configuration.
 *
 * Loads MOTOR_CFG_INI_PATH when available and falls back to the compiled-in
 * defaults when the file is missing or invalid.
 *
 * @return 0 when the configuration is valid, -1 on validation failure.
 */
int jz_smart_track_motor_config_init(void);

/**
 * @brief Delete the customer motor configuration from /fs.
 *
 * The next initialisation then falls back to the compiled-in defaults. The
 * caller must stop the motor first and reboot after a successful call; an
 * already initialised step-motor driver does not reload its driver parameters
 * at run time.
 *
 * @return 0 when the configuration file was removed, -1 on failure.
 */
int jz_smart_track_motor_config_restore_default(void);

/**
 * @brief Get the active motor configuration.
 * @return Pointer to the active configuration; NULL when initialisation or
 *         validation failed.
 */
const jz_smart_track_motor_config_t *jz_smart_track_motor_config_get(void);

#endif /* __SMART_TRACK_MOTOR_CFG_H__ */
