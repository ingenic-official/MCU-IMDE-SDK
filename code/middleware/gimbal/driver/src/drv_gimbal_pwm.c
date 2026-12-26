/**
 * @file       drv_gimbal_pwm.c
 * @author     武汉MCU产品线团队
 * @brief      三相 PWM 的载波初始化和影子比较值更新。
 *
 * @copyright  版权所有 (北京君正集成电路股份有限公司) {2026}
 * @copyright  Copyright© 2026 Ingenic Semiconductor Co.,Ltd
 */

#include "drv_gimbal_pwm.h"

#include <stdbool.h>

#include <stddef.h>
#include "hal_cpm.h"
#include "hal_pwm.h"
#include "im_time.h"
#include "ll_pwm.h"

typedef struct {
    gimbal_pwm_config_t config; /*!< 已配置的两组输出和通道映射。 */
    hal_pwm_group_t groups;     /*!< 两组作为一次更新提交。 */
    hal_pwm_handle_t sPwm;     /*!< PWM HAL 句柄。 */
    uint32_t u32LoadWaitUs;    /*!< 等待影子参数装载的时间，μs。 */
    uint16_t u16CarrierTicks;  /*!< 完整载波周期计数，零表示未就绪。 */
} DrvPwm_t;

static DrvPwm_t s_pwm;

/**
 * @fn     gimbal_pwm_update_busy
 * @brief  检查两组 PWM 的影子装载状态。
 * @retval true 至少一组仍在装载，false 两组均空闲。
 */
static bool gimbal_pwm_update_busy(void)
{
    bool bBusy = ll_pwm_is_compare_update_busy(PWM, s_pwm.config.uv_group_index) ||
                 ll_pwm_is_compare_update_busy(PWM, s_pwm.config.w_group_index);
    return bBusy;
}

/**
 * @fn     im_gimbal_pwm_init
 * @brief  在三相引脚保持低电平时配置并启动两组内部载波。
 * @param  config 板级载波给定与 P/N 映射，不能为空。
 * @retval IM_OK 成功，其余为时钟或 PWM 错误码。
 */
error_code_t im_gimbal_pwm_init(const gimbal_pwm_config_t *config)
{
    uint32_t u32ClockHz;
    uint64_t period_ticks;
    error_code_t ret;
    hal_pwm_init_config_t sConfig = {
        .clk_div = HAL_PWM_CLK_DIV_1,
        .mode = HAL_PWM_MODE_EDGE_ALIGNED,
        .init_level = HAL_PWM_PH_NH,
        .idle_level = HAL_PWM_PL_NL,
    };

    /* 1. 读取已配置的 PWM 模块时钟。 */
    if (config == NULL || config->target_hz == 0U ||
        config->uv_group_index >= HAL_PWM_GROUP_COUNT ||
        config->w_group_index >= HAL_PWM_GROUP_COUNT ||
        config->uv_group_index == config->w_group_index) {
        return IM_ERR_INVALID_PARAM;
    }
    ret = hal_cpm_clk_get_rate_hz(HAL_CPM_ID_CLK_CGU_PWM, &u32ClockHz);
    if (ret != IM_OK) {
        return ret;
    }

    /* 2. 边沿模式一个周期为 2 × WTH，两组使用相同参数。 */
    period_ticks = 2ULL * (((uint64_t)u32ClockHz + config->target_hz) /
                             (2ULL * config->target_hz));
    if (u32ClockHz == 0U || period_ticks == 0U || period_ticks > UINT16_MAX) {
        return IM_ERR_INVALID_PARAM;
    }
    if (s_pwm.u16CarrierTicks != 0U) {
        if (s_pwm.u16CarrierTicks == period_ticks &&
            s_pwm.config.target_hz == config->target_hz &&
            s_pwm.config.uv_group_index == config->uv_group_index &&
            s_pwm.config.w_group_index == config->w_group_index &&
            s_pwm.config.u_on_p == config->u_on_p && s_pwm.config.w_on_p == config->w_on_p) {
            return IM_OK;
        }
        return IM_ERR_BUSY;
    }
    s_pwm.config = *config;
    const hal_pwm_group_t uv_group = (hal_pwm_group_t)(1U << config->uv_group_index);
    const hal_pwm_group_t w_group = (hal_pwm_group_t)(1U << config->w_group_index);
    s_pwm.groups = uv_group | w_group;
    sConfig.param.period_count = (uint16_t)(period_ticks / 2U);
    ret = hal_pwm_init(&s_pwm.sPwm, PWM);
    if (ret != IM_OK) {
        return ret;
    }
    ret = hal_pwm_pause_counter(&s_pwm.sPwm, s_pwm.groups);
    if (ret != IM_OK) {
        return ret;
    }
    ret = hal_pwm_group_init(&s_pwm.sPwm, uv_group, &sConfig);
    if (ret != IM_OK) {
        return ret;
    }
    ret = hal_pwm_group_init(&s_pwm.sPwm, w_group, &sConfig);
    if (ret != IM_OK) {
        return ret;
    }

    /* 3. 一次提交两组配置并同步开启内部计数。 */
    ret = hal_pwm_compare_param_update(&s_pwm.sPwm, s_pwm.groups);
    if (ret != IM_OK) {
        return ret;
    }
    ret = hal_pwm_enable(&s_pwm.sPwm, s_pwm.groups);
    if (ret != IM_OK) {
        return ret;
    }
    s_pwm.u32LoadWaitUs = (uint32_t)((2000000ULL * period_ticks + u32ClockHz - 1U) /
                                        u32ClockHz);
    sys_time_delay_us(s_pwm.u32LoadWaitUs);
    if (ll_pwm_is_clk_update_busy(PWM, s_pwm.config.uv_group_index) ||
        ll_pwm_is_clk_update_busy(PWM, s_pwm.config.w_group_index) ||
        gimbal_pwm_update_busy()) {
        return IM_ERR_TIMEOUT;
    }
    s_pwm.u16CarrierTicks = (uint16_t)period_ticks;
    return IM_OK;
}

