#include "hal_cpm.h"
#include "hal_cpm_internal.h"
#include "ll_cpm.h"

typedef struct {
    error_code_t (*enable)(hal_cpm_id_t id);
    error_code_t (*disable)(hal_cpm_id_t id);
    error_code_t (*is_enabled)(hal_cpm_id_t id, bool *is_enabled_out);
    error_code_t (*get_rate_hz)(hal_cpm_id_t id, uint32_t *rate_hz_out);
    error_code_t (*set_rate_hz)(hal_cpm_id_t id, uint32_t rate_hz);
    error_code_t (*get_parent)(hal_cpm_id_t id, hal_cpm_id_t *parent_id_out);
    error_code_t (*set_parent)(hal_cpm_id_t id, hal_cpm_id_t parent_id);
} hal_cpm_clk_ops_t;

#define HAL_CPM_CLK_ENABLE_COUNT_MAX  0xFFFFU

#define HAL_CPM_CLK_DESC(_id, _type)                                           \
    [(uint32_t)(_id)] = {                                                      \
        .id = (hal_cpm_clk_id_t)(_id),                                         \
        .type = (_type),                                                       \
        .parent_id = HAL_CPM_CLK_ID_INVALID,                                   \
    }

static hal_cpm_clk_t s_hal_cpm_clks[HAL_CPM_ID_CLK_COUNT] = {
    HAL_CPM_CLK_DESC(HAL_CPM_ID_CLK_EXTAL, HAL_CPM_CLK_TYPE_BASE),
    HAL_CPM_CLK_DESC(HAL_CPM_ID_CLK_ROSC2, HAL_CPM_CLK_TYPE_BASE),
    HAL_CPM_CLK_DESC(HAL_CPM_ID_CLK_SCLK_A, HAL_CPM_CLK_TYPE_BASE),
    HAL_CPM_CLK_DESC(HAL_CPM_ID_CLK_CCLK, HAL_CPM_CLK_TYPE_BASE),
    HAL_CPM_CLK_DESC(HAL_CPM_ID_CLK_L2CLK, HAL_CPM_CLK_TYPE_BASE),
    HAL_CPM_CLK_DESC(HAL_CPM_ID_CLK_H1CLK, HAL_CPM_CLK_TYPE_BASE),
    HAL_CPM_CLK_DESC(HAL_CPM_ID_CLK_H2CLK, HAL_CPM_CLK_TYPE_BASE),
    HAL_CPM_CLK_DESC(HAL_CPM_ID_CLK_PCLK, HAL_CPM_CLK_TYPE_BASE),
    HAL_CPM_CLK_DESC(HAL_CPM_ID_CLK_HMCLK, HAL_CPM_CLK_TYPE_BASE),
    HAL_CPM_CLK_DESC(HAL_CPM_ID_CLK_PMCLK, HAL_CPM_CLK_TYPE_BASE),
    HAL_CPM_CLK_DESC(HAL_CPM_ID_CLK_CPU_V0, HAL_CPM_CLK_TYPE_BASE),
    HAL_CPM_CLK_DESC(HAL_CPM_ID_CLK_LPCLK, HAL_CPM_CLK_TYPE_BASE),
    HAL_CPM_CLK_DESC(HAL_CPM_ID_CLK_RTCLK, HAL_CPM_CLK_TYPE_BASE),

    HAL_CPM_CLK_DESC(HAL_CPM_ID_CLK_APLL, HAL_CPM_CLK_TYPE_PLL),
    HAL_CPM_CLK_DESC(HAL_CPM_ID_CLK_MPLL, HAL_CPM_CLK_TYPE_PLL),
    HAL_CPM_CLK_DESC(HAL_CPM_ID_CLK_APLL_DIV8, HAL_CPM_CLK_TYPE_PLL),

    HAL_CPM_CLK_DESC(HAL_CPM_ID_CLK_CGU_PSRAM, HAL_CPM_CLK_TYPE_CGU),
    HAL_CPM_CLK_DESC(HAL_CPM_ID_CLK_CGU_RSA, HAL_CPM_CLK_TYPE_CGU),
    HAL_CPM_CLK_DESC(HAL_CPM_ID_CLK_CGU_UART, HAL_CPM_CLK_TYPE_CGU),
    HAL_CPM_CLK_DESC(HAL_CPM_ID_CLK_CGU_LP_UART, HAL_CPM_CLK_TYPE_CGU),
    HAL_CPM_CLK_DESC(HAL_CPM_ID_CLK_CGU_MAC, HAL_CPM_CLK_TYPE_CGU),
    HAL_CPM_CLK_DESC(HAL_CPM_ID_CLK_CGU_MAC_PTP, HAL_CPM_CLK_TYPE_CGU),
    HAL_CPM_CLK_DESC(HAL_CPM_ID_CLK_CGU_SFC, HAL_CPM_CLK_TYPE_CGU),
    HAL_CPM_CLK_DESC(HAL_CPM_ID_CLK_CGU_PWM, HAL_CPM_CLK_TYPE_CGU),
    HAL_CPM_CLK_DESC(HAL_CPM_ID_CLK_CGU_PWMA, HAL_CPM_CLK_TYPE_CGU),
    HAL_CPM_CLK_DESC(HAL_CPM_ID_CLK_CGU_SSI0, HAL_CPM_CLK_TYPE_CGU),
    HAL_CPM_CLK_DESC(HAL_CPM_ID_CLK_CGU_SSI1, HAL_CPM_CLK_TYPE_CGU),
    HAL_CPM_CLK_DESC(HAL_CPM_ID_CLK_CGU_SSI_SLV0, HAL_CPM_CLK_TYPE_CGU),
    HAL_CPM_CLK_DESC(HAL_CPM_ID_CLK_CGU_SSI_SLV1, HAL_CPM_CLK_TYPE_CGU),
    HAL_CPM_CLK_DESC(HAL_CPM_ID_CLK_CGU_LCD, HAL_CPM_CLK_TYPE_CGU),
    HAL_CPM_CLK_DESC(HAL_CPM_ID_CLK_CGU_MSC0, HAL_CPM_CLK_TYPE_CGU),
    HAL_CPM_CLK_DESC(HAL_CPM_ID_CLK_CGU_MSC1, HAL_CPM_CLK_TYPE_CGU),
    HAL_CPM_CLK_DESC(HAL_CPM_ID_CLK_CGU_TPC, HAL_CPM_CLK_TYPE_CGU),
    HAL_CPM_CLK_DESC(HAL_CPM_ID_CLK_CGU_CIM0, HAL_CPM_CLK_TYPE_CGU),
    HAL_CPM_CLK_DESC(HAL_CPM_ID_CLK_CGU_CIM1, HAL_CPM_CLK_TYPE_CGU),
    HAL_CPM_CLK_DESC(HAL_CPM_ID_CLK_CGU_CAN0, HAL_CPM_CLK_TYPE_CGU),
    HAL_CPM_CLK_DESC(HAL_CPM_ID_CLK_CGU_CAN1, HAL_CPM_CLK_TYPE_CGU),
    HAL_CPM_CLK_DESC(HAL_CPM_ID_CLK_CGU_SADC0, HAL_CPM_CLK_TYPE_CGU),
    HAL_CPM_CLK_DESC(HAL_CPM_ID_CLK_CGU_SADC1, HAL_CPM_CLK_TYPE_CGU),
    HAL_CPM_CLK_DESC(HAL_CPM_ID_CLK_CGU_JPEG, HAL_CPM_CLK_TYPE_CGU),
    HAL_CPM_CLK_DESC(HAL_CPM_ID_CLK_CGU_MSCALER, HAL_CPM_CLK_TYPE_CGU),
    HAL_CPM_CLK_DESC(HAL_CPM_ID_CLK_CGU_ISPM, HAL_CPM_CLK_TYPE_CGU),

    HAL_CPM_CLK_DESC(HAL_CPM_ID_CLK_CGU_I2S_TX, HAL_CPM_CLK_TYPE_I2S_CGU),
    HAL_CPM_CLK_DESC(HAL_CPM_ID_CLK_CGU_I2S_RX, HAL_CPM_CLK_TYPE_I2S_CGU),
};

