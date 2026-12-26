/**
 * @file       board.h
 * @author     武汉MCU产品线团队
 * @brief      云台板的引脚、ADC 通道与 GPIO 接口。
 *
 * @copyright  版权所有 (北京君正集成电路股份有限公司) {2026}
 * @copyright  Copyright© 2026 Ingenic Semiconductor Co.,Ltd
 */

#ifndef APP_GIMBAL_POCKET_BOARD_H
#define APP_GIMBAL_POCKET_BOARD_H

#include <stdbool.h>
#include <stdint.h>

#include "hal_gpio.h"
#include "im_error.h"
#include "hall_angle.h"

/* 板载按键和电机升压。 */
#define KEY_PORT                         GPIOA           /*!< 三个按键所在 GPIO 端口。 */
#define BOOST_EN_PORT                    GPIOA           /*!< 升压使能所在 GPIO 端口。 */
#define KEY_UP_PIN                       GPIO_PIN_10     /*!< UP/K7，PA10，低有效。 */
#define KEY_DOWN_PIN                     GPIO_PIN_9      /*!< DOWN/K8，PA09，低有效。 */
#define KEY_POWER_PIN                    GPIO_PIN_6      /*!< POWER/K1，PA06，低有效。 */
#define BOOST_EN_PIN                     GPIO_PIN_4      /*!< PA04，电机升压使能，高有效。 */

/* 三相 PWM 输出。 */
#define BOARD_PWM_TARGET_HZ              22000U          /*!< Pocket 默认载波频率，Hz。 */
#define BSP_PWM_SOURCE_HZ                12000000U       /*!< PWM CGU 目标频率，Hz。 */
#define PWM_PORT                         GPIOB           /*!< 三相 PWM 所在 GPIO 端口。 */
#define PWM_UV_GROUP_INDEX               5U              /*!< U/V 相共用的 PWM 组。 */
#define PWM_W_GROUP_INDEX                2U              /*!< W 相使用的 PWM 组。 */
#define PWM_U_USES_P                     false           /*!< U 走 N，V 走 P。 */
#define PWM_W_USES_P                     false           /*!< W 走 N。 */
#define PWM_U_PIN                        GPIO_PIN_24     /*!< PB24，PWM11，组 5 N。 */
#define PWM_V_PIN                        GPIO_PIN_25     /*!< PB25，PWM10，组 5 P。 */
#define PWM_W_PIN                        GPIO_PIN_27     /*!< PB27，PWM5，组 2 N。 */
#define PWM_PIN_FUNCTION                 HAL_GPIO_FUNCTION_2 /*!< 三相 PWM 引脚复用功能。 */

/* J8 IMU 的 SPI0 引脚。 */
#define IMU_SPI_CLOCK_HZ                 1000000U        /*!< IMU SPI 目标时钟，Hz。 */
#define IMU_SPI_PORT                     GPIOD            /*!< SPI0 引脚所在端口。 */
#define IMU_SPI_SCLK_PIN                 GPIO_PIN_0       /*!< PD00，SPI0 时钟。 */
#define IMU_SPI_CS_PIN                   GPIO_PIN_1       /*!< PD01，软件片选，低有效。 */
#define IMU_SPI_MOSI_PIN                 GPIO_PIN_2       /*!< PD02，SPI0 发送。 */
#define IMU_SPI_MISO_PIN                 GPIO_PIN_3       /*!< PD03，SPI0 接收。 */
#define IMU_SPI_PIN_FUNCTION             HAL_GPIO_FUNCTION_0 /*!< 三根 SPI 数据和时钟线的复用。 */

/* 双路霍尔引脚及 ADC。 */
#define HALL_ADC_PORT                    GPIOC           /*!< 双路霍尔所在 GPIO 端口。 */
#define HALL1_PIN                        GPIO_PIN_1      /*!< PC01，HAL1。 */
#define HALL2_PIN                        GPIO_PIN_0      /*!< PC00，HAL2。 */
#define HALL1_ADC_CHANNEL                1U              /*!< SADC0 CH1。 */
#define HALL2_ADC_CHANNEL                0U              /*!< SADC0 CH0。 */
#define HALL_ADC_SOURCE_HZ               12000000U       /*!< SADC0 CGU 目标频率，Hz。 */
#define HALL_ADC_CLK_DIV                 2U              /*!< ADC 内部分频寄存器值。 */
#define HALL_ADC_TIMEOUT_US              100U            /*!< 等待双通道转换的上限，μs。 */
#define HALL2_ADC_RANK                   0U              /*!< 软件序列中的第一项。 */
#define HALL1_ADC_RANK                   1U              /*!< 软件序列中的第二项。 */
#define HALL_ADC_CHANNEL_COUNT           2U              /*!< 每个序列转换的通道数。 */

#define KEY_UP_MASK   (1U << 0U) /*!< UP 按下标志。 */
#define KEY_DOWN_MASK  (1U << 1U) /*!< DOWN 按下标志。 */
#define KEY_POWER_MASK (1U << 2U) /*!< POWER 按下标志。 */

/**
 * @brief 在前台读取本板的 HAL1、HAL2 原始采样值。
 * @param sample_out 输出样本，不能为空。
 * @retval IM_OK 成功，其余为参数或 ADC 错误。
 */
error_code_t bsp_board_read_hall(gimbal_hall_sample_t *sample_out);

/**
 * @brief 配置安全电平和启用的板级外设，在启动任务前调用。
 * @param motor_enabled 是否初始化电机 PWM 与霍尔。
 * @param imu_enabled 是否初始化 IMU。
 * @param pwm_target_hz PWM 目标频率，Hz。电机启用时必须大于零。
 * @retval IM_OK 板级初始化完成，其他值为参数或硬件错误。
 */
error_code_t bsp_board_init(bool motor_enabled, bool imu_enabled, uint32_t pwm_target_hz);

/**
 * @brief 接通 PWM 引脚复用或将三相引脚置低，供前台电机任务调用。
 * @param enabled true 接通 PWM，false 将三相引脚置低。
 * @retval IM_OK 成功，其他值为 GPIO 错误。
 */
error_code_t bsp_board_set_motor_pwm_output(bool enabled);
error_code_t Board_SetBoostEnabled(bool bEnabled);
error_code_t Board_ReadKeys(uint8_t *pu8KeyMask);

#endif /* APP_GIMBAL_POCKET_BOARD_H */
