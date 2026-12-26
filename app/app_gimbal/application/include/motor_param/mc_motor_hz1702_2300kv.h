/**
 * @file       mc_motor_hz1702_2300kv.h
 * @author     武汉MCU产品线团队
 * @brief      HZ1702-2300KV 电机本体参数与控制整定值。
 *
 * @copyright  版权所有 (北京君正集成电路股份有限公司) {2026}
 * @copyright  Copyright© 2026 Ingenic Semiconductor Co.,Ltd
 */

#ifndef MC_MOTOR_HZ1702_2300KV_H
#define MC_MOTOR_HZ1702_2300KV_H

#include "imcp_types.h"

/* 电机本体。 */
#define MOTOR_NAME                "HZ1702-2300KV"  /*!< 电机型号。 */
#define MOTOR_KV_RPM_PER_V        (2300.0f)        /*!< 电机 Kv，rpm/V。 */
#define MOTOR_POLE_PAIRS          4U               /*!< 电机极对数。 */
#define MOTOR_STATOR_SLOTS        9U               /*!< 定子槽数。 */
#define MOTOR_RS_LINE_OHM         (3.5f)           /*!< 相间电阻，Ω。 */
#define MOTOR_STATOR_L_H          (0.00045f)       /*!< 定子电感，H，沿用资料给出的口径。 */
#define MOTOR_WINDING_CONNECTION  "Y"              /*!< 绕组为星形接线。 */

/* 空载测试数据。 */
#define MOTOR_TEST_VOLTAGE_V      (7.4f)           /*!< 电机资料所用的测试电压，V。 */
#define MOTOR_NO_LOAD_SPEED_RPM   17000U           /*!< 测试电压下的空载机械转速，rpm。 */
#define MOTOR_NO_LOAD_CURRENT_A   (0.2f)           /*!< 测试电压下的空载电流，A。 */

/* 霍尔对齐与零位采样。 */
#define HALL_ALIGN_ANGLE_DEG      (270.0f)         /*!< 对齐给定电角，°，正 Vq 生成 0° 定子电压矢量。 */
#define HALL_ALIGN_VQ_V           (1.5f)           /*!< 上电预定位的 q 轴电压，V。 */
#define HALL_ALIGN_HOLD_MS        300U             /*!< 预定位固定矢量保持时间，ms。 */
#define HALL_ALIGN_STABLE_MS      40U              /*!< 保持末段的稳定采样窗口，ms。 */
#define HALL_ALIGN_ADC_SPAN       48U              /*!< 稳定窗口内单路允许的最大峰峰值，ADC 原始计数。 */
#define HALL_ZERO_SPAN_DEG        (6.0f)           /*!< 零位窗口允许的电角峰峰值，°。 */

/* 霍尔扫转。 */
#define HALL_SWEEP_SPEED_RPM      3U               /*!< 上电扫转的机械给定，rpm。 */
#define HALL_SWEEP_VQ_V           (1.0f)           /*!< 预定位结束后慢扫的 q 轴电压，V。 */

/* 开环对齐。 */
#define OPENLOOP_ALIGN_MS         100U             /*!< 固定电角对齐时间，ms。 */
#define OPENLOOP_START_ANGLE_DEG  (0.0f)           /*!< 对齐起始电角，度。 */

/* 开环运行给定。 */
#define OPENLOOP_VQ_V             (1.0f)           /*!< 开环 q 轴电压，V。 */
#define OPENLOOP_SPEED_RPM        (10.0f)          /*!< 开环机械速度给定，rpm。 */

/* Yaw 位置环限速与 PI。 */
#define POS_MAX_SPEED_RPM         (5.0f)           /*!< 位置环速度给定上限，rpm。 */
#define POS_KP_Q15                Q15(0.5)         /*!< 位置环 Kp 的 Q15 尾数。 */
#define POS_KP_SHIFT              (0)              /*!< Kp 的有符号移位。 */
#define POS_KI_STEP_Q15           Q15(0.0)         /*!< 位置环每 2 ms 的 Ki 尾数。 */
#define POS_KI_SHIFT              (0)              /*!< 每拍 Ki 的有符号移位。 */

#endif /* MC_MOTOR_HZ1702_2300KV_H */
