#include "hal_cpm_internal.h"
#include "ll_cpm.h"

#include <stddef.h>

typedef enum {
    HAL_CPM_CGU_PARENT_NORMAL = 0,
    HAL_CPM_CGU_PARENT_MSC,
    HAL_CPM_CGU_PARENT_EXTAL,
} hal_cpm_cgu_parent_type_t;

typedef enum {
    HAL_CPM_CGU_EXCLK_NONE = 0,
    HAL_CPM_CGU_EXCLK_UART,
    HAL_CPM_CGU_EXCLK_MSC,
    HAL_CPM_CGU_EXCLK_CAN0,
    HAL_CPM_CGU_EXCLK_CAN1,
    HAL_CPM_CGU_EXCLK_SADC0,
    HAL_CPM_CGU_EXCLK_SADC1,
} hal_cpm_cgu_exclk_type_t;

typedef enum {
    HAL_CPM_CGU_DOMAIN_HP = 0,
    HAL_CPM_CGU_DOMAIN_LP,
} hal_cpm_cgu_domain_t;

typedef struct {
    uint16_t cdr_offset;
    uint8_t cdr_bits;
    uint8_t coefficient;
    hal_cpm_cgu_parent_type_t parent_type;
    hal_cpm_cgu_exclk_type_t exclk_type;
    hal_cpm_cgu_domain_t domain;
} hal_cpm_cgu_data_t;

#define HAL_CPM_CGU_DATA(_id, _reg, _bits, _coefficient, _parent, _exclk, _domain) \
    [(uint32_t)(_id) - (uint32_t)HAL_CPM_ID_CLK_CGU_BEGIN] = {                \
        .cdr_offset = (uint16_t)offsetof(cpm_regs_t, _reg),                   \
        .cdr_bits = (_bits),                                                  \
        .coefficient = (_coefficient),                                        \
        .parent_type = (_parent),                                             \
        .exclk_type = (_exclk),                                               \
        .domain = (_domain),                                                  \
    }

