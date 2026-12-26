/**
 * @file       mc_motor_hw.h
 * @author     武汉MCU产品线团队
 * @brief      功率板载波初始化和电机输出启停接口。
 *
 * @copyright  版权所有 (北京君正集成电路股份有限公司) {2026}
 * @copyright  Copyright© 2026 Ingenic Semiconductor Co.,Ltd
 */

#ifndef MC_MOTOR_HW_H
#define MC_MOTOR_HW_H

#include <stdint.h>

#include "im_error.h"

/**
 * @brief 从前台接通电机输出，首组三相比较值生效后才开启升压。
 * @param u_ticks U 相高电平计数。
 * @param v_ticks V 相高电平计数。
 * @param w_ticks W 相高电平计数。
 * @retval IM_OK 成功，其余为状态、范围或硬件错误。
 */
error_code_t im_gimbal_motor_start_pwm(uint16_t u_ticks, uint16_t v_ticks, uint16_t w_ticks);

/**
 * @brief 从前台提交已开启输出的下一组三相比较值。
 * @param u_ticks U 相高电平计数。
 * @param v_ticks V 相高电平计数。
 * @param w_ticks W 相高电平计数。
 * @retval IM_OK 成功，其余为状态、范围或硬件错误。
 */
error_code_t im_gimbal_motor_update_pwm(uint16_t u_ticks, uint16_t v_ticks, uint16_t w_ticks);

/**
 * @brief 从前台将三相输入置低并关闭升压。
 * @retval IM_OK 成功，其余为 GPIO 错误。
 */
error_code_t im_gimbal_motor_stop_pwm(void);

#endif /* MC_MOTOR_HW_H */