static const hal_cpm_clk_ops_t s_hal_cpm_clk_ops[HAL_CPM_CLK_TYPE_COUNT] = {
    [HAL_CPM_CLK_TYPE_BASE] = {
        .enable = hal_cpm_base_clock_enable,
        .disable = hal_cpm_base_clock_disable,
        .is_enabled = hal_cpm_base_clock_is_enabled,
        .get_rate_hz = hal_cpm_base_clock_get_rate_hz,
        .set_rate_hz = hal_cpm_base_clock_set_rate_hz,
        .get_parent = hal_cpm_base_clock_get_parent,
        .set_parent = hal_cpm_base_clock_set_parent,
    },
    [HAL_CPM_CLK_TYPE_PLL] = {
        .enable = hal_cpm_pll_enable,
        .disable = hal_cpm_pll_disable,
        .is_enabled = hal_cpm_pll_is_enabled,
        .get_rate_hz = hal_cpm_pll_get_rate_hz,
        .set_rate_hz = hal_cpm_pll_set_rate_hz,
        .get_parent = hal_cpm_pll_get_parent,
        .set_parent = hal_cpm_pll_set_parent,
    },
    [HAL_CPM_CLK_TYPE_CGU] = {
        .enable = hal_cpm_cgu_enable,
        .disable = hal_cpm_cgu_disable,
        .is_enabled = hal_cpm_cgu_is_enabled,
        .get_rate_hz = hal_cpm_cgu_get_rate_hz,
        .set_rate_hz = hal_cpm_cgu_set_rate_hz,
        .get_parent = hal_cpm_cgu_get_parent,
        .set_parent = hal_cpm_cgu_set_parent,
    },
    [HAL_CPM_CLK_TYPE_I2S_CGU] = {
        .enable = hal_cpm_i2s_cgu_enable,
        .disable = hal_cpm_i2s_cgu_disable,
        .is_enabled = hal_cpm_i2s_cgu_is_enabled,
        .get_rate_hz = hal_cpm_i2s_cgu_get_rate_hz,
        .set_rate_hz = hal_cpm_i2s_cgu_set_rate_hz,
        .get_parent = hal_cpm_i2s_cgu_get_parent,
        .set_parent = hal_cpm_i2s_cgu_set_parent,
    },
};