static const hal_cpm_cgu_data_t s_hal_cpm_cgu_data[] = {
    HAL_CPM_CGU_DATA(HAL_CPM_ID_CLK_CGU_PSRAM, psramcdr, 4U, 1U,
                     HAL_CPM_CGU_PARENT_NORMAL, HAL_CPM_CGU_EXCLK_NONE,
                     HAL_CPM_CGU_DOMAIN_HP),
    HAL_CPM_CGU_DATA(HAL_CPM_ID_CLK_CGU_RSA, rsacdr, 4U, 1U,
                     HAL_CPM_CGU_PARENT_NORMAL, HAL_CPM_CGU_EXCLK_NONE,
                     HAL_CPM_CGU_DOMAIN_HP),
    HAL_CPM_CGU_DATA(HAL_CPM_ID_CLK_CGU_UART, uartcdr, 8U, 1U,
                     HAL_CPM_CGU_PARENT_EXTAL, HAL_CPM_CGU_EXCLK_UART,
                     HAL_CPM_CGU_DOMAIN_HP),
    HAL_CPM_CGU_DATA(HAL_CPM_ID_CLK_CGU_LP_UART, uartcdr, 8U, 1U,
                     HAL_CPM_CGU_PARENT_EXTAL, HAL_CPM_CGU_EXCLK_UART,
                     HAL_CPM_CGU_DOMAIN_LP),
    HAL_CPM_CGU_DATA(HAL_CPM_ID_CLK_CGU_MAC, maccdr, 8U, 1U,
                     HAL_CPM_CGU_PARENT_NORMAL, HAL_CPM_CGU_EXCLK_NONE,
                     HAL_CPM_CGU_DOMAIN_HP),
    HAL_CPM_CGU_DATA(HAL_CPM_ID_CLK_CGU_MAC_PTP, mac_ptpcdr, 8U, 1U,
                     HAL_CPM_CGU_PARENT_NORMAL, HAL_CPM_CGU_EXCLK_NONE,
                     HAL_CPM_CGU_DOMAIN_HP),
    HAL_CPM_CGU_DATA(HAL_CPM_ID_CLK_CGU_SFC, sfccdr, 8U, 1U,
                     HAL_CPM_CGU_PARENT_NORMAL, HAL_CPM_CGU_EXCLK_NONE,
                     HAL_CPM_CGU_DOMAIN_HP),
    HAL_CPM_CGU_DATA(HAL_CPM_ID_CLK_CGU_PWM, pwmcdr, 8U, 1U,
                     HAL_CPM_CGU_PARENT_NORMAL, HAL_CPM_CGU_EXCLK_NONE,
                     HAL_CPM_CGU_DOMAIN_HP),
    HAL_CPM_CGU_DATA(HAL_CPM_ID_CLK_CGU_PWMA, pwmacdr, 8U, 1U,
                     HAL_CPM_CGU_PARENT_NORMAL, HAL_CPM_CGU_EXCLK_NONE,
                     HAL_CPM_CGU_DOMAIN_HP),
    HAL_CPM_CGU_DATA(HAL_CPM_ID_CLK_CGU_SSI0, ssi0cdr, 8U, 1U,
                     HAL_CPM_CGU_PARENT_NORMAL, HAL_CPM_CGU_EXCLK_NONE,
                     HAL_CPM_CGU_DOMAIN_LP),
    HAL_CPM_CGU_DATA(HAL_CPM_ID_CLK_CGU_SSI1, ssi1cdr, 8U, 1U,
                     HAL_CPM_CGU_PARENT_NORMAL, HAL_CPM_CGU_EXCLK_NONE,
                     HAL_CPM_CGU_DOMAIN_HP),
    HAL_CPM_CGU_DATA(HAL_CPM_ID_CLK_CGU_SSI_SLV0, ssi_slv0cdr, 8U, 1U,
                     HAL_CPM_CGU_PARENT_NORMAL, HAL_CPM_CGU_EXCLK_NONE,
                     HAL_CPM_CGU_DOMAIN_LP),
    HAL_CPM_CGU_DATA(HAL_CPM_ID_CLK_CGU_SSI_SLV1, ssi_slv1cdr, 8U, 1U,
                     HAL_CPM_CGU_PARENT_NORMAL, HAL_CPM_CGU_EXCLK_NONE,
                     HAL_CPM_CGU_DOMAIN_HP),
    HAL_CPM_CGU_DATA(HAL_CPM_ID_CLK_CGU_LCD, lpcdr, 8U, 1U,
                     HAL_CPM_CGU_PARENT_NORMAL, HAL_CPM_CGU_EXCLK_NONE,
                     HAL_CPM_CGU_DOMAIN_HP),
    HAL_CPM_CGU_DATA(HAL_CPM_ID_CLK_CGU_MSC0, msc0cdr, 8U, 4U,
                     HAL_CPM_CGU_PARENT_MSC, HAL_CPM_CGU_EXCLK_MSC,
                     HAL_CPM_CGU_DOMAIN_HP),
    HAL_CPM_CGU_DATA(HAL_CPM_ID_CLK_CGU_MSC1, msc1cdr, 8U, 4U,
                     HAL_CPM_CGU_PARENT_MSC, HAL_CPM_CGU_EXCLK_MSC,
                     HAL_CPM_CGU_DOMAIN_HP),
    HAL_CPM_CGU_DATA(HAL_CPM_ID_CLK_CGU_TPC, tpccdr, 4U, 1U,
                     HAL_CPM_CGU_PARENT_NORMAL, HAL_CPM_CGU_EXCLK_NONE,
                     HAL_CPM_CGU_DOMAIN_HP),
    HAL_CPM_CGU_DATA(HAL_CPM_ID_CLK_CGU_CIM0, cim0cdr, 8U, 1U,
                     HAL_CPM_CGU_PARENT_NORMAL, HAL_CPM_CGU_EXCLK_NONE,
                     HAL_CPM_CGU_DOMAIN_HP),
    HAL_CPM_CGU_DATA(HAL_CPM_ID_CLK_CGU_CIM1, cim1cdr, 8U, 1U,
                     HAL_CPM_CGU_PARENT_NORMAL, HAL_CPM_CGU_EXCLK_NONE,
                     HAL_CPM_CGU_DOMAIN_HP),
    HAL_CPM_CGU_DATA(HAL_CPM_ID_CLK_CGU_CAN0, can0cdr, 8U, 1U,
                     HAL_CPM_CGU_PARENT_EXTAL, HAL_CPM_CGU_EXCLK_CAN0,
                     HAL_CPM_CGU_DOMAIN_HP),
    HAL_CPM_CGU_DATA(HAL_CPM_ID_CLK_CGU_CAN1, can1cdr, 8U, 1U,
                     HAL_CPM_CGU_PARENT_EXTAL, HAL_CPM_CGU_EXCLK_CAN1,
                     HAL_CPM_CGU_DOMAIN_HP),
    HAL_CPM_CGU_DATA(HAL_CPM_ID_CLK_CGU_SADC0, sadc0cdr, 8U, 1U,
                     HAL_CPM_CGU_PARENT_EXTAL, HAL_CPM_CGU_EXCLK_SADC0,
                     HAL_CPM_CGU_DOMAIN_HP),
    HAL_CPM_CGU_DATA(HAL_CPM_ID_CLK_CGU_SADC1, sadc1cdr, 8U, 1U,
                     HAL_CPM_CGU_PARENT_EXTAL, HAL_CPM_CGU_EXCLK_SADC1,
                     HAL_CPM_CGU_DOMAIN_HP),
    HAL_CPM_CGU_DATA(HAL_CPM_ID_CLK_CGU_JPEG, jpegcdr, 4U, 1U,
                     HAL_CPM_CGU_PARENT_NORMAL, HAL_CPM_CGU_EXCLK_NONE,
                     HAL_CPM_CGU_DOMAIN_HP),
    HAL_CPM_CGU_DATA(HAL_CPM_ID_CLK_CGU_MSCALER, mscalercdr, 4U, 1U,
                     HAL_CPM_CGU_PARENT_NORMAL, HAL_CPM_CGU_EXCLK_NONE,
                     HAL_CPM_CGU_DOMAIN_HP),
    HAL_CPM_CGU_DATA(HAL_CPM_ID_CLK_CGU_ISPM, ispmcdr, 4U, 1U,
                     HAL_CPM_CGU_PARENT_NORMAL, HAL_CPM_CGU_EXCLK_NONE,
                     HAL_CPM_CGU_DOMAIN_HP),
};

