/**
 * @file       drv_gimbal_pwm.h
 * @author     武汉MCU产品线团队
 * @brief      G32S10 两组边沿对齐 PWM 驱动接口。
 *
 * @copyright  版权所有 (北京君正集成电路股份有限公司) {2026}
 * @copyright  Copyright© 2026 Ingenic Semiconductor Co.,Ltd
 */

#ifndef DRV_GIMBAL_PWM_H
#define DRV_GIMBAL_PWM_H

#include <stdbool.h>
#include <stdint.h>

#include "im_error.h"

typedef struct {
    uint32_t target_hz;      /*!< 载波频率给定，Hz。 */
    uint8_t uv_group_index;  /*!< U、V 共用的 PWM 组编号。 */
    uint8_t w_group_index;   /*!< W 相使用的 PWM 组编号。 */
    bool u_on_p;             /*!< U 相使用 P 通道，V 相使用另一通道。 */
    bool w_on_p;             /*!< W 相使用 P 通道，false 表示使用 N。 */
} gimbal_pwm_config_t;

/**
 * @brief 在三相引脚保持低电平时启动 PWM 载波。
 * @param config 板级目标频率和通道映射，不能为空。
 * @retval IM_OK 成功，其余为参数、时钟或驱动错误。
 */
error_code_t im_gimbal_pwm_init(const gimbal_pwm_config_t *config);

/** @brief 返回完整周期计数，未初始化时返回零。 */
uint16_t im_gimbal_pwm_get_period_ticks(void);

/**
 * @brief 更新三相比较值并请求同时装载。
 * @param u_ticks U 相高电平计数。
 * @param v_ticks V 相高电平计数。
 * @param w_ticks W 相高电平计数。
 * @retval IM_OK 成功，其余为状态、范围或驱动错误。
 */
error_code_t im_gimbal_pwm_update_compare(uint16_t u_ticks, uint16_t v_ticks, uint16_t w_ticks);

/** @brief 等待影子值装载，返回 IM_OK 或状态和超时错误。 */
error_code_t im_gimbal_pwm_wait_update(void);

#endif /* DRV_GIMBAL_PWM_H */