static bool hal_cpm_id_is_clk(hal_cpm_id_t id)
{
    return ((uint32_t)id < (uint32_t)HAL_CPM_ID_CLK_COUNT);
}

static bool hal_cpm_id_is_clk_parent(hal_cpm_id_t id)
{
    switch (id) {
    case HAL_CPM_ID_CLK_EXTAL:
    case HAL_CPM_ID_CLK_ROSC2:
    case HAL_CPM_ID_CLK_SCLK_A:
    case HAL_CPM_ID_CLK_CPU_V0:
    case HAL_CPM_ID_CLK_LPCLK:
    case HAL_CPM_ID_CLK_RTCLK:
    case HAL_CPM_ID_CLK_APLL:
    case HAL_CPM_ID_CLK_MPLL:
    case HAL_CPM_ID_CLK_APLL_DIV8:
    case HAL_CPM_ID_CLK_NONE:
        return true;
    default:
        return false;
    }
}

/*
 * UART and LP_UART expose separate domains but program the same uartcdr
 * divider and stop bit. Use one physical enable state and count so closing
 * one domain cannot stop a still-active port in the other domain.
 */
hal_cpm_id_t hal_cpm_clk_physical_id(hal_cpm_id_t id)
{
    return (id == HAL_CPM_ID_CLK_CGU_LP_UART) ?
           HAL_CPM_ID_CLK_CGU_UART : id;
}