static const hal_cpm_cgu_data_t *hal_cpm_get_cgu_data(hal_cpm_id_t id)
{
    uint32_t index;
    const hal_cpm_cgu_data_t *data;

    if (((uint32_t)id < (uint32_t)HAL_CPM_ID_CLK_CGU_BEGIN) ||
        ((uint32_t)id >= (uint32_t)HAL_CPM_ID_CLK_CGU_END)) {
        return NULL;
    }

    index = (uint32_t)id - (uint32_t)HAL_CPM_ID_CLK_CGU_BEGIN;
    if (index >= (sizeof(s_hal_cpm_cgu_data) / sizeof(s_hal_cpm_cgu_data[0]))) {
        return NULL;
    }

    data = &s_hal_cpm_cgu_data[index];
    if (data->cdr_bits == 0U) {
        return NULL;
    }

    return data;
}

static volatile uint32_t *hal_cpm_cgu_get_cdr(const hal_cpm_cgu_data_t *data)
{
    uintptr_t base = (uintptr_t)CPM;

    return (volatile uint32_t *)(base + (uintptr_t)data->cdr_offset);
}

static uint32_t hal_cpm_cgu_get_divider_mask(const hal_cpm_cgu_data_t *data)
{
    return ((uint32_t)1U << data->cdr_bits) - 1U;
}

error_code_t hal_cpm_cgu_get_divider(hal_cpm_id_t id, uint32_t *divider_out)
{
    const hal_cpm_cgu_data_t *data;
    volatile uint32_t *cdr;

    IM_HAL_PARAM_CHECK(divider_out != NULL);
    data = hal_cpm_get_cgu_data(id);
    IM_HAL_PARAM_CHECK(data != NULL);
    cdr = hal_cpm_cgu_get_cdr(data);
    *divider_out = (ll_cpm_cdr_get_divider(cdr, hal_cpm_cgu_get_divider_mask(data)) + 1U) *
                   (uint32_t)data->coefficient;
    return IM_OK;
}

error_code_t hal_cpm_cgu_is_busy(hal_cpm_id_t id, bool *busy_out)
{
    const hal_cpm_cgu_data_t *data;

    IM_HAL_PARAM_CHECK(busy_out != NULL);
    data = hal_cpm_get_cgu_data(id);
    IM_HAL_PARAM_CHECK(data != NULL);
    *busy_out = ll_cpm_cdr_is_busy(hal_cpm_cgu_get_cdr(data));
    return IM_OK;
}

static bool hal_cpm_cgu_uses_lpclk(void)
{
    return ll_aon_get_lpclk_source() == (uint32_t)AON_LPCLK_SRC_ROSC2;
}

static bool hal_cpm_cgu_data_is_lp(const hal_cpm_cgu_data_t *data)
{
    return data->domain == HAL_CPM_CGU_DOMAIN_LP;
}

