/**
 * @file       board.c
 * @author     武汉MCU产品线团队
 * @brief      云台板 时钟、GPIO、外设初始化和按键输入。
 *
 * @copyright  版权所有 (北京君正集成电路股份有限公司) {2026}
 * @copyright  Copyright© 2026 Ingenic Semiconductor Co.,Ltd
 */

#include "board.h"

#include <stddef.h>

#include "drv_gimbal_adc.h"
#include "drv_gimbal_pwm.h"
#include "hal_cpm.h"
#include "im_log.h"
#include "icm42607c.h"
#include "im_time.h"

static const hal_gpio_init_t sBoostEn = {
    .gpiox = BOOST_EN_PORT,
    .pin_mask = BOOST_EN_PIN,
    .mode = HAL_GPIO_FUNCTION_OUTPUT_LOW,
};
static const hal_gpio_init_t sKeys = {
    .gpiox = KEY_PORT,
    .pin_mask = KEY_UP_PIN | KEY_DOWN_PIN | KEY_POWER_PIN,
    .mode = HAL_GPIO_FUNCTION_INPUT,
    .pull = HAL_GPIO_PULL_NONE,
};

static bool s_bKeysReady;
static bool s_bHallClockReady;
static bool s_bHallGpioReady;
static bool s_bImuGpioReady;

/**
 * @fn     Board_EnableClock
 * @brief  使能目标外设时钟并设置频率。
 * @param  eGate 外设时钟门控。
 * @param  eClock 外设 CGU 时钟。
 * @param  u32RateHz 请求的时钟频率，Hz。
 * @retval IM_OK 成功，其余为 CPM 错误码。
 */
static error_code_t Board_EnableClock(hal_cpm_id_t eGate, hal_cpm_id_t eClock,
                                      uint32_t u32RateHz)
{
    error_code_t ret = hal_cpm_clk_enable(eGate);

    if (ret != IM_OK) {
        return ret;
    }
    ret = hal_cpm_clk_enable(eClock);
    if (ret != IM_OK) {
        return ret;
    }
    ret = hal_cpm_clk_set_rate_hz(eClock, u32RateHz);
    return ret;
}

/**
 * @fn     board_configure_motor_clocks
 * @brief  配置云台使用的外设时钟。
 * @retval IM_OK 可继续启动，其余为 PWM 时钟错误码。
 */
static error_code_t board_configure_motor_clocks(void)
{
    error_code_t ret;

    ret = Board_EnableClock(HAL_CPM_ID_GATE_PWM, HAL_CPM_ID_CLK_CGU_PWM, BSP_PWM_SOURCE_HZ);
    if (ret != IM_OK) {
        IM_LOGE("PWM clock init failed: %d", (int)ret);
        return ret;
    }

    /* 霍尔时钟失败时保留手动开环运行。 */
    ret = Board_EnableClock(HAL_CPM_ID_GATE_SADC0, HAL_CPM_ID_CLK_CGU_SADC0, HALL_ADC_SOURCE_HZ);
    if (ret != IM_OK) {
        s_bHallClockReady = false;
        IM_LOGW("Hall ADC clock init failed: %d", (int)ret);
        return IM_OK;
    }
    s_bHallClockReady = true;
    return IM_OK;
}

/**
 * @fn     bsp_board_set_motor_pwm_output
 * @brief  设置 PB24、PB25、PB27 的统一引脚模式。
 * @param  enabled true 接通 PWM，false 将三相引脚置低。
 * @retval IM_OK 成功，其余为 GPIO 错误码。
 */
error_code_t bsp_board_set_motor_pwm_output(bool enabled)
{
    hal_gpio_init_t sPins = {
        .gpiox = PWM_PORT,
        .pin_mask = PWM_U_PIN | PWM_V_PIN | PWM_W_PIN,
        .mode = HAL_GPIO_FUNCTION_OUTPUT_LOW,
    };

    if (enabled) {
        sPins.mode = PWM_PIN_FUNCTION;
    }
    error_code_t ret = hal_gpio_init(&sPins);
    return ret;
}

/**
 * @fn     Board_SetBoostEnabled
 * @brief  控制功率板升压使能。
 * @param  bEnabled true 开启，false 关闭。
 * @retval IM_OK 成功，其余为 GPIO 错误码。
 */
