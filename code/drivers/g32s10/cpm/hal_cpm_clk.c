#include "hal_cpm_internal.h"
#include "ll_cpm.h"
#include "base.h"
#include "im_time.h"
#include "im_utils.h"

#define HAL_CPM_ROSC2_RATE_16M_HZ      16000000U
#define HAL_CPM_ROSC2_RATE_24M_HZ      24000000U
#define HAL_CPM_ROSC2_RATE_32M_HZ      32000000U
#define HAL_CPM_ROSC2_RATE_48M_HZ      48000000U
#define HAL_CPM_RTCLK_DIVIDER          512U
/* Poll count, not a time unit. */
#define HAL_CPM_CLOCK_UPDATE_TIMEOUT   100000U

static error_code_t hal_cpm_rosc2_fsel_to_rate(uint32_t fsel,
                                               uint32_t *rate_hz_out)
{
    IM_HAL_PARAM_CHECK(rate_hz_out != NULL);

    switch (fsel) {
    case AON_ROSC2_FSEL_16M:
        *rate_hz_out = HAL_CPM_ROSC2_RATE_16M_HZ;
        return IM_OK;
    case AON_ROSC2_FSEL_24M:
        *rate_hz_out = HAL_CPM_ROSC2_RATE_24M_HZ;
        return IM_OK;
    case AON_ROSC2_FSEL_32M:
        *rate_hz_out = HAL_CPM_ROSC2_RATE_32M_HZ;
        return IM_OK;
    case AON_ROSC2_FSEL_48M:
        *rate_hz_out = HAL_CPM_ROSC2_RATE_48M_HZ;
        return IM_OK;
    default:
        return IM_ERR_UNSUPPORTED;
    }
}

static error_code_t hal_cpm_rosc2_rate_to_fsel(uint32_t rate_hz,
                                               aon_rosc2_fsel_t *fsel_out)
{
    IM_HAL_PARAM_CHECK(fsel_out != NULL);

    switch (rate_hz) {
    case HAL_CPM_ROSC2_RATE_16M_HZ:
        *fsel_out = AON_ROSC2_FSEL_16M;
        return IM_OK;
    case HAL_CPM_ROSC2_RATE_24M_HZ:
        *fsel_out = AON_ROSC2_FSEL_24M;
        return IM_OK;
    case HAL_CPM_ROSC2_RATE_32M_HZ:
        *fsel_out = AON_ROSC2_FSEL_32M;
        return IM_OK;
    case HAL_CPM_ROSC2_RATE_48M_HZ:
        *fsel_out = AON_ROSC2_FSEL_48M;
        return IM_OK;
    default:
        return IM_ERR_UNSUPPORTED;
    }
}

static error_code_t hal_cpm_get_root_rate_hz(hal_cpm_id_t id,
                                             uint32_t *rate_hz_out)
{
    IM_HAL_PARAM_CHECK(rate_hz_out != NULL);

    switch (id) {
    case HAL_CPM_ID_CLK_EXTAL:
        *rate_hz_out = (uint32_t)EXTAL_CLOCK_HZ;
        return IM_OK;
    case HAL_CPM_ID_CLK_ROSC2:
        return hal_cpm_rosc2_fsel_to_rate(ll_aon_get_rosc2_fsel(),
                                          rate_hz_out);
    default:
        return IM_ERR_UNSUPPORTED;
    }
}

static bool hal_cpm_lpclk_uses_rosc2(void)
{
    return ll_aon_get_lpclk_source() == (uint32_t)AON_LPCLK_SRC_ROSC2;
}

static bool hal_cpm_is_lp_main_clock(hal_cpm_id_t id)
{
    return (id == HAL_CPM_ID_CLK_HMCLK) ||
           (id == HAL_CPM_ID_CLK_PMCLK) ||
           (id == HAL_CPM_ID_CLK_CPU_V0);
}

static error_code_t hal_cpm_wait_cdr_not_busy(volatile uint32_t *cdr)
{
    uint32_t timeout = HAL_CPM_CLOCK_UPDATE_TIMEOUT;

    IM_HAL_PARAM_CHECK(cdr != NULL);

    while (ll_cpm_cdr_is_busy(cdr)) {
        if (timeout == 0U) {
            return IM_ERR_TIMEOUT;
        }

        timeout--;
    }

    return IM_OK;
}

error_code_t hal_cpm_apply_cdr_update(volatile uint32_t *cdr)
{
    error_code_t ret;

    IM_HAL_PARAM_CHECK(cdr != NULL);

    ll_cpm_cdr_set_ce(cdr);

    ret = hal_cpm_wait_cdr_not_busy(cdr);

    ll_cpm_cdr_clear_ce(cdr);

    return ret;
}

