#include "hal_dtrng.h"

#include "im_check.h"
#include "im_log.h"
#include "im_time.h"

static bool hal_dtrng_u8_bool_is_valid(uint8_t value)
{
    return (value == 0U) || (value == 1U);
}

static bool hal_dtrng_line_enable_is_valid(uint32_t line_enable)
{
    return line_enable <= HAL_DTRNG_LINE_ENABLE_MAX;
}

static bool hal_dtrng_div_num_is_valid(uint32_t div_num)
{
    return div_num <= HAL_DTRNG_DIV_NUM_MAX;
}

static bool hal_dtrng_init_config_is_valid(const hal_dtrng_init_t *init)
{
    return (init != NULL) &&
           hal_dtrng_line_enable_is_valid(init->line_enable) &&
           hal_dtrng_div_num_is_valid(init->div_num) &&
           hal_dtrng_u8_bool_is_valid(init->interrupt_mask);
}

error_code_t hal_dtrng_init_config_default(hal_dtrng_init_t *init)
{
    IM_HAL_PARAM_CHECK_RETURN(init != NULL, IM_ERR_INVALID_PARAM);

    init->line_enable = HAL_DTRNG_DEFAULT_LINE_ENABLE;
    init->div_num = HAL_DTRNG_DEFAULT_DIV_NUM;
    init->interrupt_mask = 1U;
    return IM_OK;
}

error_code_t hal_dtrng_init(dtrng_regs_t *dtrngx,
                            const hal_dtrng_init_t *init)
{
    IM_HAL_PARAM_CHECK_RETURN(HAL_IS_DTRNG_ALL_INSTANCE(dtrngx), IM_ERR_INVALID_PARAM);
    IM_HAL_PARAM_CHECK_RETURN(hal_dtrng_init_config_is_valid(init), IM_ERR_INVALID_PARAM);

    ll_dtrng_disable(dtrngx);
    ll_dtrng_reset_release(dtrngx);
    ll_dtrng_line_enable_set(dtrngx, init->line_enable);
    ll_dtrng_div_num_set(dtrngx, init->div_num);
    if (init->interrupt_mask != 0U) {
        ll_dtrng_interrupt_mask(dtrngx);
    } else {
        ll_dtrng_interrupt_unmask(dtrngx);
    }
    ll_dtrng_ready_clear(dtrngx);

    return IM_OK;
}

error_code_t hal_dtrng_deinit(dtrng_regs_t *dtrngx)
{
    IM_HAL_PARAM_CHECK_RETURN(HAL_IS_DTRNG_ALL_INSTANCE(dtrngx), IM_ERR_INVALID_PARAM);

    ll_dtrng_disable(dtrngx);
    ll_dtrng_interrupt_mask(dtrngx);
    ll_dtrng_ready_clear(dtrngx);
    ll_dtrng_reset_assert(dtrngx);
    return IM_OK;
}

error_code_t hal_dtrng_line_enable_set(dtrng_regs_t *dtrngx,
                                       uint32_t line_enable)
{
    IM_HAL_PARAM_CHECK_RETURN(HAL_IS_DTRNG_ALL_INSTANCE(dtrngx), IM_ERR_INVALID_PARAM);
    IM_HAL_PARAM_CHECK_RETURN(hal_dtrng_line_enable_is_valid(line_enable), IM_ERR_INVALID_PARAM);

    ll_dtrng_line_enable_set(dtrngx, line_enable);
    return IM_OK;
}

error_code_t hal_dtrng_line_enable_get(const dtrng_regs_t *dtrngx,
                                       uint32_t *line_enable_out)
{
    IM_HAL_PARAM_CHECK_RETURN(HAL_IS_DTRNG_ALL_INSTANCE(dtrngx), IM_ERR_INVALID_PARAM);
    IM_HAL_PARAM_CHECK_RETURN(line_enable_out != NULL, IM_ERR_INVALID_PARAM);

    *line_enable_out = ll_dtrng_line_enable_get(dtrngx);
    return IM_OK;
}

error_code_t hal_dtrng_div_num_set(dtrng_regs_t *dtrngx,
                                   uint32_t div_num)
{
    IM_HAL_PARAM_CHECK_RETURN(HAL_IS_DTRNG_ALL_INSTANCE(dtrngx), IM_ERR_INVALID_PARAM);
    IM_HAL_PARAM_CHECK_RETURN(hal_dtrng_div_num_is_valid(div_num), IM_ERR_INVALID_PARAM);

    ll_dtrng_div_num_set(dtrngx, div_num);
    return IM_OK;
}

error_code_t hal_dtrng_div_num_get(const dtrng_regs_t *dtrngx,
                                   uint32_t *div_num_out)
{
    IM_HAL_PARAM_CHECK_RETURN(HAL_IS_DTRNG_ALL_INSTANCE(dtrngx), IM_ERR_INVALID_PARAM);
    IM_HAL_PARAM_CHECK_RETURN(div_num_out != NULL, IM_ERR_INVALID_PARAM);

    *div_num_out = ll_dtrng_div_num_get(dtrngx);
    return IM_OK;
}

error_code_t hal_dtrng_random_get(dtrng_regs_t *dtrngx,
                                  uint32_t *random_out)
{
    uint64_t start_us;
    uint64_t elapsed_us;

    IM_HAL_PARAM_CHECK_RETURN(HAL_IS_DTRNG_ALL_INSTANCE(dtrngx), IM_ERR_INVALID_PARAM);
    IM_HAL_PARAM_CHECK_RETURN(random_out != NULL, IM_ERR_INVALID_PARAM);

    if (!sys_time_is_initialized() || !ll_dtrng_reset_is_released(dtrngx)) {
        return IM_ERR_NOT_READY;
    }

    ll_dtrng_enable(dtrngx);
    ll_dtrng_ready_clear(dtrngx);

    start_us = sys_time_get_us();
    do {
        if (ll_dtrng_random_ready(dtrngx)) {
            *random_out = ll_dtrng_random_get(dtrngx);
            ll_dtrng_disable(dtrngx);
            ll_dtrng_ready_clear(dtrngx);
            return IM_OK;
        }

        elapsed_us = sys_time_get_us() - start_us;
    } while (elapsed_us < HAL_DTRNG_TIMEOUT_US);

    ll_dtrng_disable(dtrngx);
    IM_LOGE("DTRNG random ready timeout after %u us", (unsigned int)HAL_DTRNG_TIMEOUT_US);
    return IM_ERR_TIMEOUT;
}

error_code_t hal_dtrng_regs_dump(dtrng_regs_t *dtrngx)
{
#if (CONFIG_SDK_ENABLE_DEBUG_HELPERS) && (CONFIG_DTRNG_ENABLE_DEBUG_HELPERS)
    IM_HAL_PARAM_CHECK_RETURN(HAL_IS_DTRNG_ALL_INSTANCE(dtrngx), IM_ERR_INVALID_PARAM);

    IM_LOGI("DTRNG register dump begin");
    IM_LOGI("DTRNG addr:  0x%08x", (unsigned int)(uintptr_t)dtrngx);
    IM_LOGI("DTRNG[0x000] CFG        = 0x%08x", (unsigned int)dtrngx->cfg);
    IM_LOGI("DTRNG[0x004] RANDOMNUM  = 0x%08x", (unsigned int)dtrngx->randomnum);
    IM_LOGI("DTRNG[0x008] STAT       = 0x%08x", (unsigned int)dtrngx->stat);
    IM_LOGI("DTRNG register dump end");
    return IM_OK;
#else
    (void)dtrngx;
    return IM_ERR_UNSUPPORTED;
#endif
}