error_code_t Board_SetBoostEnabled(bool bEnabled)
{
    error_code_t ret = hal_gpio_write_pin(BOOST_EN_PORT, BOOST_EN_PIN,
                                        bEnabled ? HAL_GPIO_PIN_SET : HAL_GPIO_PIN_RESET);
    return ret;
}

/**
 * @fn     Board_HallGpioInit
 * @brief  配置两路霍尔模拟输入。
 * @retval IM_OK 成功，其余为 GPIO 错误码。
 */
static error_code_t Board_HallGpioInit(void)
{
    hal_gpio_init_t sPins;

    hal_gpio_struct_init(&sPins);
    sPins.gpiox = HALL_ADC_PORT;
    sPins.pin_mask = HALL2_PIN | HALL1_PIN;
    sPins.mode = HAL_GPIO_FUNCTION_0;
    sPins.pull = HAL_GPIO_PULL_NONE;

    error_code_t ret = hal_gpio_init(&sPins);
    return ret;
}

/**
 * @fn     Board_ImuGpioInit
 * @brief  将 IMU 片选置为无效，并配置 SPI0 信号脚复用。
 * @retval IM_OK 成功，其余为 GPIO 错误码。
 */
static error_code_t Board_ImuGpioInit(void)
{
    hal_gpio_init_t sPins;

    hal_gpio_struct_init(&sPins);
    sPins.gpiox = IMU_SPI_PORT;
    sPins.pull = HAL_GPIO_PULL_NONE;

    /* 1. 先将片选拉高，保持 IMU 未选中。 */
    sPins.pin_mask = IMU_SPI_CS_PIN;
    sPins.mode = HAL_GPIO_FUNCTION_OUTPUT_HIGH;
    error_code_t ret = hal_gpio_init(&sPins);
    if (ret != IM_OK) {
        return ret;
    }

    /* 2. 配置时钟与收发数据引脚。 */
    sPins.pin_mask = IMU_SPI_SCLK_PIN | IMU_SPI_MOSI_PIN | IMU_SPI_MISO_PIN;
    sPins.mode = IMU_SPI_PIN_FUNCTION;
    ret = hal_gpio_init(&sPins);
    return ret;
}

/**
 * @fn     board_init_gpio
 * @brief  配置功率板安全电平、按键和传感器引脚。
 * @param  motor_enabled 是否配置按键与霍尔。
 * @param  imu_enabled 是否配置 IMU 引脚。
 * @retval IM_OK 可继续初始化外设，其余为电机输出或按键 GPIO 错误码。
 */
static error_code_t board_init_gpio(bool motor_enabled, bool imu_enabled)
{
    error_code_t ret;

    /* 1. 外设启动前关闭升压，三相输入保持低电平。 */
    ret = hal_gpio_init(&sBoostEn);
    if (ret != IM_OK) {
        return ret;
    }
    ret = bsp_board_set_motor_pwm_output(false);
    if (ret != IM_OK) {
        return ret;
    }

    /* 2. 配置按键和霍尔输入。 */
    if (motor_enabled) {
        s_bKeysReady = false;
        ret = hal_gpio_init(&sKeys);
        if (ret != IM_OK) {
            return ret;
        }
        s_bKeysReady = true;

        s_bHallGpioReady = false;
        ret = Board_HallGpioInit();
        if (ret == IM_OK) {
            s_bHallGpioReady = true;
        } else {
            IM_LOGW("Hall GPIO init failed: %d", (int)ret);
        }
    }

    /* 3. 配置 IMU 的 SPI 引脚。 */
    s_bImuGpioReady = false;
    if (imu_enabled) {
        ret = Board_ImuGpioInit();
        if (ret == IM_OK) {
            s_bImuGpioReady = true;
        } else {
            IM_LOGW("IMU GPIO init failed: %d", (int)ret);
        }
    }
    return IM_OK;
}

/**
 * @fn     Board_ReadKeys
 * @brief  读取 UP、DOWN 和 POWER 的原始按下状态。
 * @param  pu8KeyMask 返回按键位图，置位表示按下。
 * @retval IM_OK 成功，其余为参数、状态或 GPIO 错误码。
 */