static error_code_t hal_cpm_wait_main_clock_idle(hal_cpm_id_t id)
{
    uint32_t timeout = HAL_CPM_CLOCK_UPDATE_TIMEOUT;
    bool is_busy;

    do {
        switch (id) {
        case HAL_CPM_ID_CLK_CCLK:
        case HAL_CPM_ID_CLK_L2CLK:
            is_busy = ll_cpm_is_cdiv_busy();
            break;
        case HAL_CPM_ID_CLK_H1CLK:
            is_busy = ll_cpm_is_h1div_busy();
            break;
        case HAL_CPM_ID_CLK_H2CLK:
        case HAL_CPM_ID_CLK_PCLK:
            is_busy = ll_cpm_is_h2div_busy();
            break;
        case HAL_CPM_ID_CLK_HMCLK:
        case HAL_CPM_ID_CLK_PMCLK:
            is_busy = ll_cpm_is_hmdiv_busy();
            break;
        case HAL_CPM_ID_CLK_CPU_V0:
            is_busy = ll_cpm_is_v0div_busy();
            break;
        default:
            return IM_ERR_UNSUPPORTED;
        }

        if (!is_busy) {
            return IM_OK;
        }

        if (timeout == 0U) {
            return IM_ERR_TIMEOUT;
        }

        timeout--;
    } while (true);
}

static error_code_t hal_cpm_apply_main_clock_update(hal_cpm_id_t id)
{
    error_code_t ret;

    switch (id) {
    case HAL_CPM_ID_CLK_CCLK:
    case HAL_CPM_ID_CLK_L2CLK:
        ll_cpm_set_cpu_clock_update();
        ret = hal_cpm_wait_main_clock_idle(id);
        ll_cpm_clear_cpu_clock_update();
        return ret;
    case HAL_CPM_ID_CLK_H1CLK:
        ll_cpm_set_h1_clock_update();
        ret = hal_cpm_wait_main_clock_idle(id);
        ll_cpm_clear_h1_clock_update();
        return ret;
    case HAL_CPM_ID_CLK_H2CLK:
    case HAL_CPM_ID_CLK_PCLK:
        ll_cpm_set_h2_p_clock_update();
        ret = hal_cpm_wait_main_clock_idle(id);
        ll_cpm_clear_h2_p_clock_update();
        return ret;
    case HAL_CPM_ID_CLK_HMCLK:
    case HAL_CPM_ID_CLK_PMCLK:
        ll_cpm_set_hm_pm_clock_update();
        ret = hal_cpm_wait_main_clock_idle(id);
        ll_cpm_clear_hm_pm_clock_update();
        return ret;
    case HAL_CPM_ID_CLK_CPU_V0:
        ll_cpm_set_v0_clock_update();
        ret = hal_cpm_wait_main_clock_idle(id);
        ll_cpm_clear_v0_clock_update();
        return ret;
    default:
        return IM_ERR_UNSUPPORTED;
    }
}

static error_code_t hal_cpm_sclk_a_source_to_parent(uint32_t source, hal_cpm_id_t *parent_id_out)
{
    IM_HAL_PARAM_CHECK(parent_id_out != NULL);

    switch (source) {
    case CPM_SCLK_A_SRC_EXCLK:
        *parent_id_out = HAL_CPM_ID_CLK_EXTAL;
        return IM_OK;
    case CPM_SCLK_A_SRC_APLL:
        *parent_id_out = HAL_CPM_ID_CLK_APLL;
        return IM_OK;
    case CPM_SCLK_A_SRC_NONE:
        *parent_id_out = HAL_CPM_ID_CLK_NONE;
        return IM_OK;
    default:
        return IM_ERR_UNSUPPORTED;
    }
}

static error_code_t hal_cpm_parent_to_sclk_a_source(
    hal_cpm_id_t parent_id,
    cpm_sclk_a_source_t *source_out)
{
    IM_HAL_PARAM_CHECK(source_out != NULL);

    switch (parent_id) {
    case HAL_CPM_ID_CLK_NONE:
        *source_out = CPM_SCLK_A_SRC_NONE;
        return IM_OK;
    case HAL_CPM_ID_CLK_EXTAL:
        *source_out = CPM_SCLK_A_SRC_EXCLK;
        return IM_OK;
    case HAL_CPM_ID_CLK_APLL:
        *source_out = CPM_SCLK_A_SRC_APLL;
        return IM_OK;
    default:
        return IM_ERR_UNSUPPORTED;
    }
}

static error_code_t hal_cpm_main_source_to_parent(uint32_t source, hal_cpm_id_t *parent_id_out)
{
    IM_HAL_PARAM_CHECK(parent_id_out != NULL);

    switch (source) {
    case CPM_MAIN_SRC_SCLK_A:
        *parent_id_out = HAL_CPM_ID_CLK_SCLK_A;
        return IM_OK;
    case CPM_MAIN_SRC_MPLL:
        *parent_id_out = HAL_CPM_ID_CLK_MPLL;
        return IM_OK;
    case CPM_MAIN_SRC_NONE:
        *parent_id_out = HAL_CPM_ID_CLK_NONE;
        return IM_OK;
    default:
        return IM_ERR_UNSUPPORTED;
    }
}

