/**
 * @file       task_scheduler.h
 * @author     武汉MCU产品线团队
 * @brief      裸机周期任务调度接口。
 *
 * @copyright  版权所有 (北京君正集成电路股份有限公司) {2026}
 * @copyright  Copyright© 2026 Ingenic Semiconductor Co.,Ltd
 */

#ifndef TASK_SCHEDULER_H
#define TASK_SCHEDULER_H

#include <stdint.h>

#include "im_error.h"

typedef void (*gimbal_scheduler_task_t)(void);

/**
 * @brief 清空任务并设置节拍，在启动时基前调用。
 * @param tick_hz 节拍频率，Hz，须非零且整除 1000000。
 * @retval IM_OK 成功，IM_ERR_INVALID_PARAM 表示频率不支持。
 */
error_code_t im_gimbal_scheduler_init(uint32_t tick_hz);

/**
 * @brief 在启动时基前注册前台周期任务。
 * @param task 前台任务回调。
 * @param period_ms 任务周期，ms，须为节拍的整数倍。
 * @retval IM_OK 成功，其余为参数、容量或未初始化错误。
 */
error_code_t im_gimbal_scheduler_create_task(gimbal_scheduler_task_t task, uint32_t period_ms);

/** @brief 预约首拍，在中断配置后调用。未初始化时返回 IM_ERR_NOT_READY。 */
error_code_t im_gimbal_scheduler_start(void);

/** @brief 在前台循环执行到期任务。 */
void im_gimbal_scheduler_run(void);

#endif /* TASK_SCHEDULER_H */