error_code_t Board_ReadKeys(uint8_t *pu8KeyMask)
{
    hal_gpio_pin_state_t eUp;
    hal_gpio_pin_state_t eDown;
    hal_gpio_pin_state_t ePower;
    error_code_t ret;

    /* 1. 校验输出参数与板级初始化状态。 */
    if (pu8KeyMask == NULL) {
        return IM_ERR_INVALID_PARAM;
    }
    if (!s_bKeysReady) {
        return IM_ERR_NOT_READY;
    }

    /* 2. 读取三个低有效输入，全部成功后返回位图。 */
    ret = hal_gpio_read_pin(KEY_PORT, KEY_UP_PIN, &eUp);
    if (ret != IM_OK) {
        return ret;
    }
    ret = hal_gpio_read_pin(KEY_PORT, KEY_DOWN_PIN, &eDown);
    if (ret != IM_OK) {
        return ret;
    }
    ret = hal_gpio_read_pin(KEY_PORT, KEY_POWER_PIN, &ePower);
    if (ret == IM_OK) {
        *pu8KeyMask = (eUp == HAL_GPIO_PIN_RESET ? KEY_UP_MASK : 0U) |
                      (eDown == HAL_GPIO_PIN_RESET ? KEY_DOWN_MASK : 0U) |
                      (ePower == HAL_GPIO_PIN_RESET ? KEY_POWER_MASK : 0U);
    }
    return ret;
}

/**
 * @fn     board_imu_set_chip_select
 * @brief  更新软件片选电平。
 * @param  pContext SPI 回调上下文。
 * @param  eActiveLevel 片选的有效电平。
 * @param  bActive true 选中器件，false 释放片选。
 * @retval IM_OK 成功，其余为 GPIO 错误码。
 */
static error_code_t board_imu_set_chip_select(void *pContext, im_spi_cs_active_level_t eActiveLevel,
                                      bool bActive)
{
    (void)pContext;
    (void)eActiveLevel;

    hal_gpio_pin_state_t eLevel = HAL_GPIO_PIN_SET;
    if (bActive) {
        eLevel = HAL_GPIO_PIN_RESET;
    }
    error_code_t ret = hal_gpio_write_pin(IMU_SPI_PORT, IMU_SPI_CS_PIN, eLevel);
    return ret;
}

/**
 * @fn     board_imu_probe_miso
 * @brief  设置 J8 MISO 的弱上拉并按需读取空闲电平。
 * @param  enabled true 开启弱上拉，false 恢复无上下拉。
 * @param  level_out 接收电平，NULL 表示只设置上拉。
 * @retval IM_OK 成功，其余为 GPIO 错误。
 */
static error_code_t board_imu_probe_miso(bool enabled, bool *level_out)
{
    hal_gpio_pull_t pull = HAL_GPIO_PULL_NONE;
    if (enabled) {
        pull = HAL_GPIO_PULL_UP;
    }
    error_code_t ret = hal_gpio_set_pull(IMU_SPI_PORT, IMU_SPI_MISO_PIN, pull);
    if (ret == IM_OK && level_out != NULL) {
        hal_gpio_pin_state_t idle;
        sys_time_delay_us(50U);
        if (hal_gpio_read_pin(IMU_SPI_PORT, IMU_SPI_MISO_PIN, &idle) == IM_OK) {
            *level_out = idle == HAL_GPIO_PIN_SET;
        } else {
            (void)hal_gpio_set_pull(IMU_SPI_PORT, IMU_SPI_MISO_PIN, HAL_GPIO_PULL_NONE);
            ret = IM_ERR_NOT_READY;
        }
    }
    return ret;
}

/**
 * @fn     board_init_imu
 * @brief  配置 Pocket J8 的 SPI 总线与软件片选并初始化 IMU。
 * @retval IM_OK 成功，其余为 SPI 或 IMU 错误。
 */
static error_code_t board_init_imu(void)
{
    im_spi_config_t config;
    error_code_t ret;

    im_spi_config_struct_init(&config);
    config.hal_config.instance = SPI0;
    config.hal_config.clock_hz = IMU_SPI_CLOCK_HZ;
    config.hal_config.bits_per_word = 8U;
    config.hal_config.clock_polarity = HAL_SPI_CLOCK_POLARITY_LOW;
    config.hal_config.clock_phase = HAL_SPI_CLOCK_PHASE_FIRST_EDGE;
    config.transfer_mode = IM_SPI_TRANSFER_POLLING;
    config.timeout_ms = 1U;
    ret = im_spi_software_cs_config(&config, IM_SPI_CS_ACTIVE_LOW, NULL, board_imu_set_chip_select, NULL);
    if (ret == IM_OK) {
        ret = icm42607c_init(&config, board_imu_probe_miso);
    }
    return ret;
}

