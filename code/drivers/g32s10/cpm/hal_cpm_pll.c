#include "hal_cpm_internal.h"
#include "ll_cpm.h"
#include "base.h"

#define HAL_CPM_PLL_STABLE_TIMEOUT     100000U
#define HAL_CPM_PLL_FREF_MIN_HZ        1000000ULL
#define HAL_CPM_PLL_FREF_MAX_HZ        1200000000ULL
#define HAL_CPM_PLL_REFDIV_MIN_HZ      1000000ULL
#define HAL_CPM_PLL_REFDIV_MAX_HZ      63000000ULL
#define HAL_CPM_PLL_FVCO_MIN_HZ        1066000000ULL
#define HAL_CPM_PLL_FVCO_MAX_HZ        3200000000ULL
#define HAL_CPM_PLL_FOUT_MIN_HZ        16000000ULL
#define HAL_CPM_PLL_FOUT_MAX_HZ        3200000000ULL
#define HAL_CPM_PLL_M_MIN              16U
#define HAL_CPM_PLL_M_MAX              2500U
#define HAL_CPM_PLL_N_MIN              1U
#define HAL_CPM_PLL_N_MAX              63U
#define HAL_CPM_PLL_OD1_MIN            2U
#define HAL_CPM_PLL_OD1_MAX            7U
#define HAL_CPM_PLL_OD2_MIN            1U
#define HAL_CPM_PLL_OD2_MAX            1U
#define HAL_CPM_PLL_M_FIELD_MAX        (PLL_M_MASK >> PLL_M_SHIFT)

typedef struct {
    uint16_t m;
    uint8_t n;
    uint8_t od1;
    uint8_t od2;
} hal_cpm_pll_config_t;

static bool hal_cpm_pll_is_bypassed(hal_cpm_id_t id)
{
    switch (id) {
    case HAL_CPM_ID_CLK_APLL:
        return ll_cpm_is_apll_bypass_set();
    case HAL_CPM_ID_CLK_MPLL:
        return ll_cpm_is_mpll_bypass_set();
    default:
        return false;
    }
}

static error_code_t hal_cpm_get_pll_register(hal_cpm_id_t id,
                                             volatile uint32_t **pll_out)
{
    IM_HAL_PARAM_CHECK(pll_out != NULL);

    switch (id) {
    case HAL_CPM_ID_CLK_APLL:
        *pll_out = &CPM->cpapcr;
        return IM_OK;
    case HAL_CPM_ID_CLK_MPLL:
        *pll_out = &CPM->cpmpcr;
        return IM_OK;
    default:
        return IM_ERR_UNSUPPORTED;
    }
}

static error_code_t hal_cpm_pll_set_frac(hal_cpm_id_t id, uint32_t frac)
{
    switch (id) {
    case HAL_CPM_ID_CLK_APLL:
        ll_cpm_set_apll_frac(frac);
        return IM_OK;
    case HAL_CPM_ID_CLK_MPLL:
        ll_cpm_set_mpll_frac(frac);
        return IM_OK;
    default:
        return IM_ERR_UNSUPPORTED;
    }
}

static error_code_t hal_cpm_pll_wait_stable(volatile uint32_t *pll)
{
    uint32_t timeout = HAL_CPM_PLL_STABLE_TIMEOUT;

    IM_HAL_PARAM_CHECK(pll != NULL);

    while (timeout > 0U) {
        if (ll_cpm_pll_is_on(pll)) {
            return IM_OK;
        }

        timeout--;
    }

    return IM_ERR_TIMEOUT;
}

static bool hal_cpm_pll_refdiv_rate_is_valid(uint64_t parent_rate_hz,
                                             uint32_t n)
{
    return (parent_rate_hz >= (HAL_CPM_PLL_REFDIV_MIN_HZ * n)) &&
           (parent_rate_hz <= (HAL_CPM_PLL_REFDIV_MAX_HZ * n));
}

