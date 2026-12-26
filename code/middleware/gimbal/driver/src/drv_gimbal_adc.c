/**
 * @file       drv_gimbal_adc.c
 * @author     武汉MCU产品线团队
 * @brief      双路霍尔 ADC 软件触发序列和采样读取。
 *
 * @copyright  版权所有 (北京君正集成电路股份有限公司) {2026}
 * @copyright  Copyright© 2026 Ingenic Semiconductor Co.,Ltd
 */

#include "drv_gimbal_adc.h"

#include <stddef.h>

#include "hal_adc.h"

static hal_adc_handle_t s_hallAdc;
static bool s_bHallAdcReady;

/**
 * @fn     im_gimbal_adc_init
 * @brief  配置 SADC0 分频与双通道软件触发序列。
 * @param  clock_div ADC 内部时钟分频配置。
 * @param  first_channel 序列的第一个 ADC 通道。
 * @param  second_channel 序列的第二个 ADC 通道。
 * @retval IM_OK 成功，其余为 ADC 错误码。
 */
error_code_t im_gimbal_adc_init(uint8_t clock_div, uint8_t first_channel, uint8_t second_channel)
{
    const hal_adc_sequence_config_t sequence = {
        .sequence = HAL_ADC_SEQUENCE_0,
        .trigger = HAL_ADC_TRIGGER_SOFTWARE,
        .data_ready_type = HAL_ADC_DRT_SEQUENCE_END,
        .channel_count = 2U,
        .channel = { first_channel, second_channel },
    };
    error_code_t ret;

    if (s_bHallAdcReady) {
        return IM_OK;
    }

    ret = hal_adc_handle_init(&s_hallAdc, ADC0);
    if (ret != IM_OK) {
        return ret;
    }
    s_hallAdc.init.adc_clk_div = clock_div;
    ret = hal_adc_init(&s_hallAdc);
    if (ret != IM_OK) {
        return ret;
    }
    ret = hal_adc_sequence_config(&s_hallAdc, &sequence);
    if (ret != IM_OK) {
        return ret;
    }
    s_bHallAdcReady = true;
    return IM_OK;
}

/**
 * @fn     im_gimbal_adc_is_ready
 * @brief  查询霍尔 ADC 的软件触发序列是否已配置。
 * @retval true 双通道可用，false 双通道未就绪。
 */
bool im_gimbal_adc_is_ready(void)
{
    return s_bHallAdcReady;
}

/**
 * @fn     im_gimbal_adc_read_pair
 * @brief  轮询一次双通道软件转换并返回原始码。
 * @param  timeout_us 转换等待上限，微秒。
 * @param  values_out 两个样本的输出数组，按 ADC 序列顺序排列。
 * @retval IM_OK 成功，其余为参数或 ADC 错误码。
 */
error_code_t im_gimbal_adc_read_pair(uint32_t timeout_us, uint16_t values_out[2])
{
    hal_adc_data_t sData[2U];
    error_code_t ret;

    if (values_out == NULL || timeout_us == 0U) {
        return IM_ERR_INVALID_PARAM;
    }
    if (!s_bHallAdcReady) {
        return IM_ERR_NOT_READY;
    }

    /* 1. 触发转换，等待序列完成，失败时复位序列。 */
    ret = hal_adc_start(&s_hallAdc, HAL_ADC_SEQUENCE_0);
    if (ret != IM_OK) {
        return ret;
    }
    ret = hal_adc_poll_for_conversion(&s_hallAdc, HAL_ADC_SEQUENCE_0, timeout_us);
    if (ret != IM_OK) {
        (void)hal_adc_stop(&s_hallAdc, HAL_ADC_SEQUENCE_0);
        return ret;
    }

    /* 2. 按序列顺序返回原始码。 */
    ret = hal_adc_data_get(&s_hallAdc, HAL_ADC_SEQUENCE_0, sData, 2U);
    if (ret == IM_OK) {
        values_out[0] = sData[0].value;
        values_out[1] = sData[1].value;
    }
    return ret;
}
