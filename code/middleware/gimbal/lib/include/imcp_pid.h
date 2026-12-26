/**
 * @file imcp_pid.h
 * @author 武汉MCU产品线团队
 * 原注释署名：IV 泛视频产品线团队
 * @brief 云台所需的定点 PI 接口。
 *
 * @copyright 版权所有 (北京君正集成电路股份有限公司) {2025}
 * @copyright Copyright© 2025 Ingenic Semiconductor Co.,Ltd
 *
 * This program is free software; you can redistribute  it and/or modify it
 * under  the terms of  the GNU General  Public License as published by the
 * Free Software Foundation;  either version 2 of the  License, or (at your
 * option) any later version.
 */

#ifndef IMCP_PID_H
#define IMCP_PID_H

#include "imcp_types.h"

#ifdef __cplusplus
extern "C" {
#endif

/** @brief PI 控制参数和运行状态。 */
typedef struct {
    int16_t s16KpGain;             /*!< 比例增益的 Q15 尾数。 */
    int16_t s16KiGain;             /*!< 每拍积分增益的 Q15 尾数。 */
    int16_t s16KdGain;             /*!< 微分增益的 Q15 尾数。 */
    int16_t s16Kaw;                /*!< 预留抗积分饱和增益。 */
    int16_t s16Krg;                /*!< 预留快速恢复增益。 */
    int32_t s32IntegralTerm;       /*!< 当前积分状态，Q31。 */
    Q15_t s16UpperIntegralLimit;   /*!< 积分上限，Q15。 */
    Q15_t s16LowerIntegralLimit;   /*!< 积分下限，Q15。 */
    int16_t s16UpperOutputLimit;   /*!< 控制量上限，Q15。 */
    int16_t s16LowerOutputLimit;   /*!< 控制量下限，Q15。 */
    int32_t s32PrevProcessVarError; /*!< 上一拍控制误差，Q15。 */
    int32_t s32PrevOutput;         /*!< 上一拍输出，Q15。 */
    bool bLastSaturated;           /*!< 上一拍输出触发限幅。 */
    int16_t s16KpShift;            /*!< 比例增益移位。 */
    int16_t s16KiShift;            /*!< 积分增益移位。 */
    int16_t s16KdShift;            /*!< 微分增益移位。 */
    uint32_t u32Reserved[2];       /*!< 预留扩展空间，填零。 */
} IMCP_PID_HandleType;

void IMCP_PID_HandleInit(IMCP_PID_HandleType *pHandle);
int16_t IMCP_PI_Controller(IMCP_PID_HandleType *pHandle, int32_t s32ProcessVarError);

#ifdef __cplusplus
}
#endif

#endif /* IMCP_PID_H */
