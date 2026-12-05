#include "hal_cpm_internal.h"

#include <stddef.h>

#include "ll_aon.h"

typedef struct {
    hal_cpm_id_t id;
    const char *name;
} hal_cpm_clk_summary_desc_t;

static const hal_cpm_clk_summary_desc_t s_g32s10_clk_summary[] = {
    {HAL_CPM_ID_CLK_EXTAL, "extal"},
    {HAL_CPM_ID_CLK_ROSC2, "rosc2"},
    {HAL_CPM_ID_CLK_SCLK_A, "sclk_a"},
    {HAL_CPM_ID_CLK_CCLK, "cclk"},
    {HAL_CPM_ID_CLK_L2CLK, "l2clk"},
    {HAL_CPM_ID_CLK_H1CLK, "h1clk"},
    {HAL_CPM_ID_CLK_H2CLK, "h2clk"},
    {HAL_CPM_ID_CLK_PCLK, "pclk"},
    {HAL_CPM_ID_CLK_HMCLK, "hmclk"},
    {HAL_CPM_ID_CLK_PMCLK, "pmclk"},
    {HAL_CPM_ID_CLK_CPU_V0, "cpu_v0"},
    {HAL_CPM_ID_CLK_LPCLK, "lpclk"},
    {HAL_CPM_ID_CLK_RTCLK, "rtclk"},
    {HAL_CPM_ID_CLK_APLL, "apll"},
    {HAL_CPM_ID_CLK_MPLL, "mpll"},
    {HAL_CPM_ID_CLK_APLL_DIV8, "apll_div8"},
    {HAL_CPM_ID_CLK_CGU_PSRAM, "psram"},
    {HAL_CPM_ID_CLK_CGU_RSA, "rsa"},
    {HAL_CPM_ID_CLK_CGU_UART, "uart"},
    {HAL_CPM_ID_CLK_CGU_LP_UART, "lp_uart"},
    {HAL_CPM_ID_CLK_CGU_MAC, "mac"},
    {HAL_CPM_ID_CLK_CGU_MAC_PTP, "mac_ptp"},
    {HAL_CPM_ID_CLK_CGU_SFC, "sfc"},
    {HAL_CPM_ID_CLK_CGU_PWM, "pwm"},
    {HAL_CPM_ID_CLK_CGU_PWMA, "pwma"},
    {HAL_CPM_ID_CLK_CGU_SSI0, "ssi0"},
    {HAL_CPM_ID_CLK_CGU_SSI1, "ssi1"},
    {HAL_CPM_ID_CLK_CGU_SSI_SLV0, "ssi_slv0"},
    {HAL_CPM_ID_CLK_CGU_SSI_SLV1, "ssi_slv1"},
    {HAL_CPM_ID_CLK_CGU_LCD, "lcd"},
    {HAL_CPM_ID_CLK_CGU_MSC0, "msc0"},
    {HAL_CPM_ID_CLK_CGU_MSC1, "msc1"},
    {HAL_CPM_ID_CLK_CGU_TPC, "tpc"},
    {HAL_CPM_ID_CLK_CGU_CIM0, "cim0"},
    {HAL_CPM_ID_CLK_CGU_CIM1, "cim1"},
    {HAL_CPM_ID_CLK_CGU_CAN0, "can0"},
    {HAL_CPM_ID_CLK_CGU_CAN1, "can1"},
    {HAL_CPM_ID_CLK_CGU_SADC0, "sadc0"},
    {HAL_CPM_ID_CLK_CGU_SADC1, "sadc1"},
    {HAL_CPM_ID_CLK_CGU_JPEG, "jpeg"},
    {HAL_CPM_ID_CLK_CGU_MSCALER, "mscaler"},
    {HAL_CPM_ID_CLK_CGU_ISPM, "ispm"},
    {HAL_CPM_ID_CLK_CGU_I2S_TX, "i2s_tx"},
    {HAL_CPM_ID_CLK_CGU_I2S_RX, "i2s_rx"},
};