static bool hal_cpm_id_is_gate(hal_cpm_id_t id)
{
    return (((uint32_t)id >= (uint32_t)HAL_CPM_ID_GATE_BASE) &&
            ((uint32_t)id < (uint32_t)HAL_CPM_ID_GATE_END));
}

static hal_cpm_clk_t *hal_cpm_clk_get(hal_cpm_id_t id)
{
    hal_cpm_clk_t *clk;

    if (!hal_cpm_id_is_clk(id)) {
        return NULL;
    }

    clk = &s_hal_cpm_clks[(uint32_t)id];
    if (clk->id != (hal_cpm_clk_id_t)id) {
        return NULL;
    }

    return clk;
}

static const hal_cpm_clk_ops_t *hal_cpm_clk_get_ops(const hal_cpm_clk_t *clk)
{
    if ((clk == NULL) || ((uint32_t)clk->type >= HAL_CPM_CLK_TYPE_COUNT)) {
        return NULL;
    }

    return &s_hal_cpm_clk_ops[(uint32_t)clk->type];
}

static bool hal_cpm_clk_has_disable_control(const hal_cpm_clk_t *clk)
{
    return (clk->type == HAL_CPM_CLK_TYPE_CGU) ||
           (clk->type == HAL_CPM_CLK_TYPE_I2S_CGU);
}

static error_code_t hal_cpm_clk_refresh_parent(hal_cpm_clk_t *clk)
{
    const hal_cpm_clk_ops_t *ops;
    hal_cpm_id_t parent_id;
    error_code_t ret;

    IM_HAL_PARAM_CHECK(clk != NULL);

    clk->parent_id = HAL_CPM_CLK_ID_INVALID;

    ops = hal_cpm_clk_get_ops(clk);
    IM_HAL_PARAM_CHECK(ops != NULL);
    IM_HAL_PARAM_CHECK(ops->get_parent != NULL);

    ret = ops->get_parent((hal_cpm_id_t)clk->id, &parent_id);
    if (ret == IM_OK) {
        IM_HAL_PARAM_CHECK(hal_cpm_id_is_clk_parent(parent_id));
        clk->parent_id = (hal_cpm_clk_id_t)parent_id;
        return IM_OK;
    }

    if ((ret == IM_ERR_UNSUPPORTED) || (ret == IM_ERR_NOT_READY)) {
        return IM_OK;
    }

    return ret;
}

static error_code_t hal_cpm_clk_refresh_rate(hal_cpm_clk_t *clk)
{
    const hal_cpm_clk_ops_t *ops;
    uint32_t rate_hz;
    error_code_t ret;

    IM_HAL_PARAM_CHECK(clk != NULL);

    clk->rate_hz = 0U;

    ops = hal_cpm_clk_get_ops(clk);
    IM_HAL_PARAM_CHECK(ops != NULL);
    IM_HAL_PARAM_CHECK(ops->get_rate_hz != NULL);

    ret = ops->get_rate_hz((hal_cpm_id_t)clk->id, &rate_hz);
    if (ret == IM_OK) {
        clk->rate_hz = rate_hz;
        return IM_OK;
    }

    if ((ret == IM_ERR_UNSUPPORTED) || (ret == IM_ERR_NOT_READY)) {
        return IM_OK;
    }

    return ret;
}

