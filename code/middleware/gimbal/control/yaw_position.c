/**
 * @file       yaw_position.c
 * @author     武汉MCU产品线团队
 * @brief      计算 Yaw 位置环的 Q15 速度给定。
 *
 * @copyright  版权所有 (北京君正集成电路股份有限公司) {2026}
 * @copyright  Copyright© 2026 Ingenic Semiconductor Co.,Ltd
 */

#include "yaw_position.h"

#include <stdbool.h>
#include <stddef.h>

#include "im_time.h"
#include "imcp_pid.h"

typedef struct {
    uint32_t u32FeedbackAtMs; /*!< 最近一次反馈交付时间。 */
    int16_t s16TargetQ15;     /*!< 机械目标角。 */
    int16_t s16MeasuredQ15;   /*!< 实际机械角。 */
    int16_t s16SpeedRefQ15;   /*!< 输出的机械速度给定。 */
    bool bTargetValid;       /*!< 已收到目标角。 */
    bool bFeedbackValid;     /*!< 已收到反馈角。 */
    bool bSpeedRefValid;     /*!< 最近计算的速度给定有效。 */
} gimbal_position_t;

static gimbal_position_t s_position;
static IMCP_PID_HandleType s_positionPi;
static uint32_t s_feedback_timeout_ms;

/**
 * @fn     im_gimbal_position_init
 * @brief  设置前台位置环的 PI 参数并清空目标、反馈和积分。
 * @param  config 应用提供的配置，不能为空。
 * @retval IM_OK 成功，IM_ERR_INVALID_PARAM 表示配置不支持。
 */
error_code_t im_gimbal_position_init(const gimbal_position_config_t *config)
{
    /* 1. 校验应用给出的定点 PI 范围。 */
    if (config == NULL || config->feedback_timeout_ms == 0U ||
        config->kp_q15 < 0 || config->ki_step_q15 < 0 || config->speed_limit_q15 <= 0 ||
        config->kp_shift < -31 || config->kp_shift > 31 ||
        config->ki_shift < -31 || config->ki_shift > 31) {
        return IM_ERR_INVALID_PARAM;
    }

    /* 2. 装配并复位位置环。 */
    s_feedback_timeout_ms = config->feedback_timeout_ms;
    s_position = (gimbal_position_t){0};
    s_positionPi = (IMCP_PID_HandleType){
        .s16KpGain = config->kp_q15,
        .s16KpShift = config->kp_shift,
        .s16KiGain = config->ki_step_q15,
        .s16KiShift = config->ki_shift,
        .s16UpperIntegralLimit = config->speed_limit_q15,
        .s16LowerIntegralLimit = -config->speed_limit_q15,
        .s16UpperOutputLimit = config->speed_limit_q15,
        .s16LowerOutputLimit = -config->speed_limit_q15,
    };
    IMCP_PID_HandleInit(&s_positionPi);
    return IM_OK;
}

/**
 * @fn     GimbalPosition_SetTarget
 * @brief  保存上位目标或手写目标，供位置环持续跟踪。
 * @param  s16TargetQ15 相对 Yaw 零位的机械目标角，Q15。
 * @retval None
 */
void GimbalPosition_SetTarget(int16_t s16TargetQ15)
{
    s_position.s16TargetQ15 = s16TargetQ15;
    s_position.bTargetValid = true;
}

/**
 * @fn     GimbalPosition_UpdateFeedback
 * @brief  提交本次新取得的机械角并记录到达时间。
 * @param  s16MeasuredQ15 与目标同一零位和基准的机械角，Q15。
 * @retval None
 */
void GimbalPosition_UpdateFeedback(int16_t s16MeasuredQ15)
{
    s_position.s16MeasuredQ15 = s16MeasuredQ15;
    s_position.u32FeedbackAtMs = sys_time_get_ms();
    s_position.bFeedbackValid = true;
}

/**
 * @fn     GimbalPosition_RunSlice
 * @brief  由应用按周期调用，运算位置 PI，并限制机械速度给定。
 * @retval None
 */
void GimbalPosition_RunSlice(void)
{
    uint32_t u32NowMs = sys_time_get_ms();
    int32_t s32ErrorQ15;

    /* 1. 目标或反馈缺失时清除输出，有效转为无效时清积分。 */
    if (!s_position.bTargetValid || !s_position.bFeedbackValid ||
        u32NowMs - s_position.u32FeedbackAtMs >= s_feedback_timeout_ms) {
        if (s_position.bSpeedRefValid) {
            IMCP_PID_HandleInit(&s_positionPi);
        }
        s_position.s16SpeedRefQ15 = 0;
        s_position.bSpeedRefValid = false;
        return;
    }

    /* 2. 按有机械行程限制的坐标计算误差，由 IMC 将宽差值饱和到 Q15。 */
    s32ErrorQ15 = (int32_t)s_position.s16TargetQ15 - s_position.s16MeasuredQ15;
    s_position.s16SpeedRefQ15 = IMCP_PI_Controller(&s_positionPi, s32ErrorQ15);
    s_position.bSpeedRefValid = true;
}

/**
 * @fn     GimbalPosition_GetSpeedRef
 * @brief  读取最近计算的机械速度给定。
 * @param  ps16SpeedQ15 返回速度给定，Q15；无有效给定时返回零。
 * @retval IM_OK 给定有效，IM_ERR_NOT_READY 表示尚无有效给定。
 * @retval IM_ERR_INVALID_PARAM 输出指针为空。
 */
error_code_t GimbalPosition_GetSpeedRef(int16_t *ps16SpeedQ15)
{
    if (ps16SpeedQ15 == NULL) {
        return IM_ERR_INVALID_PARAM;
    }
    *ps16SpeedQ15 = s_position.s16SpeedRefQ15;
    return s_position.bSpeedRefValid ? IM_OK : IM_ERR_NOT_READY;
}