static error_code_t hal_cpm_pll_calc_config(uint32_t rate_hz,
                                            hal_cpm_pll_config_t *config_out)
{
    uint64_t parent_rate_hz = (uint64_t)EXTAL_CLOCK_HZ;
    uint64_t fvco_hz;
    uint64_t numerator;
    uint64_t m;
    uint32_t n;
    uint32_t od1;
    uint32_t od2;

    IM_HAL_PARAM_CHECK(config_out != NULL);

    if ((parent_rate_hz < HAL_CPM_PLL_FREF_MIN_HZ) ||
        (parent_rate_hz > HAL_CPM_PLL_FREF_MAX_HZ) ||
        ((uint64_t)rate_hz < HAL_CPM_PLL_FOUT_MIN_HZ) ||
        ((uint64_t)rate_hz > HAL_CPM_PLL_FOUT_MAX_HZ)) {
        return IM_ERR_UNSUPPORTED;
    }

    for (od2 = HAL_CPM_PLL_OD2_MIN; od2 <= HAL_CPM_PLL_OD2_MAX; od2++) {
        for (od1 = HAL_CPM_PLL_OD1_MIN; od1 <= HAL_CPM_PLL_OD1_MAX; od1++) {
            fvco_hz = (uint64_t)rate_hz * (uint64_t)od1 * (uint64_t)od2;
            if ((fvco_hz < HAL_CPM_PLL_FVCO_MIN_HZ) ||
                (fvco_hz > HAL_CPM_PLL_FVCO_MAX_HZ)) {
                continue;
            }

            for (n = HAL_CPM_PLL_N_MIN; n <= HAL_CPM_PLL_N_MAX; n++) {
                if (!hal_cpm_pll_refdiv_rate_is_valid(parent_rate_hz, n)) {
                    continue;
                }

                numerator = (uint64_t)rate_hz * (uint64_t)n *
                            (uint64_t)od1 * (uint64_t)od2;
                if ((numerator % parent_rate_hz) != 0U) {
                    continue;
                }

                m = numerator / parent_rate_hz;
                if ((m < HAL_CPM_PLL_M_MIN) ||
                    (m > HAL_CPM_PLL_M_MAX) ||
                    (m > HAL_CPM_PLL_M_FIELD_MAX)) {
                    continue;
                }

                config_out->m = (uint16_t)m;
                config_out->n = (uint8_t)n;
                config_out->od1 = (uint8_t)od1;
                config_out->od2 = (uint8_t)od2;
                return IM_OK;
            }
        }
    }

    return IM_ERR_UNSUPPORTED;
}

static error_code_t hal_cpm_pll_apply_config(hal_cpm_id_t id,
                                             const hal_cpm_pll_config_t *config)
{
    volatile uint32_t *pll;
    uint32_t pll_value;
    error_code_t ret;

    IM_HAL_PARAM_CHECK(config != NULL);

    ret = hal_cpm_get_pll_register(id, &pll);
    if (ret != IM_OK) {
        return ret;
    }

    ret = hal_cpm_pll_set_frac(id, 0U);
    if (ret != IM_OK) {
        return ret;
    }

    pll_value = ((uint32_t)config->m << PLL_M_SHIFT) |
                ((uint32_t)config->n << PLL_N_SHIFT) |
                ((uint32_t)config->od1 << PLL_OD1_SHIFT) |
                ((uint32_t)config->od2 << PLL_OD2_SHIFT) |
                ((uint32_t)1U << PLL_ENABLE_BIT);
    ll_cpm_pll_set_value(pll, pll_value);

    return hal_cpm_pll_wait_stable(pll);
}

static error_code_t hal_cpm_pll_get_base_rate_hz(hal_cpm_id_t id,
                                                 uint32_t *rate_hz_out)
{
    volatile uint32_t *pll;
    uint64_t rate_hz;
    uint64_t denominator;
    uint32_t m;
    uint32_t n;
    uint32_t od1;
    uint32_t od2;
    error_code_t ret;

    IM_HAL_PARAM_CHECK(rate_hz_out != NULL);

    ret = hal_cpm_get_pll_register(id, &pll);
    if (ret != IM_OK) {
        return ret;
    }

    if (hal_cpm_pll_is_bypassed(id)) {
        *rate_hz_out = (uint32_t)EXTAL_CLOCK_HZ;
        return IM_OK;
    }

    if (!ll_cpm_pll_is_enabled(pll) || !ll_cpm_pll_is_on(pll)) {
        *rate_hz_out = 0U;
        return IM_OK;
    }

    m = ll_cpm_pll_get_feedback_divider(pll);
    n = ll_cpm_pll_get_reference_divider(pll);
    od1 = ll_cpm_pll_get_output_divider1(pll);
    od2 = ll_cpm_pll_get_output_divider2(pll);

    if ((m == 0U) || (n == 0U) || (od1 == 0U) || (od2 == 0U)) {
        *rate_hz_out = 0U;
        return IM_OK;
    }

    denominator = (uint64_t)n * (uint64_t)od1 * (uint64_t)od2;
    rate_hz = ((uint64_t)EXTAL_CLOCK_HZ * (uint64_t)m) / denominator;
    *rate_hz_out = (uint32_t)rate_hz;
    return IM_OK;
}