static error_code_t hal_cpm_clk_refresh_uart_pair(hal_cpm_clk_t *clk,
                                                  bool refresh_parent)
{
    hal_cpm_clk_t *uart_clk;
    hal_cpm_clk_t *lp_uart_clk;
    hal_cpm_clk_t *clocks[2];
    uint32_t i;
    error_code_t ret;

    IM_HAL_PARAM_CHECK(clk != NULL);

    if ((clk->id != HAL_CPM_ID_CLK_CGU_UART) &&
        (clk->id != HAL_CPM_ID_CLK_CGU_LP_UART)) {
        if (refresh_parent) {
            ret = hal_cpm_clk_refresh_parent(clk);
            if (ret != IM_OK) {
                return ret;
            }
        }
        return hal_cpm_clk_refresh_rate(clk);
    }

    uart_clk = hal_cpm_clk_get(HAL_CPM_ID_CLK_CGU_UART);
    lp_uart_clk = hal_cpm_clk_get(HAL_CPM_ID_CLK_CGU_LP_UART);
    IM_HAL_PARAM_CHECK((uart_clk != NULL) && (lp_uart_clk != NULL));

    clocks[0] = uart_clk;
    clocks[1] = lp_uart_clk;
    for (i = 0U; i < (sizeof(clocks) / sizeof(clocks[0])); i++) {
        if (refresh_parent) {
            ret = hal_cpm_clk_refresh_parent(clocks[i]);
            if (ret != IM_OK) {
                return ret;
            }
        }

        ret = hal_cpm_clk_refresh_rate(clocks[i]);
        if (ret != IM_OK) {
            return ret;
        }
    }

    return IM_OK;
}

static error_code_t hal_cpm_clk_refresh_parent_all(void)
{
    hal_cpm_clk_t *clk;
    uint32_t i;
    error_code_t ret;

    for (i = 0U; i < (uint32_t)HAL_CPM_ID_CLK_COUNT; i++) {
        clk = hal_cpm_clk_get((hal_cpm_id_t)i);
        IM_HAL_PARAM_CHECK(clk != NULL);

        ret = hal_cpm_clk_refresh_parent(clk);
        if (ret != IM_OK) {
            return ret;
        }
    }

    return IM_OK;
}

static error_code_t hal_cpm_clk_refresh_rate_range(hal_cpm_id_t begin,
                                                   hal_cpm_id_t end)
{
    hal_cpm_clk_t *clk;
    uint32_t i;
    error_code_t ret;

    for (i = (uint32_t)begin; i < (uint32_t)end; i++) {
        clk = hal_cpm_clk_get((hal_cpm_id_t)i);
        IM_HAL_PARAM_CHECK(clk != NULL);

        ret = hal_cpm_clk_refresh_rate(clk);
        if (ret != IM_OK) {
            return ret;
        }
    }

    return IM_OK;
}

static error_code_t hal_cpm_clk_refresh_all(void)
{
    error_code_t ret;

    ret = hal_cpm_clk_refresh_parent_all();
    if (ret != IM_OK) {
        return ret;
    }

    ret = hal_cpm_clk_refresh_rate_range(HAL_CPM_ID_CLK_EXTAL,
                                         HAL_CPM_ID_CLK_SCLK_A);
    if (ret != IM_OK) {
        return ret;
    }

    ret = hal_cpm_clk_refresh_rate_range(HAL_CPM_ID_CLK_PLL_BEGIN,
                                         HAL_CPM_ID_CLK_PLL_END);
    if (ret != IM_OK) {
        return ret;
    }

    ret = hal_cpm_clk_refresh_rate_range(HAL_CPM_ID_CLK_SCLK_A,
                                         HAL_CPM_ID_CLK_BASE_END);
    if (ret != IM_OK) {
        return ret;
    }

    ret = hal_cpm_clk_refresh_rate_range(HAL_CPM_ID_CLK_CGU_BEGIN,
                                         HAL_CPM_ID_CLK_CGU_END);
    if (ret != IM_OK) {
        return ret;
    }

    return hal_cpm_clk_refresh_rate_range(HAL_CPM_ID_CLK_I2S_CGU_BEGIN,
                                          HAL_CPM_ID_CLK_I2S_CGU_END);
}

