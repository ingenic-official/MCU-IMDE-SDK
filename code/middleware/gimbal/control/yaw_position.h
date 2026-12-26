/**
 * @file       yaw_position.h
 * @author     武汉MCU产品线团队
 * @brief      Yaw 机械位置环的前台接口。
 *
 * @copyright  版权所有 (北京君正集成电路股份有限公司) {2026}
 * @copyright  Copyright© 2026 Ingenic Semiconductor Co.,Ltd
 */

#ifndef YAW_POSITION_H
#define YAW_POSITION_H

#include <stdint.h>

#include "im_error.h"

typedef struct {
    uint32_t feedback_timeout_ms; /*!< 反馈超时，ms。 */
    int16_t kp_q15;                /*!< 位置比例增益尾数，Q15。 */
    int16_t kp_shift;              /*!< 比例增益移位。 */
    int16_t ki_step_q15;           /*!< 每拍积分增益尾数，Q15。 */
    int16_t ki_shift;              /*!< 积分增益移位。 */
    int16_t speed_limit_q15;       /*!< 速度给定双向限幅，Q15。 */
} gimbal_position_config_t;

/**
 * @brief 在启动位置任务前设置 PI 参数，并清空位置环状态。
 * @param config 应用提供的配置，不能为空。
 * @retval IM_OK 成功，IM_ERR_INVALID_PARAM 表示参数不支持。
 */
error_code_t im_gimbal_position_init(const gimbal_position_config_t *config);

/* 由前台调用。目标角与反馈角共用带符号的机械行程坐标。 */
void GimbalPosition_SetTarget(int16_t s16TargetQ15);
void GimbalPosition_UpdateFeedback(int16_t s16MeasuredQ15);
void GimbalPosition_RunSlice(void);
error_code_t GimbalPosition_GetSpeedRef(int16_t *ps16SpeedQ15);

#endif /* YAW_POSITION_H */