static const char *hal_cpm_clk_summary_name(hal_cpm_id_t id)
{
    size_t index;

    for (index = 0U; index < sizeof(s_g32s10_clk_summary) / sizeof(s_g32s10_clk_summary[0]); index++) {
        if (s_g32s10_clk_summary[index].id == id) {
            return s_g32s10_clk_summary[index].name;
        }
    }

    return "unknown";
}

static bool hal_cpm_clk_summary_parent(hal_cpm_id_t id,
                                       hal_cpm_id_t *parent_id_out)
{
    if (hal_cpm_clk_get_parent(id, parent_id_out) != IM_OK ||
        *parent_id_out == HAL_CPM_ID_CLK_NONE) {
        return false;
    }

    return (uint32_t)*parent_id_out < (uint32_t)HAL_CPM_ID_CLK_COUNT;
}

typedef struct {
    hal_cpm_id_t clock_id;
    const hal_cpm_id_t *gate_ids;
    size_t gate_count;
} hal_cpm_clk_gate_map_t;

#define HAL_CPM_ARRAY_SIZE(array) (sizeof(array) / sizeof((array)[0]))

static const hal_cpm_id_t s_uart_gates[] = {
        HAL_CPM_ID_GATE_UART0, HAL_CPM_ID_GATE_UART1,
        HAL_CPM_ID_GATE_UART2, HAL_CPM_ID_GATE_UART3,
        HAL_CPM_ID_GATE_UART4, HAL_CPM_ID_GATE_UART5,
        HAL_CPM_ID_GATE_UART6, HAL_CPM_ID_GATE_UART7,
};

static const hal_cpm_id_t s_lp_uart_gates[] = {
        HAL_CPM_ID_GATE_UART0, HAL_CPM_ID_GATE_UART1,
};