error_code_t hal_cpm_init(void)
{
    hal_cpm_clk_t *clk;
    uint32_t i;

    for (i = 0U; i < (uint32_t)HAL_CPM_ID_CLK_COUNT; i++) {
        clk = hal_cpm_clk_get((hal_cpm_id_t)i);
        IM_HAL_PARAM_CHECK(clk != NULL);

        clk->enable_count = 0U;
    }

#if defined(CONFIG_CPM_PSRAM_HREADY_WAIT)
    /*
     * PSRAM AHB2AXI: return HREADY only after the AXI write handshake. Both ports
     * must wait - with either bit cleared the bridge can acknowledge a write
     * before it is visible, so a DMA master may get its completion interrupt
     * before the data it wrote can be read back. Reset value of both bits is 0.
     */
    ll_cpm_enable_mprio0_ch5_hready_wait();
    ll_cpm_enable_mprio0_ch6_hready_wait();
#endif

    return hal_cpm_clk_refresh_all();
}

const hal_cpm_clk_t *hal_cpm_clk_data_get(hal_cpm_id_t id)
{
    return hal_cpm_clk_get(id);
}

error_code_t hal_cpm_clk_refresh_cache(void)
{
    return hal_cpm_clk_refresh_all();
}

error_code_t hal_cpm_clk_enable(hal_cpm_id_t id)
{
    hal_cpm_clk_t *clk;
    const hal_cpm_clk_ops_t *ops;
    error_code_t ret;

    id = hal_cpm_clk_physical_id(id);
    if (hal_cpm_id_is_gate(id)) {
        return hal_cpm_gate_open(id);
    }

    clk = hal_cpm_clk_get(id);
    IM_HAL_PARAM_CHECK(clk != NULL);

    ops = hal_cpm_clk_get_ops(clk);
    IM_HAL_PARAM_CHECK(ops != NULL);
    IM_HAL_PARAM_CHECK(ops->enable != NULL);

    if ((uint32_t)clk->enable_count >= HAL_CPM_CLK_ENABLE_COUNT_MAX) {
        return IM_ERR_BUSY;
    }

    if (clk->enable_count == 0U) {
        ret = ops->enable((hal_cpm_id_t)clk->id);
        if (ret != IM_OK) {
            return ret;
        }
    }

    clk->enable_count++;
    return IM_OK;
}

error_code_t hal_cpm_clk_disable(hal_cpm_id_t id)
{
    hal_cpm_clk_t *clk;
    const hal_cpm_clk_ops_t *ops;
    bool is_enabled;
    error_code_t ret;

    id = hal_cpm_clk_physical_id(id);
    if (hal_cpm_id_is_gate(id)) {
        return hal_cpm_gate_close(id);
    }

    clk = hal_cpm_clk_get(id);
    IM_HAL_PARAM_CHECK(clk != NULL);

    ops = hal_cpm_clk_get_ops(clk);
    IM_HAL_PARAM_CHECK(ops != NULL);
    IM_HAL_PARAM_CHECK(ops->disable != NULL);

    if (clk->enable_count == 0U) {
        if (!hal_cpm_clk_has_disable_control(clk)) {
            return IM_OK;
        }

        IM_HAL_PARAM_CHECK(ops->is_enabled != NULL);
        ret = ops->is_enabled((hal_cpm_id_t)clk->id, &is_enabled);
        if (ret != IM_OK) {
            return ret;
        }

        if (!is_enabled) {
            return IM_OK;
        }

        return ops->disable((hal_cpm_id_t)clk->id);
    }

    if (clk->enable_count > 1U) {
        clk->enable_count--;
        return IM_OK;
    }

    if (!hal_cpm_clk_has_disable_control(clk)) {
        clk->enable_count = 0U;
        return IM_OK;
    }

    ret = ops->disable((hal_cpm_id_t)clk->id);
    if (ret != IM_OK) {
        return ret;
    }

    clk->enable_count = 0U;
    return IM_OK;
}

