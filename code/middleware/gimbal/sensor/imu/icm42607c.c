/**
 * @file       icm42607c.c
 * @author     武汉MCU产品线团队
 * @brief      ICM-42607-C SPI 驱动和原始数据解析。
 *
 * @copyright  版权所有 (北京君正集成电路股份有限公司) {2026}
 * @copyright  Copyright© 2026 Ingenic Semiconductor Co.,Ltd
 */

#include "icm42607c.h"

#include <stdbool.h>
#include <stddef.h>
#include <string.h>

#include "im_log.h"
#include "im_spi.h"
#include "im_time.h"

#define IMU_SPI_TIMEOUT_MS        1U       /*!< 单次事务等待上限，ms。 */
#define IMU_RESET_WAIT_US         2000U    /*!< 上电或软复位后的等待时间，us。 */
#define IMU_SENSOR_STARTUP_US     50000U   /*!< 开启六轴后的启动等待，us。 */

#define IMU_REG_DEVICE_CONFIG     0x01U    /*!< SPI 接口配置寄存器。 */
#define IMU_REG_SIGNAL_PATH_RESET 0x02U    /*!< 软复位寄存器。 */
#define IMU_REG_TEMP_DATA1        0x09U    /*!< 温度高字节，六轴数据块起点。 */
#define IMU_REG_PWR_MGMT0         0x1FU    /*!< 六轴电源管理。 */
#define IMU_REG_GYRO_CONFIG0      0x20U    /*!< 陀螺量程和 ODR。 */
#define IMU_REG_ACCEL_CONFIG0     0x21U    /*!< 加速度量程和 ODR。 */
#define IMU_REG_INT_STATUS_DRDY   0x39U    /*!< 数据就绪状态，读清。 */
#define IMU_REG_INT_STATUS        0x3AU    /*!< 中断状态，读清。 */
#define IMU_REG_WHO_AM_I          0x75U    /*!< 芯片型号寄存器。 */

#define IMU_SPI_READ              0x80U    /*!< SPI 地址字节的读取标志。 */
#define IMU_WHO_AM_I_VALUE        0x61U    /*!< ICM-42607-C 的型号值。 */
#define IMU_ID_ATTEMPTS           3U       /*!< 上电识别器件的最多尝试次数。 */
#define IMU_DEVICE_CONFIG_RESET   0x04U    /*!< 接口配置寄存器复位值。 */
#define IMU_SOFT_RESET            0x10U    /*!< 请求软复位。 */
#define IMU_RESET_DONE            0x10U    /*!< 软复位完成标志。 */
#define IMU_DATA_READY            0x01U    /*!< 传感器数据就绪标志。 */
#define IMU_GYRO_250DPS_200HZ     0x68U    /*!< 陀螺范围 ±250 °/s，200 Hz。 */
#define IMU_ACCEL_2G_200HZ        0x68U    /*!< 加速度范围 ±2 g，200 Hz。 */
#define IMU_6AXIS_LOW_NOISE       0x0FU    /*!< 加速度计、陀螺均使用低噪声模式。 */
#define IMU_SAMPLE_BYTES          14U      /*!< 温度和六轴样本共七个 16 位值。 */
#define IMU_AXIS_COUNT            3U       /*!< 加速度计及陀螺各有三轴。 */

static im_spi_t s_imuSpi;
static bool s_bImuReady;

/**
 * @fn     Imu_ReadRegs
 * @brief  在同一次片选内读取连续寄存器。
 * @param  u8Reg 起始地址。
 * @param  pu8Data 接收数据。
 * @param  uLength 待读取字节数，最多 IMU_SAMPLE_BYTES。
 * @retval IM_OK 成功，其余为 SPI 错误码。
 */
static error_code_t Imu_ReadRegs(uint8_t u8Reg, uint8_t *pu8Data, size_t uLength)
{
    uint8_t au8Tx[1U + IMU_SAMPLE_BYTES] = { (uint8_t)(u8Reg | IMU_SPI_READ) };
    uint8_t au8Rx[1U + IMU_SAMPLE_BYTES];
    const im_spi_transfer_t sTransfer = {
        .tx_buffer = au8Tx,
        .rx_buffer = au8Rx,
        .frame_count = 1U + uLength,
    };

    error_code_t ret = im_spi_transfer(&s_imuSpi, &sTransfer, IMU_SPI_TIMEOUT_MS);
    if (ret == IM_OK) {
        memcpy(pu8Data, &au8Rx[1], uLength);
    }
    return ret;
}

/**
 * @fn     Imu_WriteReg
 * @brief  写入一个寄存器。
 * @param  u8Reg 寄存器地址。
 * @param  u8Value 待写数值。
 * @retval IM_OK 成功，其余为 SPI 错误码。
 */