static const hal_cpm_clk_gate_map_t s_clk_gate_map[] = {
    {HAL_CPM_ID_CLK_CGU_UART, s_uart_gates, HAL_CPM_ARRAY_SIZE(s_uart_gates)},
    {HAL_CPM_ID_CLK_CGU_LP_UART, s_lp_uart_gates, HAL_CPM_ARRAY_SIZE(s_lp_uart_gates)},
#define HAL_CPM_SINGLE_GATE(_clock, _gate) \
    {_clock, (const hal_cpm_id_t[]){_gate}, 1U}
    HAL_CPM_SINGLE_GATE(HAL_CPM_ID_CLK_CGU_PSRAM, HAL_CPM_ID_GATE_PSRAM),
    HAL_CPM_SINGLE_GATE(HAL_CPM_ID_CLK_CGU_RSA, HAL_CPM_ID_GATE_RSA),
    HAL_CPM_SINGLE_GATE(HAL_CPM_ID_CLK_CGU_MAC, HAL_CPM_ID_GATE_MAC),
    HAL_CPM_SINGLE_GATE(HAL_CPM_ID_CLK_CGU_MAC_PTP, HAL_CPM_ID_GATE_MAC),
    HAL_CPM_SINGLE_GATE(HAL_CPM_ID_CLK_CGU_SFC, HAL_CPM_ID_GATE_SFC),
    HAL_CPM_SINGLE_GATE(HAL_CPM_ID_CLK_CGU_PWM, HAL_CPM_ID_GATE_PWM),
    HAL_CPM_SINGLE_GATE(HAL_CPM_ID_CLK_CGU_PWMA, HAL_CPM_ID_GATE_PWMA),
    HAL_CPM_SINGLE_GATE(HAL_CPM_ID_CLK_CGU_SSI0, HAL_CPM_ID_GATE_SSI0),
    HAL_CPM_SINGLE_GATE(HAL_CPM_ID_CLK_CGU_SSI1, HAL_CPM_ID_GATE_SSI1),
    HAL_CPM_SINGLE_GATE(HAL_CPM_ID_CLK_CGU_SSI_SLV0, HAL_CPM_ID_GATE_SSI_SLV0),
    HAL_CPM_SINGLE_GATE(HAL_CPM_ID_CLK_CGU_SSI_SLV1, HAL_CPM_ID_GATE_SSI_SLV1),
    HAL_CPM_SINGLE_GATE(HAL_CPM_ID_CLK_CGU_LCD, HAL_CPM_ID_GATE_LCD),
    HAL_CPM_SINGLE_GATE(HAL_CPM_ID_CLK_CGU_MSC0, HAL_CPM_ID_GATE_MSC0),
    HAL_CPM_SINGLE_GATE(HAL_CPM_ID_CLK_CGU_MSC1, HAL_CPM_ID_GATE_MSC1),
    HAL_CPM_SINGLE_GATE(HAL_CPM_ID_CLK_CGU_TPC, HAL_CPM_ID_GATE_TPC),
    HAL_CPM_SINGLE_GATE(HAL_CPM_ID_CLK_CGU_CIM0, HAL_CPM_ID_GATE_CIM),
    HAL_CPM_SINGLE_GATE(HAL_CPM_ID_CLK_CGU_CIM1, HAL_CPM_ID_GATE_CIM),
    HAL_CPM_SINGLE_GATE(HAL_CPM_ID_CLK_CGU_CAN0, HAL_CPM_ID_GATE_CAN0),
    HAL_CPM_SINGLE_GATE(HAL_CPM_ID_CLK_CGU_CAN1, HAL_CPM_ID_GATE_CAN1),
    HAL_CPM_SINGLE_GATE(HAL_CPM_ID_CLK_CGU_SADC0, HAL_CPM_ID_GATE_SADC0),
    HAL_CPM_SINGLE_GATE(HAL_CPM_ID_CLK_CGU_SADC1, HAL_CPM_ID_GATE_SADC1),
    HAL_CPM_SINGLE_GATE(HAL_CPM_ID_CLK_CGU_JPEG, HAL_CPM_ID_GATE_JPEG),
    HAL_CPM_SINGLE_GATE(HAL_CPM_ID_CLK_CGU_MSCALER, HAL_CPM_ID_GATE_MSCALER),
};

static const hal_cpm_clk_gate_map_t *hal_cpm_clk_gate_map_find(hal_cpm_id_t id)
{
    size_t index;

    for (index = 0U; index < HAL_CPM_ARRAY_SIZE(s_clk_gate_map); index++) {
        if (s_clk_gate_map[index].clock_id == id) {
            return &s_clk_gate_map[index];
        }
    }
    return NULL;
}

static error_code_t hal_cpm_clk_summary_gate_state(hal_cpm_id_t id,
                                                   bool *gate_present_out,
                                                   bool *gate_enabled_out)
{
    const hal_cpm_clk_gate_map_t *map;
    size_t index;
    bool gate_enabled;
    error_code_t ret;

    IM_HAL_PARAM_CHECK(gate_present_out != NULL);
    IM_HAL_PARAM_CHECK(gate_enabled_out != NULL);

    *gate_present_out = false;
    *gate_enabled_out = false;

    map = hal_cpm_clk_gate_map_find(id);
    if (map == NULL) {
        return IM_OK;
    }

    *gate_present_out = true;
    for (index = 0U; index < map->gate_count; index++) {
        ret = hal_cpm_gate_is_open(map->gate_ids[index], &gate_enabled);
        if (ret != IM_OK) {
            return ret;
        }
        if (gate_enabled) {
            *gate_enabled_out = true;
        }
    }

    return IM_OK;
}

