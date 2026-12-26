/**
 * @file       drv_gimbal_adc.h
 * @author     武汉MCU产品线团队
 * @brief      G32S10 双通道软件触发 ADC 接口。
 *
 * @copyright  版权所有 (北京君正集成电路股份有限公司) {2026}
 * @copyright  Copyright© 2026 Ingenic Semiconductor Co.,Ltd
 */

#ifndef DRV_GIMBAL_ADC_H
#define DRV_GIMBAL_ADC_H

#include <stdbool.h>
#include <stdint.h>

#include "im_error.h"

#define GIMBAL_ADC_MAX_COUNT 4095U /*!< SADC 的 12 位原始码上限。 */

/**
 * @brief 配置一次转换两个通道的软件触发 ADC 序列。
 * @param clock_div ADC 内部分频配置。
 * @param first_channel 第一拍通道。
 * @param second_channel 第二拍通道。
 * @retval IM_OK 成功，其余为 ADC 配置错误。
 */
error_code_t im_gimbal_adc_init(uint8_t clock_div, uint8_t first_channel, uint8_t second_channel);

/** @brief 查询双通道 ADC 序列是否可用。 */
bool im_gimbal_adc_is_ready(void);

/**
 * @brief 在前台触发一次转换并依次返回两个原始样本。
 * @param timeout_us 转换等待上限，微秒。
 * @param values_out 输出数组，须能容纳两个样本。
 * @retval IM_OK 成功，其余为参数、状态或 ADC 错误。
 */
error_code_t im_gimbal_adc_read_pair(uint32_t timeout_us, uint16_t values_out[2]);

#endif /* DRV_GIMBAL_ADC_H */