static error_code_t Imu_WriteReg(uint8_t u8Reg, uint8_t u8Value)
{
    const uint8_t au8Tx[] = { u8Reg, u8Value };
    const im_spi_transfer_t sTransfer = {
        .tx_buffer = au8Tx,
        .frame_count = sizeof(au8Tx),
    };

    error_code_t ret = im_spi_transfer(&s_imuSpi, &sTransfer, IMU_SPI_TIMEOUT_MS);
    return ret;
}

/**
 * @fn     Imu_ProbeMisoPull
 * @brief  临时上拉 MISO，对比空闲电平和 SPI 回读。
 * @param  probe 板级 MISO 上拉与电平读取回调，可为空。
 * @retval None
 */
static void Imu_ProbeMisoPull(icm42607c_miso_probe_t probe)
{
    bool idle_high;
    uint8_t u8Value;
    error_code_t ret;

    /* 1. 通过底板回调设置弱上拉并读取空闲电平。 */
    if (probe == NULL) {
        return;
    }
    ret = probe(true, &idle_high);
    if (ret != IM_OK) {
        IM_LOGW("IMU probe MISO pull-up failed: %d", (int)ret);
        return;
    }
    IM_LOGI("IMU probe MISO pull-up idle=%u", (unsigned int)idle_high);

    /* 2. 再读一次 ID，随后恢复无上下拉。 */
    ret = Imu_ReadRegs(IMU_REG_WHO_AM_I, &u8Value, 1U);
    error_code_t eRestore = probe(false, NULL);
    if (ret == IM_OK) {
        IM_LOGI("IMU probe MISO pull-up WHO_AM_I=0x%02X", (unsigned int)u8Value);
    } else {
        IM_LOGW("IMU probe MISO pull-up read failed: %d", (int)ret);
    }
    if (eRestore != IM_OK) {
        IM_LOGW("IMU probe MISO pull restore failed: %d", (int)eRestore);
    }
}

/**
 * @fn     Imu_CheckIdentity
 * @brief  读取芯片 ID，重试失败时输出 SPI 接口配置值。
 * @param  probe 可选的底板 MISO 诊断回调。
 * @retval IM_OK 识别到 ICM-42607-C，其余为型号或 SPI 错误码。
 */
static error_code_t Imu_CheckIdentity(icm42607c_miso_probe_t probe)
{
    uint8_t u8Value;
    error_code_t ret = IM_ERR_NOT_READY;

    /* 1. 型号正确即可继续，失败时记录每次读数。 */
    for (unsigned int uAttempt = 1U; uAttempt <= IMU_ID_ATTEMPTS; ++uAttempt) {
        ret = Imu_ReadRegs(IMU_REG_WHO_AM_I, &u8Value, 1U);
        if (ret == IM_OK) {
            if (u8Value == IMU_WHO_AM_I_VALUE) {
                return IM_OK;
            }
            IM_LOGW("IMU probe %u/%u WHO_AM_I=0x%02X expected=0x%02X",
                    uAttempt, IMU_ID_ATTEMPTS, (unsigned int)u8Value,
                    (unsigned int)IMU_WHO_AM_I_VALUE);
            ret = IM_ERR_NO_DEVICE;
        } else {
            IM_LOGW("IMU probe %u/%u WHO_AM_I read failed: %d",
                    uAttempt, IMU_ID_ATTEMPTS, (int)ret);
        }
        if (uAttempt < IMU_ID_ATTEMPTS) {
            sys_time_delay_us(IMU_RESET_WAIT_US);
        }
    }

    /* 2. 对照另一处寄存器的复位值。 */
    error_code_t eConfigRet = Imu_ReadRegs(IMU_REG_DEVICE_CONFIG, &u8Value, 1U);
    if (eConfigRet == IM_OK) {
        IM_LOGW("IMU probe DEVICE_CONFIG=0x%02X reset=0x%02X",
                (unsigned int)u8Value, (unsigned int)IMU_DEVICE_CONFIG_RESET);
    } else {
        IM_LOGW("IMU probe DEVICE_CONFIG read failed: %d", (int)eConfigRet);
    }
    Imu_ProbeMisoPull(probe);
    return ret;
}

/**
 * @fn     Imu_Configure
 * @brief  识别器件、复位并配置六轴量程和采样频率。
 * @param  probe 可选的底板 MISO 诊断回调。
 * @retval IM_OK 成功，其余为型号、超时或 SPI 错误码。
 */