/**
 * @fn     im_gimbal_pwm_get_period_ticks
 * @brief  读取 PWM 硬件已配置的完整载波周期。
 * @retval 完整载波周期计数，未就绪时为 0。
 */
uint16_t im_gimbal_pwm_get_period_ticks(void)
{
    return s_pwm.u16CarrierTicks;
}

/**
 * @fn     im_gimbal_pwm_update_compare
 * @brief  写入三相高电平计数并提交两组影子寄存器。
 * @param  u_ticks U 相高电平计数。
 * @param  v_ticks V 相高电平计数。
 * @param  w_ticks W 相高电平计数。
 * @note   每相有效范围为 0 到完整载波周期计数。
 * @retval IM_OK 成功，其余为参数、更新忙或 PWM 错误码。
 */
error_code_t im_gimbal_pwm_update_compare(uint16_t u_ticks, uint16_t v_ticks, uint16_t w_ticks)
{
    error_code_t ret;

    /* 1. 校验驱动状态、全部计数和上次更新状态。 */
    if (s_pwm.u16CarrierTicks == 0U) {
        return IM_ERR_NOT_READY;
    }
    if (u_ticks > s_pwm.u16CarrierTicks ||
        v_ticks > s_pwm.u16CarrierTicks ||
        w_ticks > s_pwm.u16CarrierTicks) {
        return IM_ERR_INVALID_PARAM;
    }
    if (gimbal_pwm_update_busy()) {
        return IM_ERR_BUSY;
    }

    /* 2. 按板级映射写入两个组，再一次提交影子比较值。 */
    const hal_pwm_group_t uv_group = (hal_pwm_group_t)(1U << s_pwm.config.uv_group_index);
    const hal_pwm_group_t w_group = (hal_pwm_group_t)(1U << s_pwm.config.w_group_index);
    uint16_t p_ticks = u_ticks;
    uint16_t n_ticks = v_ticks;
    if (!s_pwm.config.u_on_p) {
        p_ticks = v_ticks;
        n_ticks = u_ticks;
    }
    ret = hal_pwm_set_pn_threshold(&s_pwm.sPwm, uv_group, p_ticks, n_ticks);
    if (ret != IM_OK) {
        return ret;
    }
    if (s_pwm.config.w_on_p) {
        ret = hal_pwm_set_p_threshold(&s_pwm.sPwm, w_group, w_ticks);
    } else {
        ret = hal_pwm_set_n_threshold(&s_pwm.sPwm, w_group, w_ticks);
    }
    if (ret != IM_OK) {
        return ret;
    }
    ret = hal_pwm_compare_param_update(&s_pwm.sPwm, s_pwm.groups);
    return ret;
}

/**
 * @fn     im_gimbal_pwm_wait_update
 * @brief  等待比较值装载完成，供首次接通输出使用。
 * @retval IM_OK 装载完成，IM_ERR_TIMEOUT 超时。
 */
error_code_t im_gimbal_pwm_wait_update(void)
{
    if (s_pwm.u16CarrierTicks == 0U) {
        return IM_ERR_NOT_READY;
    }
    sys_time_delay_us(s_pwm.u32LoadWaitUs);
    if (gimbal_pwm_update_busy()) {
        return IM_ERR_TIMEOUT;
    }
    return IM_OK;
}