static error_code_t hal_cpm_parent_to_main_source(
    hal_cpm_id_t parent_id,
    cpm_main_source_t *source_out)
{
    IM_HAL_PARAM_CHECK(source_out != NULL);

    switch (parent_id) {
    case HAL_CPM_ID_CLK_NONE:
        *source_out = CPM_MAIN_SRC_NONE;
        return IM_OK;
    case HAL_CPM_ID_CLK_SCLK_A:
        *source_out = CPM_MAIN_SRC_SCLK_A;
        return IM_OK;
    case HAL_CPM_ID_CLK_MPLL:
        *source_out = CPM_MAIN_SRC_MPLL;
        return IM_OK;
    default:
        return IM_ERR_UNSUPPORTED;
    }
}

static error_code_t hal_cpm_get_main_clock_parent(hal_cpm_id_t id, hal_cpm_id_t *parent_id_out)
{
    IM_HAL_PARAM_CHECK(parent_id_out != NULL);

    switch (id) {
    case HAL_CPM_ID_CLK_SCLK_A:
        return hal_cpm_sclk_a_source_to_parent(ll_cpm_get_sclk_a_source(),
                                               parent_id_out);
    case HAL_CPM_ID_CLK_CCLK:
    case HAL_CPM_ID_CLK_L2CLK:
        return hal_cpm_main_source_to_parent(ll_cpm_get_cpu_source(),
                                             parent_id_out);
    case HAL_CPM_ID_CLK_H1CLK:
        return hal_cpm_main_source_to_parent(ll_cpm_get_h1_source(),
                                             parent_id_out);
    case HAL_CPM_ID_CLK_H2CLK:
    case HAL_CPM_ID_CLK_PCLK:
        return hal_cpm_main_source_to_parent(ll_cpm_get_h2_p_source(),
                                             parent_id_out);
    case HAL_CPM_ID_CLK_HMCLK:
    case HAL_CPM_ID_CLK_PMCLK:
        return hal_cpm_main_source_to_parent(ll_cpm_get_hm_pm_source(),
                                             parent_id_out);
    case HAL_CPM_ID_CLK_CPU_V0:
        return hal_cpm_main_source_to_parent(ll_cpm_get_v0_source(),
                                             parent_id_out);
    default:
        return IM_ERR_UNSUPPORTED;
    }
}

static error_code_t hal_cpm_set_main_clock_parent(hal_cpm_id_t id,
                                                  hal_cpm_id_t parent_id)
{
    cpm_sclk_a_source_t sclk_a_source;
    cpm_main_source_t main_source;

    switch (id) {
    case HAL_CPM_ID_CLK_SCLK_A:
        if (hal_cpm_parent_to_sclk_a_source(parent_id, &sclk_a_source) != IM_OK) {
            return IM_ERR_UNSUPPORTED;
        }

        ll_cpm_set_sclk_a_source(sclk_a_source);
        return IM_OK;
    case HAL_CPM_ID_CLK_CCLK:
    case HAL_CPM_ID_CLK_L2CLK:
        if (hal_cpm_parent_to_main_source(parent_id, &main_source) != IM_OK) {
            return IM_ERR_UNSUPPORTED;
        }

        ll_cpm_set_cpu_source(main_source);
        break;
    case HAL_CPM_ID_CLK_H1CLK:
        if (hal_cpm_parent_to_main_source(parent_id, &main_source) != IM_OK) {
            return IM_ERR_UNSUPPORTED;
        }

        ll_cpm_set_h1_source(main_source);
        break;
    case HAL_CPM_ID_CLK_H2CLK:
    case HAL_CPM_ID_CLK_PCLK:
        if (hal_cpm_parent_to_main_source(parent_id, &main_source) != IM_OK) {
            return IM_ERR_UNSUPPORTED;
        }

        ll_cpm_set_h2_p_source(main_source);
        break;
    case HAL_CPM_ID_CLK_HMCLK:
    case HAL_CPM_ID_CLK_PMCLK:
        if (hal_cpm_parent_to_main_source(parent_id, &main_source) != IM_OK) {
            return IM_ERR_UNSUPPORTED;
        }

        ll_cpm_set_hm_pm_source(main_source);
        break;
    case HAL_CPM_ID_CLK_CPU_V0:
        if (hal_cpm_parent_to_main_source(parent_id, &main_source) != IM_OK) {
            return IM_ERR_UNSUPPORTED;
        }

        ll_cpm_set_v0_source(main_source);
        break;
    default:
        return IM_ERR_UNSUPPORTED;
    }

    return hal_cpm_apply_main_clock_update(id);
}

