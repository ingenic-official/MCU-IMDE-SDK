/**
 * @file       mc_motor_hw.c
 * @author     武汉MCU产品线团队
 * @brief      功率板的电机输出启停顺序。
 *
 * @copyright  版权所有 (北京君正集成电路股份有限公司) {2026}
 * @copyright  Copyright© 2026 Ingenic Semiconductor Co.,Ltd
 */

#include "mc_motor_hw.h"

#include <stdbool.h>

#include "board.h"
#include "drv_gimbal_pwm.h"

static bool s_pwm_started;

/**
 * @fn     im_gimbal_motor_start_pwm
 * @brief  装载首组三相比较值，再接通 PWM 和升压 EN。
 * @param  u_ticks U 相高电平计数。
 * @param  v_ticks V 相高电平计数。
 * @param  w_ticks W 相高电平计数。
 * @retval IM_OK 成功，其余为参数、状态或驱动错误码。
 */
error_code_t im_gimbal_motor_start_pwm(uint16_t u_ticks, uint16_t v_ticks, uint16_t w_ticks)
{
    error_code_t ret;

    /* 1. 保持 PWM 引脚为低，直至首组三相参数生效。 */
    if (s_pwm_started) {
        return IM_ERR_BUSY;
    }
    ret = im_gimbal_pwm_update_compare(u_ticks, v_ticks, w_ticks);
    if (ret != IM_OK) {
        return ret;
    }
    ret = im_gimbal_pwm_wait_update();
    if (ret != IM_OK) {
        return ret;
    }

    /* 2. 切换 PWM 复用，再打开升压，失败时回到低电平。 */
    s_pwm_started = true;
    ret = bsp_board_set_motor_pwm_output(true);
    if (ret == IM_OK) {
        ret = Board_SetBoostEnabled(true);
    }
    if (ret != IM_OK) {
        (void)im_gimbal_motor_stop_pwm();
    }
    return ret;
}

/**
 * @fn     im_gimbal_motor_update_pwm
 * @brief  在输出开启时提交下一组三相比较值。
 * @param  u_ticks U 相高电平计数。
 * @param  v_ticks V 相高电平计数。
 * @param  w_ticks W 相高电平计数。
 * @retval IM_OK 成功，其余为状态、参数或驱动错误码。
 */
error_code_t im_gimbal_motor_update_pwm(uint16_t u_ticks, uint16_t v_ticks, uint16_t w_ticks)
{
    if (!s_pwm_started) {
        return IM_ERR_NOT_READY;
    }
    error_code_t ret = im_gimbal_pwm_update_compare(u_ticks, v_ticks, w_ticks);
    return ret;
}

/**
 * @fn     im_gimbal_motor_stop_pwm
 * @brief  将三相驱动输入置低并关闭升压 EN，内部载波保持运行。
 * @note   三相输入低对应低侧导通，关闭升压后 VM 仍可能有电。
 * @retval IM_OK 成功，其余为状态或 GPIO 错误码。
 */
error_code_t im_gimbal_motor_stop_pwm(void)
{
    error_code_t ret;
    error_code_t boost_ret;

    ret = bsp_board_set_motor_pwm_output(false);
    boost_ret = Board_SetBoostEnabled(false);
    if (ret == IM_OK && boost_ret == IM_OK) {
        s_pwm_started = false;
    }
    return ret != IM_OK ? ret : boost_ret;
}
