/**
 * @file       main.c
 * @author     武汉MCU产品线团队
 * @brief      使用模拟霍尔数据演示解角和 SVPWM 计算。
 *
 * @copyright  版权所有 (北京君正集成电路股份有限公司) {2026}
 * @copyright  Copyright© 2026 Ingenic Semiconductor Co.,Ltd
 */

#include "hall_angle.h"
#include "im_log.h"
#include "mc_foc.h"

/**
 * @fn     main
 * @brief  从一组模拟霍尔数据计算电角和三相比较值。
 * @retval 0 计算成功，其余为输入或调制错误。
 */
int main(void)
{
    const gimbal_hall_cal_t hall_cal = {
        .u16Center1 = 2048U,
        .u16Center2 = 2048U,
        .s16X1Gain = 16,
        .s16Y2Gain = 16,
    };
    const gimbal_hall_sample_t sample = { .u16Hall1 = 3072U, .u16Hall2 = 3072U };
    const IMCP_DQ_Q15_T voltage_dq = { .s16Q = 8192 };
    gimbal_motor_t motor = { .user = { .u32PwmPeriodTicks = 546U } };
    uint16_t phase;
    error_code_t ret;

    /* 1. 将模拟样本解算为一圈 65536 计数的电角。 */
    if (!im_gimbal_hall_get_phase(&hall_cal, sample.u16Hall1, sample.u16Hall2, &phase)) {
        IM_LOGE("gimbal example: invalid Hall sample");
        return (int)IM_ERR_INVALID_PARAM;
    }

    /* 2. 只计算并打印比较值，供核对调制结果。 */
    ret = im_gimbal_foc_init(&motor);
    if (ret == IM_OK) {
        ret = im_gimbal_svm_update(&motor, phase, &voltage_dq);
    }
    if (ret != IM_OK) {
        IM_LOGE("gimbal example: modulation failed (%d)", (int)ret);
        return (int)ret;
    }

    IM_LOGI("gimbal example: phase=%u pwm U=%u V=%u W=%u",
            (unsigned int)phase, (unsigned int)motor.pwm.svm.CntPhA,
            (unsigned int)motor.pwm.svm.CntPhB, (unsigned int)motor.pwm.svm.CntPhC);
    return 0;
}
