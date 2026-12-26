/**
 * @file       mc_para.c
 * @author     武汉MCU产品线团队
 * @brief      从电机参数宏装配单轴电机对象。
 *
 * @copyright  版权所有 (北京君正集成电路股份有限公司) {2026}
 * @copyright  Copyright© 2026 Ingenic Semiconductor Co.,Ltd
 */

#include "mc_para.h"

#include "mc_foc.h"

#include <stddef.h>

_Static_assert(POS_ANGLE_BASE_DEG > 0.0 &&
               POS_SPEED_BASE_RPM > 0.0 &&
               POS_MAX_SPEED_RPM > 0.0 &&
               POS_MAX_SPEED_RPM < POS_SPEED_BASE_RPM &&
               POS_SPEED_LIMIT_Q15 > 0, "Invalid position speed or angle base");
_Static_assert(POS_KP_SHIFT >= -31 && POS_KP_SHIFT <= 31 &&
               POS_KI_SHIFT >= -31 && POS_KI_SHIFT <= 31,
               "Position PI shifts must be in [-31, 31]");
_Static_assert(POS_KP_Q15 >= 0 && POS_KI_STEP_Q15 >= 0,
               "Position PI mantissas must be nonnegative");
_Static_assert(POS_FEEDBACK_TIMEOUT_MS >= POS_PERIOD_MS,
               "Position feedback timeout must cover a control period");

/**
 * @fn     im_gimbal_init_parameter
 * @brief  装配 Yaw 轴电机给定并初始化开环驱动。
 * @param  yaw_motor 待初始化的 Yaw 轴电机对象。
 * @param  pwm_period_ticks BSP 已配置的完整载波周期计数。
 * @retval IM_OK 成功，其余为参数或调制初始化错误。
 */
error_code_t im_gimbal_init_parameter(gimbal_motor_t *yaw_motor, uint16_t pwm_period_ticks)
{
    error_code_t ret;

    /* 1. 校验硬件周期，装配电机给定。 */
    if (yaw_motor == NULL || pwm_period_ticks == 0U) {
        return IM_ERR_INVALID_PARAM;
    }
    yaw_motor->user = (gimbal_motor_config_t){
        .u32PwmPeriodTicks = pwm_period_ticks,
        .u32AlignTimeMs = OPENLOOP_ALIGN_MS,
        .u16StartPhase = OPENLOOP_START_PHASE,
        .u16HallAlignPhase = HALL_ALIGN_PHASE,
        .s32PhaseStep = OPENLOOP_PHASE_STEP,
        .sOpenLoopVoltageDq = { .s16D = 0, .s16Q = OPENLOOP_VQ_Q15 },
        .sHallAlignVoltageDq = { .s16D = 0, .s16Q = HALL_ALIGN_VQ_Q15 },
        .sHallSweepVoltageDq = { .s16D = 0, .s16Q = HALL_SWEEP_VQ_Q15 },
    };

    /* 2. 由完整载波计数初始化 SVPWM，并复位开环电角。 */
    ret = im_gimbal_foc_init(yaw_motor);
    return ret;
}