error_code_t hal_cpm_pll_enable(hal_cpm_id_t id)
{
    volatile uint32_t *pll;
    error_code_t ret;

    if (id == HAL_CPM_ID_CLK_APLL_DIV8) {
        return hal_cpm_pll_enable(HAL_CPM_ID_CLK_APLL);
    }

    ret = hal_cpm_get_pll_register(id, &pll);
    if (ret != IM_OK) {
        return ret;
    }

    if (hal_cpm_pll_is_bypassed(id)) {
        return IM_OK;
    }

    if (ll_cpm_pll_is_enabled(pll) && ll_cpm_pll_is_on(pll)) {
        return IM_OK;
    }

    ll_cpm_pll_set_enable(pll);
    return hal_cpm_pll_wait_stable(pll);
}

/*
 * APLL/MPLL are shared parent clocks for main, CGU, and I2S clock paths.
 * Disabling a PLL safely requires first moving every active child clock to a
 * valid parent and then coordinating with boot/SPL-owned consumers. The HAL
 * does not own that global policy, so PLL disable is intentionally unsupported.
 */
error_code_t hal_cpm_pll_disable(hal_cpm_id_t id)
{
    (void)id;

    return IM_ERR_UNSUPPORTED;
}

error_code_t hal_cpm_pll_get_rate_hz(hal_cpm_id_t id, uint32_t *rate_hz_out)
{
    uint32_t parent_rate_hz;
    error_code_t ret;

    IM_HAL_PARAM_CHECK(rate_hz_out != NULL);

    *rate_hz_out = 0U;

    switch (id) {
    case HAL_CPM_ID_CLK_APLL:
    case HAL_CPM_ID_CLK_MPLL:
        return hal_cpm_pll_get_base_rate_hz(id, rate_hz_out);
    case HAL_CPM_ID_CLK_APLL_DIV8:
        ret = hal_cpm_pll_get_base_rate_hz(HAL_CPM_ID_CLK_APLL,
                                           &parent_rate_hz);
        if (ret != IM_OK) {
            return ret;
        }

        if (parent_rate_hz == 0U) {
            *rate_hz_out = 0U;
            return IM_OK;
        }

        *rate_hz_out = parent_rate_hz / 8U;
        return IM_OK;
    default:
        return IM_ERR_UNSUPPORTED;
    }
}

error_code_t hal_cpm_pll_set_rate_hz(hal_cpm_id_t id, uint32_t rate_hz)
{
    hal_cpm_pll_config_t config;
    uint32_t current_rate_hz;
    error_code_t ret;

    IM_HAL_PARAM_CHECK(rate_hz != 0U);

    if (id == HAL_CPM_ID_CLK_APLL_DIV8) {
        return IM_ERR_UNSUPPORTED;
    }

    ret = hal_cpm_pll_get_rate_hz(id, &current_rate_hz);
    if (ret != IM_OK) {
        return ret;
    }

    if (current_rate_hz == rate_hz) {
        return IM_OK;
    }

    ret = hal_cpm_pll_calc_config(rate_hz, &config);
    if (ret != IM_OK) {
        return ret;
    }

    return hal_cpm_pll_apply_config(id, &config);
}

error_code_t hal_cpm_pll_is_enabled(hal_cpm_id_t id, bool *is_enabled_out)
{
    volatile uint32_t *pll;
    error_code_t ret;

    IM_HAL_PARAM_CHECK(is_enabled_out != NULL);

    if (id == HAL_CPM_ID_CLK_APLL_DIV8) {
        return hal_cpm_pll_is_enabled(HAL_CPM_ID_CLK_APLL, is_enabled_out);
    }

    ret = hal_cpm_get_pll_register(id, &pll);
    if (ret != IM_OK) {
        return ret;
    }

    *is_enabled_out = hal_cpm_pll_is_bypassed(id) ||
                      (ll_cpm_pll_is_enabled(pll) && ll_cpm_pll_is_on(pll));
    return IM_OK;
}

error_code_t hal_cpm_pll_get_parent(hal_cpm_id_t id,
                                    hal_cpm_id_t *parent_id_out)
{
    IM_HAL_PARAM_CHECK(parent_id_out != NULL);

    switch (id) {
    case HAL_CPM_ID_CLK_APLL:
    case HAL_CPM_ID_CLK_MPLL:
        *parent_id_out = HAL_CPM_ID_CLK_EXTAL;
        return IM_OK;
    case HAL_CPM_ID_CLK_APLL_DIV8:
        *parent_id_out = HAL_CPM_ID_CLK_APLL;
        return IM_OK;
    default:
        return IM_ERR_UNSUPPORTED;
    }
}

error_code_t hal_cpm_pll_set_parent(hal_cpm_id_t id, hal_cpm_id_t parent_id)
{
    (void)id;
    (void)parent_id;

    return IM_ERR_UNSUPPORTED;
}
