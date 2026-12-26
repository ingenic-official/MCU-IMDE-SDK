/**
 * @file       mc_foc.c
 * @author     武汉MCU产品线团队
 * @brief      开环 V/f 电角步进、反 Park 与 SVPWM 调制。
 *
 * @copyright  版权所有 (北京君正集成电路股份有限公司) {2026}
 * @copyright  Copyright© 2026 Ingenic Semiconductor Co.,Ltd
 */

#include "mc_foc.h"

#include <stddef.h>

#include "im_log.h"
#include "imcp_math.h"
#include "imcp_pwmc_curr.h"

/**
 * @fn     im_gimbal_foc_init
 * @brief  按实际 PWM 载波计数初始化 SVPWM，并复位开环电角。
 * @param  yaw_motor 已装配用户给定的 Yaw 轴电机对象。
 * @retval IM_OK 成功，IM_ERR_INVALID_PARAM 表示计数尺度超出范围。
 */
error_code_t im_gimbal_foc_init(gimbal_motor_t *yaw_motor)
{
    if (yaw_motor == NULL) {
        return IM_ERR_INVALID_PARAM;
    }

    uint32_t u32PwmPeriodTicks = yaw_motor->user.u32PwmPeriodTicks;
    uint32_t u32SvmPeriodTicks = 2U * u32PwmPeriodTicks;
    uint32_t u32Sqrt3 = (uint32_t)((uint64_t)u32SvmPeriodTicks * SQRT3FACTOR / 16384U);

    /* 1. 按 α、β 的完整 Q15 取值范围限制 IMC 的 32 位中间量。 */
    if (u32PwmPeriodTicks == 0U || u32PwmPeriodTicks > UINT16_MAX / 2U || u32Sqrt3 > UINT16_MAX ||
        u32Sqrt3 + 2U * u32SvmPeriodTicks > (uint32_t)INT32_MAX / 32768U) {
        IM_LOGE("motor modulation init failed: invalid PWM period ticks=%u", (unsigned int)u32PwmPeriodTicks);
        return IM_ERR_INVALID_PARAM;
    }

    /* 2. IMC 的 PWMperiod 使用两倍完整载波计数。 */
    yaw_motor->pwm.svm.PWMperiod = (uint16_t)u32SvmPeriodTicks;
    yaw_motor->pwm.svm.hT_Sqrt3 = (uint16_t)u32Sqrt3;
    im_gimbal_vf_reset(yaw_motor);
    return IM_OK;
}

/**
 * @fn     im_gimbal_svm_update
 * @brief  执行反 Park 和 SVPWM，将三相比较值留在电机句柄中。
 * @param  yaw_motor Yaw 轴电机对象。
 * @param  phase 一整圈为 65536 计数的电角。
 * @param  voltage_dq 指向有效的 d、q 轴电压给定，Q15 标幺。
 * @retval IM_OK 成功，其余为调制未就绪或输出超出载波范围。
 */
error_code_t im_gimbal_svm_update(gimbal_motor_t *yaw_motor, uint16_t phase,
                        const IMCP_DQ_Q15_T *voltage_dq)
{
    IMCP_ALBE_Q15_T sVoltageAlphaBeta;
    if (yaw_motor == NULL || voltage_dq == NULL) {
        return IM_ERR_INVALID_PARAM;
    }

    IMCP_PWMC_HandleType *pSvm = &yaw_motor->pwm.svm;
    uint16_t u16PwmPeriodTicks = pSvm->PWMperiod / 2U;
    int32_t s32Angle = phase;

    /* 1. 将循环相位映射到反 Park 的有符号 Q15 输入。 */
    if (u16PwmPeriodTicks == 0U) {
        return IM_ERR_NOT_READY;
    }

    if (phase > INT16_MAX) {
        s32Angle -= (int32_t)UINT16_MAX + 1;
    }

    /* 2. 反 Park 得到定点电压矢量，再计算三相比较值。 */
    IMCP_InvPark_Q15(voltage_dq, (Q15_t)s32Angle, &sVoltageAlphaBeta);
    (void)IMCP_PWMC_UpdateSVM(pSvm, sVoltageAlphaBeta);
    if (pSvm->CntPhA > u16PwmPeriodTicks ||
        pSvm->CntPhB > u16PwmPeriodTicks ||
        pSvm->CntPhC > u16PwmPeriodTicks) {
        return IM_ERR_INVALID_STATE;
    }

    return IM_OK;
}

/**
 * @fn     im_gimbal_vf_reset
 * @brief  将软件电角复位到对齐位置。
 * @param  yaw_motor Yaw 轴电机对象。
 * @retval None
 */
void im_gimbal_vf_reset(gimbal_motor_t *yaw_motor)
{
    yaw_motor->foc.u16OpenLoopPhase = yaw_motor->user.u16StartPhase;
}

/**
 * @fn     im_gimbal_vf_step
 * @brief  推进手动开环运行电角并生成比较值。
 * @param  yaw_motor Yaw 轴电机对象。
 * @param  step_direction -1 反向、0 保持电角、+1 正向。
 * @retval IM_OK 成功，其余为参数、状态或计算范围错误码。
 */
error_code_t im_gimbal_vf_step(gimbal_motor_t *yaw_motor, int8_t step_direction)
{
    uint16_t u16NextPhase;
    error_code_t ret;

    if (yaw_motor == NULL || step_direction < -1 || step_direction > 1) {
        return IM_ERR_INVALID_PARAM;
    }
    u16NextPhase = (uint16_t)((int32_t)yaw_motor->foc.u16OpenLoopPhase +
                              (int32_t)step_direction * yaw_motor->user.s32PhaseStep);
    ret = im_gimbal_svm_update(yaw_motor, u16NextPhase, &yaw_motor->user.sOpenLoopVoltageDq);
    if (ret == IM_OK) {
        yaw_motor->foc.u16OpenLoopPhase = u16NextPhase;
    }
    return ret;
}
