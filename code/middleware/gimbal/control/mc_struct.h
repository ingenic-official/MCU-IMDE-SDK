/**
 * @file       mc_struct.h
 * @author     武汉MCU产品线团队
 * @brief      云台应用层电机给定和运行状态。
 *
 * @copyright  版权所有 (北京君正集成电路股份有限公司) {2026}
 * @copyright  Copyright© 2026 Ingenic Semiconductor Co.,Ltd
 */

#ifndef MC_STRUCT_H
#define MC_STRUCT_H

#include <stdint.h>

#include "imcp_math.h"
#include "imcp_pwmc_curr.h"

/* PWM 时序、手动开环与霍尔标定给定。 */
typedef struct {
    uint32_t u32PwmPeriodTicks;           /*!< 完整 PWM 载波周期计数，等于 2 × WTH。 */

    /* 开环与霍尔标定给定。 */
    uint32_t u32AlignTimeMs;              /*!< 手动开环的固定电角对齐时间，ms。 */
    uint16_t u16StartPhase;               /*!< 手动开环对齐电角，一圈 65536 计数。 */
    uint16_t u16HallAlignPhase;           /*!< 霍尔标定对齐电角，一圈 65536 计数。 */
    int32_t s32PhaseStep;                 /*!< 每拍正向开环电角增量，单位为相位码。 */
    IMCP_DQ_Q15_T sOpenLoopVoltageDq;     /*!< 手动对齐和运行的 dq 电压，Q15 标幺。 */
    IMCP_DQ_Q15_T sHallAlignVoltageDq;    /*!< 霍尔对齐的 dq 电压，Q15 标幺。 */
    IMCP_DQ_Q15_T sHallSweepVoltageDq;    /*!< 霍尔扫转的 dq 电压，Q15 标幺。 */
} gimbal_motor_config_t;

/* 开环电角状态。 */
typedef struct {
    uint16_t u16OpenLoopPhase; /*!< 当前开环给定电角，一圈 65536 计数。 */
} gimbal_foc_state_t;

/* PWM 运行状态。 */
typedef struct {
    IMCP_PWMC_HandleType svm; /*!< SVPWM 参数和三相比较值，PWMperiod 为载波计数的两倍。 */
} gimbal_pwm_state_t;

typedef struct {
    gimbal_motor_config_t user; /*!< 电机初始化时装配的用户给定。 */
    gimbal_foc_state_t foc;          /*!< 电角运行状态。 */
    gimbal_pwm_state_t pwm;          /*!< PWM 载波与调制状态。 */
} gimbal_motor_t;

#endif /* MC_STRUCT_H */