static error_code_t hal_cpm_cgu_source_to_parent(hal_cpm_cgu_parent_type_t parent_type,
                                                 uint32_t source,
                                                 hal_cpm_id_t *parent_id_out)
{
    IM_HAL_PARAM_CHECK(parent_id_out != NULL);

    switch (source) {
    case CPM_MODULE_SRC_SCLK_A:
        *parent_id_out = HAL_CPM_ID_CLK_SCLK_A;
        return IM_OK;
    case CPM_MODULE_SRC_MPLL:
        *parent_id_out = HAL_CPM_ID_CLK_MPLL;
        return IM_OK;
    case CPM_MODULE_SRC_EXTAL_OR_APLL_DIV8:
        if (parent_type == HAL_CPM_CGU_PARENT_MSC) {
            *parent_id_out = HAL_CPM_ID_CLK_APLL_DIV8;
            return IM_OK;
        }

        if (parent_type == HAL_CPM_CGU_PARENT_EXTAL) {
            *parent_id_out = HAL_CPM_ID_CLK_EXTAL;
            return IM_OK;
        }

        return IM_ERR_UNSUPPORTED;
    case CPM_MODULE_SRC_EXTAL:
        if (parent_type == HAL_CPM_CGU_PARENT_MSC) {
            *parent_id_out = HAL_CPM_ID_CLK_EXTAL;
            return IM_OK;
        }

        return IM_ERR_UNSUPPORTED;
    default:
        return IM_ERR_UNSUPPORTED;
    }
}

static error_code_t hal_cpm_cgu_parent_to_source(hal_cpm_cgu_parent_type_t parent_type,
                                                 hal_cpm_id_t parent_id,
                                                 cpm_module_source_t *source_out)
{
    IM_HAL_PARAM_CHECK(source_out != NULL);

    switch (parent_id) {
    case HAL_CPM_ID_CLK_SCLK_A:
        *source_out = CPM_MODULE_SRC_SCLK_A;
        return IM_OK;
    case HAL_CPM_ID_CLK_MPLL:
        *source_out = CPM_MODULE_SRC_MPLL;
        return IM_OK;
    case HAL_CPM_ID_CLK_APLL_DIV8:
        if (parent_type == HAL_CPM_CGU_PARENT_MSC) {
            *source_out = CPM_MODULE_SRC_EXTAL_OR_APLL_DIV8;
            return IM_OK;
        }

        return IM_ERR_UNSUPPORTED;
    case HAL_CPM_ID_CLK_EXTAL:
        if (parent_type == HAL_CPM_CGU_PARENT_MSC) {
            *source_out = CPM_MODULE_SRC_EXTAL;
            return IM_OK;
        }

        if (parent_type == HAL_CPM_CGU_PARENT_EXTAL) {
            *source_out = CPM_MODULE_SRC_EXTAL_OR_APLL_DIV8;
            return IM_OK;
        }

        return IM_ERR_UNSUPPORTED;
    default:
        return IM_ERR_UNSUPPORTED;
    }
}

static void hal_cpm_cgu_set_exclk_enabled(const hal_cpm_cgu_data_t *data, bool enabled)
{
    switch (data->exclk_type) {
    case HAL_CPM_CGU_EXCLK_UART:
        if (enabled) {
            ll_cpm_enable_uart_exclk();
        } else {
            ll_cpm_disable_uart_exclk();
        }

        break;
    case HAL_CPM_CGU_EXCLK_MSC:
        if (enabled) {
            ll_cpm_enable_msc_exclk();
        }

        break;
    case HAL_CPM_CGU_EXCLK_CAN0:
        if (enabled) {
            ll_cpm_enable_can0_exclk();
        } else {
            ll_cpm_disable_can0_exclk();
        }

        break;
    case HAL_CPM_CGU_EXCLK_CAN1:
        if (enabled) {
            ll_cpm_enable_can1_exclk();
        } else {
            ll_cpm_disable_can1_exclk();
        }

        break;
    case HAL_CPM_CGU_EXCLK_SADC0:
        if (enabled) {
            ll_cpm_enable_sadc0_exclk();
        } else {
            ll_cpm_disable_sadc0_exclk();
        }

        break;
    case HAL_CPM_CGU_EXCLK_SADC1:
        if (enabled) {
            ll_cpm_enable_sadc1_exclk();
        } else {
            ll_cpm_disable_sadc1_exclk();
        }

        break;
    default:
        break;
    }
}