static error_code_t hal_cpm_get_main_clock_divider(hal_cpm_id_t id, uint32_t *divider_out)
{
    IM_HAL_PARAM_CHECK(divider_out != NULL);

    switch (id) {
    case HAL_CPM_ID_CLK_SCLK_A:
        *divider_out = 1U;
        return IM_OK;
    case HAL_CPM_ID_CLK_CCLK:
        *divider_out = ll_cpm_get_cclk_divider() + 1U;
        return IM_OK;
    case HAL_CPM_ID_CLK_L2CLK:
        *divider_out = ll_cpm_get_l2clk_divider() + 1U;
        return IM_OK;
    case HAL_CPM_ID_CLK_H1CLK:
        *divider_out = ll_cpm_get_h1clk_divider() + 1U;
        return IM_OK;
    case HAL_CPM_ID_CLK_H2CLK:
        *divider_out = ll_cpm_get_h2clk_divider() + 1U;
        return IM_OK;
    case HAL_CPM_ID_CLK_PCLK:
        *divider_out = ll_cpm_get_pclk_divider() + 1U;
        return IM_OK;
    case HAL_CPM_ID_CLK_HMCLK:
    case HAL_CPM_ID_CLK_PMCLK:
        *divider_out = ll_cpm_get_pmclk_divider() + 1U;
        return IM_OK;
    case HAL_CPM_ID_CLK_CPU_V0:
        *divider_out = ll_cpm_get_v0clk_divider() + 1U;
        return IM_OK;
    default:
        return IM_ERR_UNSUPPORTED;
    }
}

error_code_t hal_cpm_clk_get_divider(hal_cpm_id_t id,
                                     uint32_t *div_num_out,
                                     uint32_t *div_den_out)
{
    const hal_cpm_clk_t *clk;
    uint32_t divider;

    IM_HAL_PARAM_CHECK((div_num_out != NULL) && (div_den_out != NULL));
    clk = hal_cpm_clk_data_get(id);
    IM_HAL_PARAM_CHECK(clk != NULL);
    *div_num_out = 0U;
    *div_den_out = 0U;
    if (clk->type == HAL_CPM_CLK_TYPE_BASE) {
        if (id == HAL_CPM_ID_CLK_SCLK_A) {
            return IM_OK;
        }
        if (hal_cpm_get_main_clock_divider(id, &divider) == IM_OK) {
            *div_num_out = divider;
            *div_den_out = 1U;
        }
        return IM_OK;
    }
    if (clk->type == HAL_CPM_CLK_TYPE_CGU) {
        if (hal_cpm_cgu_get_divider(id, &divider) == IM_OK) {
            *div_num_out = divider;
            *div_den_out = 1U;
        }
        return IM_OK;
    }
    if (clk->type == HAL_CPM_CLK_TYPE_I2S_CGU) {
        return hal_cpm_i2s_cgu_get_divider(id, div_num_out, div_den_out);
    }
    return IM_OK;
}

error_code_t hal_cpm_clk_is_busy(hal_cpm_id_t id, bool *busy_out)
{
    const hal_cpm_clk_t *clk;

    IM_HAL_PARAM_CHECK(busy_out != NULL);
    clk = hal_cpm_clk_data_get(id);
    IM_HAL_PARAM_CHECK(clk != NULL);
    *busy_out = false;
    if (clk->type == HAL_CPM_CLK_TYPE_CGU) {
        return hal_cpm_cgu_is_busy(id, busy_out);
    }
    if (clk->type == HAL_CPM_CLK_TYPE_I2S_CGU) {
        return hal_cpm_i2s_cgu_is_busy(id, busy_out);
    }
    switch (id) {
    case HAL_CPM_ID_CLK_CCLK:
    case HAL_CPM_ID_CLK_L2CLK:
        *busy_out = ll_cpm_is_cdiv_busy();
        break;
    case HAL_CPM_ID_CLK_H1CLK:
        *busy_out = ll_cpm_is_h1div_busy();
        break;
    case HAL_CPM_ID_CLK_H2CLK:
    case HAL_CPM_ID_CLK_PCLK:
        *busy_out = ll_cpm_is_h2div_busy();
        break;
    case HAL_CPM_ID_CLK_HMCLK:
    case HAL_CPM_ID_CLK_PMCLK:
        *busy_out = ll_cpm_is_hmdiv_busy();
        break;
    case HAL_CPM_ID_CLK_CPU_V0:
        *busy_out = ll_cpm_is_v0div_busy();
        break;
    default:
        break;
    }
    return IM_OK;
}

