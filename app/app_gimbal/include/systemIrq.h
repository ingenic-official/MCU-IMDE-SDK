/**
 * @file       systemIrq.h
 * @author     武汉MCU产品线团队
 * @brief      板级中断初始化入口。
 *
 * @copyright  版权所有 (北京君正集成电路股份有限公司) {2026}
 * @copyright  Copyright© 2026 Ingenic Semiconductor Co.,Ltd
 */

#ifndef SYSTEM_IRQ_H
#define SYSTEM_IRQ_H

#include "im_error.h"

/**
 * @brief 允许 CPU 外部中断，在板级外设和任务就绪后调用。
 * @retval IM_OK 成功，其余为中断配置错误。
 */
error_code_t im_gimbal_irq_init(void);

#endif /* SYSTEM_IRQ_H */