static bool hal_cpm_cgu_is_exclk_enabled(const hal_cpm_cgu_data_t *data)
{
    switch (data->exclk_type) {
    case HAL_CPM_CGU_EXCLK_UART:
        return ll_cpm_is_uart_exclk_enabled();
    case HAL_CPM_CGU_EXCLK_MSC:
        return ll_cpm_is_msc_exclk_enabled();
    case HAL_CPM_CGU_EXCLK_CAN0:
        return ll_cpm_is_can0_exclk_enabled();
    case HAL_CPM_CGU_EXCLK_CAN1:
        return ll_cpm_is_can1_exclk_enabled();
    case HAL_CPM_CGU_EXCLK_SADC0:
        return ll_cpm_is_sadc0_exclk_enabled();
    case HAL_CPM_CGU_EXCLK_SADC1:
        return ll_cpm_is_sadc1_exclk_enabled();
    default:
        return true;
    }
}

error_code_t hal_cpm_cgu_get_parent(hal_cpm_id_t id, hal_cpm_id_t *parent_id_out)
{
    const hal_cpm_cgu_data_t *data;
    volatile uint32_t *cdr;

    IM_HAL_PARAM_CHECK(parent_id_out != NULL);

    data = hal_cpm_get_cgu_data(id);
    IM_HAL_PARAM_CHECK(data != NULL);

    if (hal_cpm_cgu_data_is_lp(data) && hal_cpm_cgu_uses_lpclk()) {
        *parent_id_out = HAL_CPM_ID_CLK_LPCLK;
        return IM_OK;
    }

    cdr = hal_cpm_cgu_get_cdr(data);
    return hal_cpm_cgu_source_to_parent(data->parent_type, ll_cpm_cdr_get_source(cdr),
                                        parent_id_out);
}

error_code_t hal_cpm_cgu_set_parent(hal_cpm_id_t id, hal_cpm_id_t parent_id)
{
    const hal_cpm_cgu_data_t *data;
    volatile uint32_t *cdr;
    cpm_module_source_t source;
    error_code_t ret;

    data = hal_cpm_get_cgu_data(id);
    IM_HAL_PARAM_CHECK(data != NULL);

    /*
     * LP UART/SPI0(SSI0)/SPI_SLV0(SSI_SLV0) share AON LPCLKSEL. Selecting LPCLK for one LP CGU
     * also moves the other LP-domain CGU clocks to the LPCLK path.
     */
    if (hal_cpm_cgu_data_is_lp(data) && (parent_id == HAL_CPM_ID_CLK_LPCLK)) {
        if (ll_aon_is_first_start()) {
            ll_aon_set_lpclk_source(AON_LPCLK_SRC_ROSC2);
        }
        return IM_OK;
    }

    ret = hal_cpm_cgu_parent_to_source(data->parent_type, parent_id, &source);
    if (ret != IM_OK) {
        return ret;
    }

    cdr = hal_cpm_cgu_get_cdr(data);
    /* A no-op CE update may disturb other users of the same physical clock. */
    if (!hal_cpm_cgu_data_is_lp(data) || !hal_cpm_cgu_uses_lpclk()) {
        if ((ll_cpm_cdr_get_source(cdr) == (uint32_t)source) &&
            ((parent_id != HAL_CPM_ID_CLK_EXTAL) ||
             hal_cpm_cgu_is_exclk_enabled(data))) {
            return IM_OK;
        }
    }

    hal_cpm_cgu_set_exclk_enabled(data, parent_id == HAL_CPM_ID_CLK_EXTAL);
    ll_cpm_cdr_set_source(cdr, source);
    ret = hal_cpm_apply_cdr_update(cdr);

    if ((ret == IM_OK) && hal_cpm_cgu_data_is_lp(data) &&
        ll_aon_is_first_start()) {
        ll_aon_set_lpclk_source(AON_LPCLK_SRC_CPM);
    }

    return ret;
}