error_code_t hal_cpm_clk_get_info(uint32_t id,
                                  hal_cpm_clk_info_t *info_out)
{
    hal_cpm_id_t clock_id = (hal_cpm_id_t)id;
    bool enabled;
    bool gate_present;
    bool gate_enabled;
    bool busy;
    hal_cpm_id_t parent_id;
    const char *parent_name;
    uint32_t rate_hz;
    uint32_t div_num;
    uint32_t div_den;

    IM_HAL_PARAM_CHECK(info_out != NULL);
    IM_HAL_PARAM_CHECK(id < (uint32_t)HAL_CPM_ID_CLK_COUNT);

    if (hal_cpm_clk_refresh_cache() != IM_OK) {
        return IM_ERR_NOT_READY;
    }
    if (hal_cpm_clk_get_rate_hz(clock_id, &rate_hz) != IM_OK) {
        rate_hz = 0U;
    }
    if (hal_cpm_clk_is_enabled(clock_id, &enabled) != IM_OK) {
        enabled = false;
    }
    if (hal_cpm_clk_is_busy(clock_id, &busy) != IM_OK) {
        busy = false;
    }
    if (hal_cpm_clk_get_divider(clock_id, &div_num, &div_den) != IM_OK) {
        div_num = 0U;
        div_den = 0U;
    }
    if (hal_cpm_clk_summary_gate_state(clock_id, &gate_present, &gate_enabled) != IM_OK) {
        gate_present = false;
        gate_enabled = false;
    }

    info_out->name = hal_cpm_clk_summary_name(clock_id);
    info_out->id = id;
    if (hal_cpm_clk_summary_parent(clock_id, &parent_id)) {
        parent_name = hal_cpm_clk_summary_name(parent_id);
    } else {
        parent_id = HAL_CPM_ID_CLK_NONE;
        parent_name = "root";
    }
    info_out->parent = parent_name;
    info_out->enabled = enabled;
    info_out->gate_present = gate_present;
    info_out->gate_enabled = gate_enabled;
    info_out->busy = busy;
    {
        const hal_cpm_clk_t *clk =
            hal_cpm_clk_data_get(hal_cpm_clk_physical_id(clock_id));

        info_out->enable_count = (clk == NULL) ? 0U : (uint32_t)clk->enable_count;
    }
    info_out->rate_hz = rate_hz;
    info_out->div_num = div_num;
    info_out->div_den = div_den;
    return IM_OK;
}

error_code_t hal_cpm_clk_get_count(uint32_t *count_out)
{
    IM_HAL_PARAM_CHECK(count_out != NULL);
    *count_out = (uint32_t)HAL_CPM_ID_CLK_COUNT;
    return IM_OK;
}

/*
 * Clock-gate control registers exposed by this chip. The array is the single
 * place that knows which AON registers exist and where they live; consumers
 * enumerate it instead of hardcoding a fixed register layout.
 */
typedef struct {
    const char *name;
    volatile uint32_t *reg;
} hal_cpm_gate_reg_desc_t;

static const hal_cpm_gate_reg_desc_t s_g32s10_gate_regs[] = {
    {"AON_LPCLKGR", &AON->lpclkgr},
    {"AON_HPCLKGR0", &AON->hpclkgr0},
    {"AON_HPCLKGR1", &AON->hpclkgr1},
};

error_code_t hal_cpm_clk_get_gate_reg_count(uint32_t *count_out)
{
    IM_HAL_PARAM_CHECK(count_out != NULL);

    *count_out = (uint32_t)HAL_CPM_ARRAY_SIZE(s_g32s10_gate_regs);
    return IM_OK;
}

error_code_t hal_cpm_clk_get_gate_reg_info(uint32_t index,
                                           hal_cpm_gate_reg_info_t *info_out)
{
    IM_HAL_PARAM_CHECK(info_out != NULL);
    IM_HAL_PARAM_CHECK(index < HAL_CPM_ARRAY_SIZE(s_g32s10_gate_regs));

    info_out->name = s_g32s10_gate_regs[index].name;
    info_out->address = (uintptr_t)s_g32s10_gate_regs[index].reg;
    info_out->value = *s_g32s10_gate_regs[index].reg;
    return IM_OK;
}
