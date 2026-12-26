/**
 * @file       motor_tasks.h
 * @author     武汉MCU产品线团队
 * @brief      单轴云台开环连续运行任务入口。
 *
 * @copyright  版权所有 (北京君正集成电路股份有限公司) {2026}
 * @copyright  Copyright© 2026 Ingenic Semiconductor Co.,Ltd
 */

#ifndef MOTOR_TASKS_H
#define MOTOR_TASKS_H

#include "im_error.h"

/**
 * @brief 初始化应用并注册前台周期任务。
 * @note 在板级初始化之后、启动调度时基之前调用。
 * @retval IM_OK 成功，其余为时基、调制或任务注册错误。
 */
error_code_t im_gimbal_tasks_init(void);

#endif /* MOTOR_TASKS_H */