error_code_t hal_cpm_clk_is_enabled(hal_cpm_id_t id, bool *is_enabled_out)
{
    hal_cpm_clk_t *clk;
    const hal_cpm_clk_ops_t *ops;

    IM_HAL_PARAM_CHECK(is_enabled_out != NULL);

    id = hal_cpm_clk_physical_id(id);
    if (hal_cpm_id_is_gate(id)) {
        return hal_cpm_gate_is_open(id, is_enabled_out);
    }

    clk = hal_cpm_clk_get(id);
    IM_HAL_PARAM_CHECK(clk != NULL);

    ops = hal_cpm_clk_get_ops(clk);
    IM_HAL_PARAM_CHECK(ops != NULL);
    IM_HAL_PARAM_CHECK(ops->is_enabled != NULL);

    return ops->is_enabled((hal_cpm_id_t)clk->id, is_enabled_out);
}

error_code_t hal_cpm_clk_get_rate_hz(hal_cpm_id_t id, uint32_t *rate_hz_out)
{
    hal_cpm_clk_t *clk;

    IM_HAL_PARAM_CHECK(rate_hz_out != NULL);

    if (id == HAL_CPM_ID_CLK_NONE) {
        *rate_hz_out = 0U;
        return IM_OK;
    }

    if (hal_cpm_id_is_gate(id)) {
        return IM_ERR_UNSUPPORTED;
    }

    clk = hal_cpm_clk_get(id);
    IM_HAL_PARAM_CHECK(clk != NULL);

    *rate_hz_out = clk->rate_hz;
    return IM_OK;
}

error_code_t hal_cpm_clk_set_rate_hz(hal_cpm_id_t id, uint32_t rate_hz)
{
    hal_cpm_clk_t *clk;
    const hal_cpm_clk_ops_t *ops;
    error_code_t ret;

    if (hal_cpm_id_is_gate(id)) {
        return IM_ERR_UNSUPPORTED;
    }

    clk = hal_cpm_clk_get(id);
    IM_HAL_PARAM_CHECK(clk != NULL);

    ops = hal_cpm_clk_get_ops(clk);
    IM_HAL_PARAM_CHECK(ops != NULL);
    IM_HAL_PARAM_CHECK(ops->set_rate_hz != NULL);

    ret = ops->set_rate_hz((hal_cpm_id_t)clk->id, rate_hz);
    if (ret != IM_OK) {
        return ret;
    }

    return hal_cpm_clk_refresh_uart_pair(clk, false);
}

error_code_t hal_cpm_clk_get_parent(hal_cpm_id_t id, hal_cpm_id_t *parent_id_out)
{
    hal_cpm_clk_t *clk;

    IM_HAL_PARAM_CHECK(parent_id_out != NULL);

    if (hal_cpm_id_is_gate(id)) {
        return IM_ERR_UNSUPPORTED;
    }

    clk = hal_cpm_clk_get(id);
    IM_HAL_PARAM_CHECK(clk != NULL);

    if (clk->parent_id == HAL_CPM_CLK_ID_INVALID) {
        return IM_ERR_UNSUPPORTED;
    }

    *parent_id_out = (hal_cpm_id_t)clk->parent_id;
    return IM_OK;
}

error_code_t hal_cpm_clk_set_parent(hal_cpm_id_t id, hal_cpm_id_t parent_id)
{
    hal_cpm_clk_t *clk;
    const hal_cpm_clk_ops_t *ops;
    error_code_t ret;

    if (hal_cpm_id_is_gate(id)) {
        return IM_ERR_UNSUPPORTED;
    }

    IM_HAL_PARAM_CHECK(hal_cpm_id_is_clk_parent(parent_id));

    clk = hal_cpm_clk_get(id);
    IM_HAL_PARAM_CHECK(clk != NULL);

    ops = hal_cpm_clk_get_ops(clk);
    IM_HAL_PARAM_CHECK(ops != NULL);
    IM_HAL_PARAM_CHECK(ops->set_parent != NULL);

    ret = ops->set_parent((hal_cpm_id_t)clk->id, parent_id);
    if (ret != IM_OK) {
        return ret;
    }

    return hal_cpm_clk_refresh_uart_pair(clk, true);
}
