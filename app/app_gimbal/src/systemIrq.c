/**
 * @file       systemIrq.c
 * @author     武汉MCU产品线团队
 * @brief      云台系统中断配置。
 *
 * @copyright  版权所有 (北京君正集成电路股份有限公司) {2026}
 * @copyright  Copyright© 2026 Ingenic Semiconductor Co.,Ltd
 */

#include "systemIrq.h"

#include "im_irq.h"

/**
 * @fn     im_gimbal_irq_init
 * @brief  在板级外设就绪后使能 CPU 外部中断。
 * @retval IM_OK 成功，其余为中断配置错误。
 */
error_code_t im_gimbal_irq_init(void)
{
    error_code_t ret = im_cpu_irq_enable_mexternal();
    return ret;
}