static error_code_t hal_cpm_set_main_clock_divider(hal_cpm_id_t id,
                                                   uint32_t divider)
{
    IM_HAL_PARAM_CHECK(divider != 0U);
    IM_HAL_PARAM_CHECK(divider <= 16U);

    switch (id) {
    case HAL_CPM_ID_CLK_CCLK:
        ll_cpm_set_cclk_divider(divider - 1U);
        break;
    case HAL_CPM_ID_CLK_L2CLK:
        ll_cpm_set_l2clk_divider(divider - 1U);
        break;
    case HAL_CPM_ID_CLK_H1CLK:
        ll_cpm_set_h1clk_divider(divider - 1U);
        break;
    case HAL_CPM_ID_CLK_H2CLK:
        ll_cpm_set_h2clk_divider(divider - 1U);
        break;
    case HAL_CPM_ID_CLK_PCLK:
        ll_cpm_set_pclk_divider(divider - 1U);
        break;
    case HAL_CPM_ID_CLK_HMCLK:
    case HAL_CPM_ID_CLK_PMCLK:
        ll_cpm_set_pmclk_divider(divider - 1U);
        break;
    case HAL_CPM_ID_CLK_CPU_V0:
        ll_cpm_set_v0clk_divider(divider - 1U);
        break;
    default:
        return IM_ERR_UNSUPPORTED;
    }

    return hal_cpm_apply_main_clock_update(id);
}

uint32_t hal_cpm_calc_not_greater_divider(uint32_t parent_rate_hz,
                                          uint32_t rate_hz,
                                          uint32_t max_divider,
                                          uint32_t coefficient)
{
    uint64_t denominator;
    uint64_t divider;

    if ((rate_hz == 0U) || (coefficient == 0U)) {
        return 0U;
    }

    denominator = (uint64_t)rate_hz * (uint64_t)coefficient;
    divider = ((uint64_t)parent_rate_hz + denominator - 1U) / denominator;
    if (divider == 0U) {
        divider = 1U;
    }

    if (divider > (uint64_t)max_divider) {
        divider = (uint64_t)max_divider;
    }

    return (uint32_t)divider;
}

static error_code_t hal_cpm_get_main_clock_rate_hz(hal_cpm_id_t id,
                                                   uint32_t *rate_hz_out)
{
    hal_cpm_id_t parent_id;
    uint32_t parent_rate_hz;
    uint32_t divider;
    error_code_t ret;

    IM_HAL_PARAM_CHECK(rate_hz_out != NULL);

    ret = hal_cpm_get_main_clock_parent(id, &parent_id);
    if (ret == IM_ERR_NOT_READY) {
        *rate_hz_out = 0U;
        return IM_OK;
    }

    if (ret != IM_OK) {
        return ret;
    }

    if (parent_id == HAL_CPM_ID_CLK_NONE) {
        *rate_hz_out = 0U;
        return IM_OK;
    }

    ret = hal_cpm_clk_get_rate_hz(parent_id, &parent_rate_hz);
    if (ret != IM_OK) {
        return ret;
    }

    ret = hal_cpm_get_main_clock_divider(id, &divider);
    if (ret != IM_OK) {
        return ret;
    }

    *rate_hz_out = parent_rate_hz / divider;
    return IM_OK;
}

static error_code_t hal_cpm_set_main_clock_rate_hz(hal_cpm_id_t id,
                                                   uint32_t rate_hz)
{
    hal_cpm_id_t parent_id;
    uint32_t parent_rate_hz;
    uint32_t divider;
    error_code_t ret;

    IM_HAL_PARAM_CHECK(rate_hz != 0U);

    ret = hal_cpm_get_main_clock_parent(id, &parent_id);
    if (ret != IM_OK) {
        return ret;
    }

    ret = hal_cpm_clk_get_rate_hz(parent_id, &parent_rate_hz);
    if (ret != IM_OK) {
        return ret;
    }

    if (parent_rate_hz == 0U) {
        return IM_ERR_NOT_READY;
    }

    if (id == HAL_CPM_ID_CLK_SCLK_A) {
        return (parent_rate_hz == rate_hz) ? IM_OK : IM_ERR_UNSUPPORTED;
    }

    divider = hal_cpm_calc_not_greater_divider(parent_rate_hz,
                                               rate_hz,
                                               16U,
                                               1U);
    return hal_cpm_set_main_clock_divider(id, divider);
}

error_code_t hal_cpm_base_clock_enable(hal_cpm_id_t id)
{
    switch (id) {
    case HAL_CPM_ID_CLK_EXTAL:
    case HAL_CPM_ID_CLK_ROSC2:
    case HAL_CPM_ID_CLK_SCLK_A:
    case HAL_CPM_ID_CLK_CCLK:
    case HAL_CPM_ID_CLK_L2CLK:
    case HAL_CPM_ID_CLK_H1CLK:
    case HAL_CPM_ID_CLK_H2CLK:
    case HAL_CPM_ID_CLK_PCLK:
    case HAL_CPM_ID_CLK_HMCLK:
    case HAL_CPM_ID_CLK_PMCLK:
    case HAL_CPM_ID_CLK_CPU_V0:
    case HAL_CPM_ID_CLK_LPCLK:
    case HAL_CPM_ID_CLK_RTCLK:
        return IM_OK;
    default:
        return IM_ERR_UNSUPPORTED;
    }
}

error_code_t hal_cpm_base_clock_disable(hal_cpm_id_t id)
{
    (void)id;

    /*
     * Base clocks do not have one uniform hardware gate. Source muxes that
     * support no output are controlled through set_parent(CLK_NONE).
     */
    return IM_ERR_UNSUPPORTED;
}