error_code_t hal_cpm_cgu_get_rate_hz(hal_cpm_id_t id, uint32_t *rate_hz_out)
{
    const hal_cpm_cgu_data_t *data;
    volatile uint32_t *cdr;
    uint32_t divider_mask;
    uint32_t divider;
    uint32_t parent_rate_hz;
    hal_cpm_id_t parent_id;
    error_code_t ret;

    IM_HAL_PARAM_CHECK(rate_hz_out != NULL);

    data = hal_cpm_get_cgu_data(id);
    IM_HAL_PARAM_CHECK(data != NULL);

    if (hal_cpm_cgu_data_is_lp(data) && hal_cpm_cgu_uses_lpclk()) {
        return hal_cpm_clk_get_rate_hz(HAL_CPM_ID_CLK_LPCLK, rate_hz_out);
    }

    cdr = hal_cpm_cgu_get_cdr(data);
    divider_mask = hal_cpm_cgu_get_divider_mask(data);
    ret = hal_cpm_cgu_source_to_parent(data->parent_type, ll_cpm_cdr_get_source(cdr),
                                       &parent_id);
    if (ret != IM_OK) {
        return ret;
    }

    ret = hal_cpm_clk_get_rate_hz(parent_id, &parent_rate_hz);
    if (ret != IM_OK) {
        return ret;
    }

    divider = (ll_cpm_cdr_get_divider(cdr, divider_mask) + 1U) * (uint32_t)data->coefficient;
    *rate_hz_out = parent_rate_hz / divider;
    return IM_OK;
}

error_code_t hal_cpm_cgu_set_rate_hz(hal_cpm_id_t id, uint32_t rate_hz)
{
    const hal_cpm_cgu_data_t *data;
    volatile uint32_t *cdr;
    uint32_t divider_mask;
    uint32_t parent_rate_hz;
    uint32_t divider;
    hal_cpm_id_t parent_id;
    error_code_t ret;

    IM_HAL_PARAM_CHECK(rate_hz != 0U);

    data = hal_cpm_get_cgu_data(id);
    IM_HAL_PARAM_CHECK(data != NULL);

    if (hal_cpm_cgu_data_is_lp(data) && hal_cpm_cgu_uses_lpclk()) {
        ret = hal_cpm_clk_get_rate_hz(HAL_CPM_ID_CLK_LPCLK, &parent_rate_hz);
        if (ret != IM_OK) {
            return ret;
        }

        return (parent_rate_hz == rate_hz) ? IM_OK : IM_ERR_UNSUPPORTED;
    }

    cdr = hal_cpm_cgu_get_cdr(data);
    divider_mask = hal_cpm_cgu_get_divider_mask(data);
    ret = hal_cpm_cgu_source_to_parent(data->parent_type, ll_cpm_cdr_get_source(cdr),
                                       &parent_id);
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

    divider = hal_cpm_calc_not_greater_divider(parent_rate_hz, rate_hz, divider_mask + 1U,
                                               (uint32_t)data->coefficient);
    /* Skip the CE pulse when the hardware divider already produces this rate. */
    if (ll_cpm_cdr_get_divider(cdr, divider_mask) == (divider - 1U)) {
        return IM_OK;
    }

    ll_cpm_cdr_set_divider(cdr, divider_mask, divider - 1U);
    return hal_cpm_apply_cdr_update(cdr);
}

static error_code_t hal_cpm_cgu_set_enabled(hal_cpm_id_t id, bool enabled)
{
    const hal_cpm_cgu_data_t *data;
    volatile uint32_t *cdr;

    data = hal_cpm_get_cgu_data(id);
    IM_HAL_PARAM_CHECK(data != NULL);

    if (hal_cpm_cgu_data_is_lp(data) && hal_cpm_cgu_uses_lpclk()) {
        return IM_OK;
    }

    cdr = hal_cpm_cgu_get_cdr(data);
    if (enabled) {
        ll_cpm_cdr_clear_stop(cdr);
    } else {
        ll_cpm_cdr_set_stop(cdr);
    }

    return hal_cpm_apply_cdr_update(cdr);
}

error_code_t hal_cpm_cgu_enable(hal_cpm_id_t id)
{
    return hal_cpm_cgu_set_enabled(id, true);
}

error_code_t hal_cpm_cgu_disable(hal_cpm_id_t id)
{
    return hal_cpm_cgu_set_enabled(id, false);
}

error_code_t hal_cpm_cgu_is_enabled(hal_cpm_id_t id, bool *is_enabled_out)
{
    const hal_cpm_cgu_data_t *data;
    volatile uint32_t *cdr;

    IM_HAL_PARAM_CHECK(is_enabled_out != NULL);

    data = hal_cpm_get_cgu_data(id);
    IM_HAL_PARAM_CHECK(data != NULL);

    if (hal_cpm_cgu_data_is_lp(data) && hal_cpm_cgu_uses_lpclk()) {
        *is_enabled_out = true;
        return IM_OK;
    }

    cdr = hal_cpm_cgu_get_cdr(data);
    *is_enabled_out = !ll_cpm_cdr_is_stop_set(cdr);
    return IM_OK;
}