static error_code_t Imu_Configure(icm42607c_miso_probe_t probe)
{
    uint8_t u8Value;
    error_code_t ret;

    /* 1. 确认型号后请求软复位，读取复位完成状态。 */
    sys_time_delay_us(IMU_RESET_WAIT_US);
    ret = Imu_CheckIdentity(probe);
    if (ret != IM_OK) {
        return ret;
    }
    ret = Imu_WriteReg(IMU_REG_SIGNAL_PATH_RESET, IMU_SOFT_RESET);
    if (ret != IM_OK) {
        return ret;
    }
    sys_time_delay_us(IMU_RESET_WAIT_US);
    ret = Imu_ReadRegs(IMU_REG_INT_STATUS, &u8Value, 1U);
    if (ret != IM_OK) {
        return ret;
    }
    if ((u8Value & IMU_RESET_DONE) == 0U) {
        return IM_ERR_TIMEOUT;
    }

    /* 2. 先配置量程与 ODR，再开启六轴。 */
    ret = Imu_WriteReg(IMU_REG_GYRO_CONFIG0, IMU_GYRO_250DPS_200HZ);
    if (ret != IM_OK) {
        return ret;
    }
    ret = Imu_WriteReg(IMU_REG_ACCEL_CONFIG0, IMU_ACCEL_2G_200HZ);
    if (ret != IM_OK) {
        return ret;
    }
    ret = Imu_WriteReg(IMU_REG_PWR_MGMT0, IMU_6AXIS_LOW_NOISE);
    if (ret == IM_OK) {
        sys_time_delay_us(IMU_SENSOR_STARTUP_US);
    }
    return ret;
}

/**
 * @fn     icm42607c_init
 * @brief  绑定 SPI 总线并初始化 ICM-42607-C。
 * @param  spi_config 底板 SPI 配置。
 * @param  probe 可选的底板 MISO 诊断回调。
 * @retval IM_OK 成功，其余为总线或传感器错误码。
 */
error_code_t icm42607c_init(const im_spi_config_t *spi_config, icm42607c_miso_probe_t probe)
{
    error_code_t ret;

    if (spi_config == NULL) {
        return IM_ERR_INVALID_PARAM;
    }

    if (s_bImuReady) {
        return IM_OK;
    }

    /* 1. 绑定底板已装配的 SPI 配置。 */
    ret = im_spi_init(&s_imuSpi, spi_config);
    if (ret != IM_OK) {
        return ret;
    }

    /* 2. 配置芯片，成功后允许采样。 */
    ret = Imu_Configure(probe);
    if (ret != IM_OK) {
        (void)im_spi_deinit(&s_imuSpi);
        return ret;
    }
    s_bImuReady = true;
    IM_LOGI("IMU ready, WHO_AM_I=0x%02X", (unsigned int)IMU_WHO_AM_I_VALUE);
    return IM_OK;
}

/**
 * @fn     Imu_DecodeRaw
 * @brief  拼接器件复位后的大端有符号样本。
 * @param  pu8Bytes 高字节和低字节。
 * @retval 解码后的 16 位有符号原始计数。
 */
static int16_t Imu_DecodeRaw(const uint8_t *pu8Bytes)
{
    uint16_t u16Raw = (uint16_t)(((uint16_t)pu8Bytes[0] << 8U) | pu8Bytes[1]);
    return (int16_t)u16Raw;
}

/**
 * @fn     icm42607c_read_sample
 * @brief  轮询并读取一帧温度与六轴原始数据。
 * @param  sample_out 成功时接收新样本。
 * @retval IM_OK 成功，IM_ERR_NOT_READY 表示未初始化或无新样本，其余为参数或 SPI 错误码。
 */
error_code_t icm42607c_read_sample(icm42607c_sample_t *sample_out)
{
    uint8_t u8Status;
    uint8_t au8Data[IMU_SAMPLE_BYTES];
    error_code_t ret;

    /* 1. 检查接口和数据就绪状态。 */
    if (sample_out == NULL) {
        return IM_ERR_INVALID_PARAM;
    }
    if (!s_bImuReady) {
        return IM_ERR_NOT_READY;
    }
    ret = Imu_ReadRegs(IMU_REG_INT_STATUS_DRDY, &u8Status, 1U);
    if (ret != IM_OK) {
        return ret;
    }
    if ((u8Status & IMU_DATA_READY) == 0U) {
        return IM_ERR_NOT_READY;
    }

    /* 2. 连读温度和六轴，传输成功后更新输出。 */
    ret = Imu_ReadRegs(IMU_REG_TEMP_DATA1, au8Data, sizeof(au8Data));
    if (ret != IM_OK) {
        return ret;
    }
    sample_out->u64SampleUs = sys_time_get_us();
    sample_out->s16TempRaw = Imu_DecodeRaw(&au8Data[0]);
    for (size_t uAxis = 0U; uAxis < IMU_AXIS_COUNT; ++uAxis) {
        sample_out->as16AccelRaw[uAxis] = Imu_DecodeRaw(&au8Data[2U + 2U * uAxis]);
        sample_out->as16GyroRaw[uAxis] = Imu_DecodeRaw(&au8Data[8U + 2U * uAxis]);
    }
    return IM_OK;
}