error_code_t hal_cpm_base_clock_is_enabled(hal_cpm_id_t id,
                                           bool *is_enabled_out)
{
    uint32_t rate_hz;
    error_code_t ret;

    IM_HAL_PARAM_CHECK(is_enabled_out != NULL);

    switch (id) {
    case HAL_CPM_ID_CLK_EXTAL:
    case HAL_CPM_ID_CLK_ROSC2:
    case HAL_CPM_ID_CLK_LPCLK:
    case HAL_CPM_ID_CLK_RTCLK:
        *is_enabled_out = true;
        return IM_OK;
    case HAL_CPM_ID_CLK_SCLK_A:
    case HAL_CPM_ID_CLK_CCLK:
    case HAL_CPM_ID_CLK_L2CLK:
    case HAL_CPM_ID_CLK_H1CLK:
    case HAL_CPM_ID_CLK_H2CLK:
    case HAL_CPM_ID_CLK_PCLK:
    case HAL_CPM_ID_CLK_HMCLK:
    case HAL_CPM_ID_CLK_PMCLK:
    case HAL_CPM_ID_CLK_CPU_V0:
        ret = hal_cpm_clk_get_rate_hz(id, &rate_hz);
        if (ret != IM_OK) {
            return ret;
        }

        *is_enabled_out = (rate_hz != 0U);
        return IM_OK;
    default:
        return IM_ERR_UNSUPPORTED;
    }
}

error_code_t hal_cpm_base_clock_get_rate_hz(hal_cpm_id_t id,
                                            uint32_t *rate_hz_out)
{
    hal_cpm_id_t parent_id;
    uint32_t parent_rate_hz;
    error_code_t ret;

    IM_HAL_PARAM_CHECK(rate_hz_out != NULL);

    ret = hal_cpm_get_root_rate_hz(id, rate_hz_out);
    if (ret != IM_ERR_UNSUPPORTED) {
        return ret;
    }

    if (hal_cpm_is_lp_main_clock(id) && hal_cpm_lpclk_uses_rosc2()) {
        return hal_cpm_get_root_rate_hz(HAL_CPM_ID_CLK_ROSC2, rate_hz_out);
    }

    ret = hal_cpm_get_main_clock_rate_hz(id, rate_hz_out);
    if (ret != IM_ERR_UNSUPPORTED) {
        return ret;
    }

    switch (id) {
    case HAL_CPM_ID_CLK_LPCLK:
        ret = hal_cpm_clk_get_parent(id, &parent_id);
        if (ret != IM_OK) {
            return ret;
        }

        return hal_cpm_clk_get_rate_hz(parent_id, rate_hz_out);
    case HAL_CPM_ID_CLK_RTCLK:
        ret = hal_cpm_clk_get_parent(id, &parent_id);
        if (ret != IM_OK) {
            return ret;
        }

        ret = hal_cpm_clk_get_rate_hz(parent_id, &parent_rate_hz);
        if (ret != IM_OK) {
            return ret;
        }

        *rate_hz_out = parent_rate_hz / HAL_CPM_RTCLK_DIVIDER;
        return IM_OK;
    default:
        return IM_ERR_UNSUPPORTED;
    }
}

error_code_t hal_cpm_base_clock_set_rate_hz(hal_cpm_id_t id, uint32_t rate_hz)
{
    aon_rosc2_fsel_t fsel;
    uint32_t current_rate_hz;
    error_code_t ret;

    switch (id) {
    case HAL_CPM_ID_CLK_ROSC2:
        ret = hal_cpm_rosc2_rate_to_fsel(rate_hz, &fsel);
        if (ret != IM_OK) {
            return ret;
        }

        ll_aon_set_rosc2_fsel(fsel);
        return IM_OK;
    case HAL_CPM_ID_CLK_EXTAL:
        ret = hal_cpm_clk_get_rate_hz(id, &current_rate_hz);
        if (ret != IM_OK) {
            return ret;
        }

        return (current_rate_hz == rate_hz) ? IM_OK : IM_ERR_UNSUPPORTED;
    case HAL_CPM_ID_CLK_HMCLK:
    case HAL_CPM_ID_CLK_PMCLK:
    case HAL_CPM_ID_CLK_CPU_V0:
        if (!hal_cpm_lpclk_uses_rosc2()) {
            break;
        }

        ret = hal_cpm_base_clock_get_rate_hz(id, &current_rate_hz);
        if (ret != IM_OK) {
            return ret;
        }

        return (current_rate_hz == rate_hz) ? IM_OK : IM_ERR_UNSUPPORTED;
    case HAL_CPM_ID_CLK_LPCLK:
        ret = hal_cpm_base_clock_get_rate_hz(id, &current_rate_hz);
        if (ret != IM_OK) {
            return ret;
        }

        return (current_rate_hz == rate_hz) ? IM_OK : IM_ERR_UNSUPPORTED;
    default:
        break;
    }

    ret = hal_cpm_set_main_clock_rate_hz(id, rate_hz);
    if (ret != IM_ERR_UNSUPPORTED) {
        return ret;
    }

    return IM_ERR_UNSUPPORTED;
}