/**
 * @fn     bsp_board_read_hall
 * @brief  按 Pocket 霍尔通道映射读取双路原始 ADC 值。
 * @param  sample_out 输出样本。
 * @retval IM_OK 成功，其余为参数或 ADC 读取错误。
 */
error_code_t bsp_board_read_hall(gimbal_hall_sample_t *sample_out)
{
    uint16_t values[HALL_ADC_CHANNEL_COUNT];
    error_code_t ret;

    if (sample_out == NULL) {
        return IM_ERR_INVALID_PARAM;
    }
    ret = im_gimbal_adc_read_pair(HALL_ADC_TIMEOUT_US, values);
    if (ret == IM_OK) {
        sample_out->u16Hall1 = values[HALL1_ADC_RANK];
        sample_out->u16Hall2 = values[HALL2_ADC_RANK];
    }
    return ret;
}

/**
 * @fn     board_init_peripherals
 * @brief  初始化 PWM、霍尔 ADC 和 IMU。
 * @param  motor_enabled 是否初始化 PWM 和霍尔 ADC。
 * @param  imu_enabled 是否初始化 IMU。
 * @param  pwm_target_hz PWM 目标频率，Hz。
 * @retval IM_OK 可以继续启动，其余为 PWM 初始化错误码。
 */
static error_code_t board_init_peripherals(bool motor_enabled, bool imu_enabled,
                                           uint32_t pwm_target_hz)
{
    error_code_t ret;

    /* 1. 启动 PWM 和霍尔 ADC。 */
    if (motor_enabled) {
        const gimbal_pwm_config_t pwm_config = {
            .target_hz = pwm_target_hz,
            .uv_group_index = PWM_UV_GROUP_INDEX,
            .w_group_index = PWM_W_GROUP_INDEX,
            .u_on_p = PWM_U_USES_P,
            .w_on_p = PWM_W_USES_P,
        };
        ret = im_gimbal_pwm_init(&pwm_config);
        if (ret != IM_OK) {
            IM_LOGE("PWM init failed: %d", (int)ret);
            return ret;
        }

        if (s_bHallClockReady && s_bHallGpioReady) {
            ret = im_gimbal_adc_init(HALL_ADC_CLK_DIV, HALL2_ADC_CHANNEL, HALL1_ADC_CHANNEL);
            if (ret != IM_OK) {
                IM_LOGW("Hall ADC init failed: %d", (int)ret);
            }
        }
    }

    /* 2. 初始化 SPI IMU。 */
    if (imu_enabled && s_bImuGpioReady) {
        ret = board_init_imu();
        if (ret != IM_OK) {
            IM_LOGW("IMU init failed: %d", (int)ret);
        }
    }
    return IM_OK;
}

/**
 * @fn     bsp_board_init
 * @brief  保持输出安全电平，依次配置 GPIO、板级时钟和启用的外设。
 * @param  motor_enabled 是否初始化电机 PWM 与霍尔。
 * @param  imu_enabled 是否初始化 IMU。
 * @param  pwm_target_hz PWM 目标频率，Hz。
 * @retval IM_OK 成功，其他值为参数或板级初始化错误。
 */
error_code_t bsp_board_init(bool motor_enabled, bool imu_enabled, uint32_t pwm_target_hz)
{
    error_code_t ret;

    /* 1. 先保持功率板输出关闭，再准备外设引脚。 */
    ret = board_init_gpio(motor_enabled, imu_enabled);
    if (ret != IM_OK) {
        return ret;
    }
    if (motor_enabled && pwm_target_hz == 0U) {
        return IM_ERR_INVALID_PARAM;
    }

    /* 2. 配置电机外设时钟并启动所选外设。 */
    if (motor_enabled) {
        ret = board_configure_motor_clocks();
        if (ret != IM_OK) {
            return ret;
        }
    }
    ret = board_init_peripherals(motor_enabled, imu_enabled, pwm_target_hz);
    return ret;
}
