/**
 * @file       mc_foc.h
 * @author     武汉MCU产品线团队
 * @brief      云台开环 V/f 驱动与 SVPWM 接口。
 *
 * @copyright  版权所有 (北京君正集成电路股份有限公司) {2026}
 * @copyright  Copyright© 2026 Ingenic Semiconductor Co.,Ltd
 */

#ifndef MC_FOC_H
#define MC_FOC_H

#include <stdint.h>

#include "im_error.h"
#include "imcp_math.h"
#include "mc_struct.h"

/**
 * @brief 按板级 PWM 周期初始化调制，启动电机任务前调用。
 * @param yaw_motor 已装配参数的电机对象，不能为空。
 * @retval IM_OK 成功，IM_ERR_INVALID_PARAM 表示对象或周期无效。
 */
error_code_t im_gimbal_foc_init(gimbal_motor_t *yaw_motor);

/**
 * @brief 在前台计算并检查 SVPWM 比较值，结果保存在电机对象内。
 * @param yaw_motor 已初始化的电机对象，不能为空。
 * @param phase 电角相位码，一整圈为 65536 计数。
 * @param voltage_dq Q15 电压给定，不能为空。
 * @retval IM_OK 成功，其余为参数、状态或范围错误。
 */
error_code_t im_gimbal_svm_update(gimbal_motor_t *yaw_motor, uint16_t phase,
                                   const IMCP_DQ_Q15_T *voltage_dq);

/**
 * @brief 在前台把开环电角重置到起始角。
 * @param yaw_motor 有效电机对象，不能为空。
 */
void im_gimbal_vf_reset(gimbal_motor_t *yaw_motor);

/**
 * @brief 在前台推进开环电角并计算比较值。
 * @param yaw_motor 已初始化的电机对象，不能为空。
 * @param step_direction -1 反向、0 保持、+1 正向。
 * @retval IM_OK 成功，其余为参数、状态或范围错误。
 */
error_code_t im_gimbal_vf_step(gimbal_motor_t *yaw_motor, int8_t step_direction);

#endif /* MC_FOC_H */