error_code_t hal_cpm_base_clock_get_parent(hal_cpm_id_t id,
                                           hal_cpm_id_t *parent_id_out)
{
    error_code_t ret;

    IM_HAL_PARAM_CHECK(parent_id_out != NULL);

    switch (id) {
    case HAL_CPM_ID_CLK_LPCLK:
        if (hal_cpm_lpclk_uses_rosc2()) {
            *parent_id_out = HAL_CPM_ID_CLK_ROSC2;
        } else {
            *parent_id_out = HAL_CPM_ID_CLK_CPU_V0;
        }

        return IM_OK;
    case HAL_CPM_ID_CLK_RTCLK:
        if (ll_aon_get_rtclk_source() == (uint32_t)AON_RTCLK_SRC_ROSC2_DIV512) {
            *parent_id_out = HAL_CPM_ID_CLK_ROSC2;
        } else {
            *parent_id_out = HAL_CPM_ID_CLK_EXTAL;
        }

        return IM_OK;
    default:
        break;
    }

    if (hal_cpm_is_lp_main_clock(id) && hal_cpm_lpclk_uses_rosc2()) {
        *parent_id_out = HAL_CPM_ID_CLK_LPCLK;
        return IM_OK;
    }

    ret = hal_cpm_get_main_clock_parent(id, parent_id_out);
    if (ret != IM_ERR_UNSUPPORTED) {
        return ret;
    }

    return IM_ERR_UNSUPPORTED;
}

error_code_t hal_cpm_base_clock_set_parent(hal_cpm_id_t id,
                                           hal_cpm_id_t parent_id)
{
    error_code_t ret;

    switch (id) {
    case HAL_CPM_ID_CLK_LPCLK:
        if (parent_id == HAL_CPM_ID_CLK_CPU_V0) {
            ll_aon_set_lpclk_source(AON_LPCLK_SRC_CPM);
            return IM_OK;
        }

        if (parent_id == HAL_CPM_ID_CLK_ROSC2) {
            ll_aon_set_lpclk_source(AON_LPCLK_SRC_ROSC2);
            return IM_OK;
        }

        return IM_ERR_UNSUPPORTED;
    case HAL_CPM_ID_CLK_RTCLK:
        if (parent_id == HAL_CPM_ID_CLK_ROSC2) {
            ll_aon_set_rtclk_source(AON_RTCLK_SRC_ROSC2_DIV512);
            return IM_OK;
        }

        if (parent_id == HAL_CPM_ID_CLK_EXTAL) {
            ll_aon_set_rtclk_source(AON_RTCLK_SRC_EXCLK_DIV512);
            return IM_OK;
        }

        return IM_ERR_UNSUPPORTED;
    default:
        break;
    }

    if (hal_cpm_is_lp_main_clock(id) && (parent_id == HAL_CPM_ID_CLK_LPCLK)) {
        ll_aon_set_lpclk_source(AON_LPCLK_SRC_ROSC2);
        return IM_OK;
    }

    ret = hal_cpm_set_main_clock_parent(id, parent_id);
    if (ret != IM_ERR_UNSUPPORTED) {
        if ((ret == IM_OK) && hal_cpm_is_lp_main_clock(id)) {
            ll_aon_set_lpclk_source(AON_LPCLK_SRC_CPM);
        }

        return ret;
    }

    return IM_ERR_UNSUPPORTED;
}

/* ==========================================================================
 * ROSC2 Calibration
 * ========================================================================== */

/* The table below maps TRIMS.TRIM_COUNT_NUM onto a ROSC2_TRIM field index and
 * is only valid for the 24 MHz nominal ROSC2 setting. */
#define HAL_CPM_ROSC2_TRIM_FSEL            AON_ROSC2_FSEL_24M
/* ROSC2 settling delay after the frequency select changes, in microseconds. */
#define HAL_CPM_ROSC2_TRIM_SETTLE_US       100U
/* Poll count, not a time unit. */
#define HAL_CPM_ROSC2_TRIM_POLL_TIMEOUT    100000U
/* TRIM_COUNT_EN is held low this long before it is raised, so that the low
 * level reaches the AON domain. RTCLKSEL = EXCLK/512 gives a 21.3 us period. */
#define HAL_CPM_ROSC2_TRIM_EN_LOW_US       200U
/* Delay after TRIM_COUNT_EN is raised. The manual folds this into the same
 * udelay(100): the enable write needs longer than one low-power clock period
 * (RTCLKSEL = EXCLK/512, 21.3 us) before TRIM_FINISH drops the stale state of
 * the previous window, and reading TRIM_COUNT_NUM before that returns the
 * just-cleared 0. */
