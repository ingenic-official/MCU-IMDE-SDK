/**
 * @file       icm42607c.h
 * @author     武汉MCU产品线团队
 * @brief      ICM-42607-C 初始化和六轴采样接口。
 *
 * @copyright  版权所有 (北京君正集成电路股份有限公司) {2026}
 * @copyright  Copyright© 2026 Ingenic Semiconductor Co.,Ltd
 */

#ifndef ICM42607C_H
#define ICM42607C_H

#include <stdbool.h>
#include <stdint.h>

#include "im_error.h"
#include "im_spi.h"

#define IMU_GYRO_RANGE_DPS 250U /*!< 当前陀螺满量程，°/s。 */

typedef struct {
    int16_t as16AccelRaw[3]; /*!< 芯片坐标系 X/Y/Z 加速度原始计数。 */
    int16_t as16GyroRaw[3];  /*!< 芯片坐标系 X/Y/Z 角速度原始计数。 */
    int16_t s16TempRaw;      /*!< 温度原始计数。 */
    uint64_t u64SampleUs;    /*!< MCU 读取完成时刻，us。 */
} icm42607c_sample_t;

/** @brief 切换 MISO 弱上拉。level_out 非空时同时输出空闲电平。 */
typedef error_code_t (*icm42607c_miso_probe_t)(bool enabled, bool *level_out);

/**
 * @brief 根据底板提供的 SPI 配置初始化 ICM-42607-C。
 * @param spi_config 底板 SPI 总线配置，不能为空。
 * @param probe 可选 MISO 诊断回调，NULL 时跳过上拉诊断。
 * @retval IM_OK 成功，其余为总线或传感器错误。
 */
error_code_t icm42607c_init(const im_spi_config_t *spi_config, icm42607c_miso_probe_t probe);

/**
 * @brief 从前台读取温度和六轴原始样本。
 * @param sample_out 新样本输出，不能为空。
 * @retval IM_OK 成功，IM_ERR_NOT_READY 表示设备未就绪或无新样本。
 */
error_code_t icm42607c_read_sample(icm42607c_sample_t *sample_out);

#endif /* ICM42607C_H */
