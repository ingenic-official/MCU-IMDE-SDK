/**
 * @file       mc_para.h
 * @author     武汉MCU产品线团队
 * @brief      云台电机选型、工程参数与定点换算。
 *
 * @copyright  版权所有 (北京君正集成电路股份有限公司) {2026}
 * @copyright  Copyright© 2026 Ingenic Semiconductor Co.,Ltd
 */

#ifndef MC_PARA_H
#define MC_PARA_H

#include <stdint.h>

#include "im_error.h"
#include "mc_struct.h"
#include "motor_param/mc_motor_hz1702_2300kv.h"

/* 工程标幺基准。 */
#define VM_BASE_V                 (5.0)            /*!< 电机母线标称电压，V。 */
#define POS_ANGLE_BASE_DEG        (180.0)          /*!< 机械角 Q15 基准，°。 */
#define POS_SPEED_BASE_RPM        (20.0)           /*!< 机械速度 Q15 基准，rpm。 */

/* 开环步进和按键时序。 */
#define OPENLOOP_PERIOD_MS        1U               /*!< 按键与电角步进周期，ms。 */
#define OPENLOOP_DEBOUNCE_MS      10U              /*!< 启动与释放确认的消抖时间，ms。 */

#define MOTOR_ENABLE              1U               /*!< 1：运行电机和霍尔，0：关闭。 */

/* IMU 使能和 Yaw 轴映射。 */
#define IMU_ENABLE                0U               /*!< 1：初始化 IMU 并注册采样任务，0：关闭。 */
#define IMU_YAW_AXIS              2U               /*!< X=0、Y=1、Z=2，首版按 Z 轴验证。 */
#define IMU_YAW_SIGN              (1)              /*!< IMU 轴与云台 Yaw 的方向，取 +1 或 -1。 */

/* Yaw 位置环时序与反馈超时。 */
#define POS_PERIOD_MS             2U               /*!< Yaw 位置环周期，ms。 */
#define POS_FEEDBACK_TIMEOUT_MS   10U              /*!< 机械角反馈过期时限，ms。 */

/* 霍尔串口观测。 */
#define HALL_PRINT_ENABLE         1U               /*!< 1：输出 Hall: 数据帧，0：关闭。 */
#define HALL_PRINT_PERIOD_MS      20U              /*!< 串口观测间隔，ms。 */
#define HALL_PRINT_DEADBAND       5                /*!< 实时输出的 ADC 计数和 0.1° 电角变化阈值。 */

/* 霍尔标定开关与存储位置。 */
#define HALL_NVM_FLASH_OFFSET     0x00200000U      /*!< 启动 NOR 上霍尔校正记录的绝对偏移。 */
#define HALL_SWEEP_ENABLE         1U               /*!< 1：无记录时自动扫转标定，0：只测预定位。 */
#define HALL_SWEEP_SAMPLE_MS      10U              /*!< 扫转拟合数据的缓存间隔，ms。 */

/* SVPWM 电压基准与 Q15 电压换算。 */
#define DQ_VOLTAGE_BASE_V         (VM_BASE_V / 1.7320508075688772) /*!< SVPWM 的 dq 电压基准，V。 */
#define HALL_ALIGN_VQ_Q15 \
    Q15(HALL_ALIGN_VQ_V / DQ_VOLTAGE_BASE_V + 0.5 / 32768.0) /*!< 预定位 q 轴电压标幺。 */
#define HALL_SWEEP_VQ_Q15 \
    Q15(HALL_SWEEP_VQ_V / DQ_VOLTAGE_BASE_V + 0.5 / 32768.0) /*!< 扫转 q 轴电压标幺。 */
#define OPENLOOP_VQ_Q15 \
    Q15(OPENLOOP_VQ_V / DQ_VOLTAGE_BASE_V + 0.5 / 32768.0) /*!< q 轴电压标幺，四舍五入到 Q15。 */

/* 霍尔对齐电角与判定阈值换算。 */
#define HALL_ALIGN_PHASE \
    ((uint16_t)(uint32_t)(HALL_ALIGN_ANGLE_DEG * 65536.0 / 360.0 + 0.5)) /*!< 对齐电角相位码。 */
#define HALL_ZERO_SPAN_PHASE \
    ((int32_t)(HALL_ZERO_SPAN_DEG * 65536.0 / 360.0 + 0.5)) /*!< 零位窗口允许的相位码峰峰值。 */

/* 开环起始电角与每拍步长。 */
#define OPENLOOP_START_PHASE \
    ((uint16_t)(uint32_t)(OPENLOOP_START_ANGLE_DEG * 65536.0 / 360.0 + 0.5)) /*!< 起始电角的循环相位码。 */
#define OPENLOOP_PHASE_STEP \
    ((int32_t)(OPENLOOP_SPEED_RPM * MOTOR_POLE_PAIRS * OPENLOOP_PERIOD_MS * \
               65536.0 / 60000.0 + 0.5)) /*!< 每拍电角增量，四舍五入为整数相位码。 */

/* 位置环速度输出限幅。 */
#define POS_SPEED_LIMIT_Q15 \
    Q15(POS_MAX_SPEED_RPM / POS_SPEED_BASE_RPM) /*!< 速度给定标幺限幅。 */

/**
 * @brief 装配 Yaw 参数并初始化调制，在启动任务前调用。
 * @param yaw_motor 待初始化的电机对象。
 * @param pwm_period_ticks BSP 已配置的完整载波周期计数。
 * @retval IM_OK 成功，其他值为参数或调制初始化错误。
 */
error_code_t im_gimbal_init_parameter(gimbal_motor_t *yaw_motor, uint16_t pwm_period_ticks);

#endif /* MC_PARA_H */