#define HAL_CPM_ROSC2_TRIM_START_DELAY_US  100U

/* Lowest count at each trim index; both columns ascend, so index 0 is the
 * lowest ROSC2 frequency and the last entry the highest. The index is written
 * straight into the 6-bit ROSC2_TRIM field, so the table holds 64 entries. */
static const uint32_t s_hal_cpm_rosc2_trim_table[] = {
    16171U, 16346U, 16525U, 16707U, 16894U, 17085U, 17280U, 17480U,
    17684U, 17893U, 18108U, 18327U, 18552U, 18783U, 19019U, 19261U,
    19510U, 19765U, 20026U, 20295U, 20571U, 20855U, 21147U, 21447U,
    21755U, 22073U, 22400U, 22737U, 23084U, 23442U, 23811U, 24192U,
    24585U, 24992U, 25412U, 25846U, 26296U, 26761U, 27243U, 27743U,
    28262U, 28800U, 29359U, 29941U, 30545U, 31175U, 31832U, 32516U,
    33231U, 33978U, 34759U, 35576U, 36434U, 37333U, 38278U, 39273U,
    40320U, 41425U, 42592U, 43826U, 45134U, 46523U, 48000U, 49574U
};

/**
 * @brief Run one calibration measurement and return the settled count.
 *
 * This is the manual's flow (same as the vendor clk_cpccr.c):
 * clear the counter, raise TRIM_COUNT_EN, wait for TRIM_FINISH, read
 * TRIM_COUNT_NUM once. The manual's single udelay() is spelled out as two
 * delays:
 *
 *   - TRIM_COUNT_EN is held low for HAL_CPM_ROSC2_TRIM_EN_LOW_US so the AON
 *     domain really sees the low level before it is raised again;
 *   - the enable write then needs HAL_CPM_ROSC2_TRIM_START_DELAY_US before
 *     TRIM_FINISH reflects the new window. Polling TRIM_FINISH before that
 *     reads the stale state of the previous window and hands the just-cleared
 *     count of 0 to the trim table.
 *
 * TRIM_COUNT_EN is cleared again before returning, so a finished measurement
 * never leaves the AON trim logic enabled.
 *
 * @param count_out TRIM_COUNT_NUM once the counting window has completed.
 * @return IM_OK, or IM_ERR_TIMEOUT when TRIM_FINISH never came up.
 */
static error_code_t hal_cpm_rosc2_measure_count(uint32_t *count_out)
{
    uint32_t timeout;

    IM_HAL_PARAM_CHECK(count_out != NULL);

    ll_aon_clear_trim_count();
    sys_time_delay_us(HAL_CPM_ROSC2_TRIM_EN_LOW_US);

    ll_aon_enable_trim_count();
    sys_time_delay_us(HAL_CPM_ROSC2_TRIM_START_DELAY_US);

    timeout = HAL_CPM_ROSC2_TRIM_POLL_TIMEOUT;
    while (!ll_aon_is_trim_finished()) {
        if (timeout == 0U) {
            ll_aon_disable_trim_count();
            return IM_ERR_TIMEOUT;
        }

        timeout--;
    }

    /* TRIM_FINISH is up, so TRIM_COUNT_NUM is frozen. */
    *count_out = ll_aon_get_trim_count_number();

    /* TRIM_COUNT_EN is write-only: drop it so the AON trim logic does not stay
     * enabled past the window the caller asked for. */
    ll_aon_disable_trim_count();
    return IM_OK;
}

static uint32_t hal_cpm_rosc2_trim_from_count(uint32_t count)
{
    const uint32_t table_size = ARRAY_SIZE(s_hal_cpm_rosc2_trim_table);
    uint32_t index;

    for (index = 0U; index < table_size; index++) {
        if (count <= s_hal_cpm_rosc2_trim_table[index]) {
            return index;
        }
    }

    /* Saturated: the measured count sits above the tabulated range. Apply the
     * largest trim the field can hold rather than leaving the oscillator
     * uncalibrated. */
    return table_size - 1U;
}

error_code_t hal_cpm_rosc2_trim(void)
{
    uint32_t count;
    uint32_t trim;
    error_code_t ret;

    ll_aon_set_rosc2_fsel(HAL_CPM_ROSC2_TRIM_FSEL);
    sys_time_delay_us(HAL_CPM_ROSC2_TRIM_SETTLE_US);

    /* A single measurement is enough, and more rounds cannot help: writing
     * ROSC2_TRIM shifts the next count, so the table asks for a different
     * index once the previous answer is applied -- two rounds never agree and
     * the board ends up oscillating between two adjacent trims. Measure once
     * against the trim that is currently applied and keep the table answer. */
    ret = hal_cpm_rosc2_measure_count(&count);
    if (ret != IM_OK) {
        return ret;
    }

    trim = hal_cpm_rosc2_trim_from_count(count);
    ll_aon_set_rosc2_trim(trim);

    return IM_OK;
}
