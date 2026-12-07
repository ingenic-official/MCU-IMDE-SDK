#include "hal_cpm_internal.h"
#include "ll_aon.h"

#define HAL_CPM_GATE_BANK_WIDTH   AON_CLKGR_BIT_COUNT

typedef enum {
    HAL_CPM_GATE_RANGE_LP = 0,
    HAL_CPM_GATE_RANGE_HP0,
    HAL_CPM_GATE_RANGE_HP1,
} hal_cpm_gate_range_t;

#define HAL_CPM_LP_GATE_VALID_MASK                                             \
    (AON_CLKGR_STOP_MASK(AON_LPCLKGR_CPU_V0_BIT) |                             \
     AON_CLKGR_STOP_MASK(AON_LPCLKGR_AHB_MCU_BIT) |                            \
     AON_CLKGR_STOP_MASK(AON_LPCLKGR_APB_MCU_BIT) |                            \
     AON_CLKGR_STOP_MASK(AON_LPCLKGR_DMA_BIT) |                                \
     AON_CLKGR_STOP_MASK(AON_LPCLKGR_WDT_BIT) |                                \
     AON_CLKGR_STOP_MASK(AON_LPCLKGR_UART0_BIT) |                              \
     AON_CLKGR_STOP_MASK(AON_LPCLKGR_UART1_BIT) |                              \
     AON_CLKGR_STOP_MASK(AON_LPCLKGR_SMB0_BIT) |                               \
     AON_CLKGR_STOP_MASK(AON_LPCLKGR_SSI0_BIT) |                               \
     AON_CLKGR_STOP_MASK(AON_LPCLKGR_SSI_SLV0_BIT) |                           \
     AON_CLKGR_STOP_MASK(AON_LPCLKGR_AIC_BIT) |                                \
     AON_CLKGR_STOP_MASK(AON_LPCLKGR_ROSC_HP_BIT))

#define HAL_CPM_HP0_GATE_VALID_MASK                                            \
    (AON_CLKGR_STOP_MASK(AON_HPCLKGR0_NEMC_BIT) |                              \
     AON_CLKGR_STOP_MASK(AON_HPCLKGR0_EFUSE_BIT) |                             \
     AON_CLKGR_STOP_MASK(AON_HPCLKGR0_OTG_BIT) |                               \
     AON_CLKGR_STOP_MASK(AON_HPCLKGR0_MSC0_BIT) |                              \
     AON_CLKGR_STOP_MASK(AON_HPCLKGR0_MSC1_BIT) |                              \
     AON_CLKGR_STOP_MASK(AON_HPCLKGR0_LP_EXCLK_BIT) |                          \
     AON_CLKGR_STOP_MASK(AON_HPCLKGR0_SMB1_BIT) |                              \
     AON_CLKGR_STOP_MASK(AON_HPCLKGR0_SMB2_BIT) |                              \
     AON_CLKGR_STOP_MASK(AON_HPCLKGR0_SADC0_BIT) |                             \
     AON_CLKGR_STOP_MASK(AON_HPCLKGR0_TCU_BIT) |                               \
     AON_CLKGR_STOP_MASK(AON_HPCLKGR0_UART2_BIT) |                             \
     AON_CLKGR_STOP_MASK(AON_HPCLKGR0_UART3_BIT) |                             \
     AON_CLKGR_STOP_MASK(AON_HPCLKGR0_SC_HASH_BIT) |                           \
     AON_CLKGR_STOP_MASK(AON_HPCLKGR0_UART4_BIT) |                             \
     AON_CLKGR_STOP_MASK(AON_HPCLKGR0_UART5_BIT) |                             \
     AON_CLKGR_STOP_MASK(AON_HPCLKGR0_PDMA_BIT) |                              \
     AON_CLKGR_STOP_MASK(AON_HPCLKGR0_UART6_BIT) |                             \
     AON_CLKGR_STOP_MASK(AON_HPCLKGR0_LCD_BIT) |                               \
     AON_CLKGR_STOP_MASK(AON_HPCLKGR0_MIPI_CSI_BIT) |                          \
     AON_CLKGR_STOP_MASK(AON_HPCLKGR0_UART7_BIT) |                             \
     AON_CLKGR_STOP_MASK(AON_HPCLKGR0_RSA_BIT) |                               \
     AON_CLKGR_STOP_MASK(AON_HPCLKGR0_SSI1_BIT) |                              \
     AON_CLKGR_STOP_MASK(AON_HPCLKGR0_TNPU_BIT) |                              \
     AON_CLKGR_STOP_MASK(AON_HPCLKGR0_MIPI_DSI_BIT) |                          \
     AON_CLKGR_STOP_MASK(AON_HPCLKGR0_CAN0_BIT) |                              \
     AON_CLKGR_STOP_MASK(AON_HPCLKGR0_DTRNG_BIT) |                             \
     AON_CLKGR_STOP_MASK(AON_HPCLKGR0_CAN1_BIT) |                              \
     AON_CLKGR_STOP_MASK(AON_HPCLKGR0_CIM_BIT))

#define HAL_CPM_HP1_GATE_VALID_MASK                                            \
    (AON_CLKGR_STOP_MASK(AON_HPCLKGR1_MAC_BIT) |                               \
     AON_CLKGR_STOP_MASK(AON_HPCLKGR1_AES_BIT) |                               \
     AON_CLKGR_STOP_MASK(AON_HPCLKGR1_JPEG_DEC_BIT) |                          \
     AON_CLKGR_STOP_MASK(AON_HPCLKGR1_TPC_BIT) |                               \
     AON_CLKGR_STOP_MASK(AON_HPCLKGR1_SADC1_BIT) |                             \
     AON_CLKGR_STOP_MASK(AON_HPCLKGR1_AHB1_BIT) |                              \
     AON_CLKGR_STOP_MASK(AON_HPCLKGR1_SSI_SLV1_BIT) |                          \
     AON_CLKGR_STOP_MASK(AON_HPCLKGR1_I2D_BIT) |                               \
     AON_CLKGR_STOP_MASK(AON_HPCLKGR1_PWM_BIT) |                               \
     AON_CLKGR_STOP_MASK(AON_HPCLKGR1_APB0_BIT) |                              \
     AON_CLKGR_STOP_MASK(AON_HPCLKGR1_PWMA_BIT) |                              \
     AON_CLKGR_STOP_MASK(AON_HPCLKGR1_IPU_BIT) |                               \
     AON_CLKGR_STOP_MASK(AON_HPCLKGR1_SFC_BIT) |                               \
     AON_CLKGR_STOP_MASK(AON_HPCLKGR1_PSRAM_BIT) |                             \
     AON_CLKGR_STOP_MASK(AON_HPCLKGR1_OST_BIT) |                               \
     AON_CLKGR_STOP_MASK(AON_HPCLKGR1_JPEG_BIT) |                              \
     AON_CLKGR_STOP_MASK(AON_HPCLKGR1_MSCALER_BIT))

static error_code_t hal_cpm_gate_get_bit(hal_cpm_id_t id,
                                         hal_cpm_gate_range_t *range_out,
                                         uint8_t *bit_out)
{
    uint32_t bit;
    uint32_t offset;
    uint32_t valid_mask = HAL_CPM_LP_GATE_VALID_MASK;
    hal_cpm_gate_range_t range = HAL_CPM_GATE_RANGE_LP;

    IM_HAL_PARAM_CHECK(range_out != NULL);
    IM_HAL_PARAM_CHECK(bit_out != NULL);
    IM_HAL_PARAM_CHECK((uint32_t)id >= (uint32_t)HAL_CPM_ID_GATE_BASE);
    IM_HAL_PARAM_CHECK((uint32_t)id < (uint32_t)HAL_CPM_ID_GATE_END);

    offset = (uint32_t)id - (uint32_t)HAL_CPM_ID_GATE_BASE;
    bit = offset % HAL_CPM_GATE_BANK_WIDTH;

    if (offset < HAL_CPM_GATE_BANK_WIDTH) {
        range = HAL_CPM_GATE_RANGE_LP;
        valid_mask = HAL_CPM_LP_GATE_VALID_MASK;
    } else if (offset < (HAL_CPM_GATE_BANK_WIDTH * 2U)) {
        range = HAL_CPM_GATE_RANGE_HP0;
        valid_mask = HAL_CPM_HP0_GATE_VALID_MASK;
    } else if (offset < (HAL_CPM_GATE_BANK_WIDTH * 3U)) {
        range = HAL_CPM_GATE_RANGE_HP1;
        valid_mask = HAL_CPM_HP1_GATE_VALID_MASK;
    } else {
        IM_HAL_PARAM_CHECK(false);
    }

    IM_HAL_PARAM_CHECK((valid_mask & AON_CLKGR_STOP_MASK(bit)) != 0U);

    *range_out = range;
    *bit_out = (uint8_t)bit;
    return IM_OK;
}

static void hal_cpm_gate_set_stop(hal_cpm_gate_range_t range, uint8_t bit)
{
    uint32_t stop_mask = AON_CLKGR_STOP_MASK(bit);

    switch (range) {
    case HAL_CPM_GATE_RANGE_LP:
        ll_aon_lpclkgr_set_stop_mask(stop_mask);
        break;
    case HAL_CPM_GATE_RANGE_HP0:
        ll_aon_hpclkgr0_set_stop_mask(stop_mask);
        break;
    case HAL_CPM_GATE_RANGE_HP1:
        ll_aon_hpclkgr1_set_stop_mask(stop_mask);
        break;
    default:
        break;
    }
}

static void hal_cpm_gate_clear_stop(hal_cpm_gate_range_t range, uint8_t bit)
{
    uint32_t stop_mask = AON_CLKGR_STOP_MASK(bit);

    switch (range) {
    case HAL_CPM_GATE_RANGE_LP:
        ll_aon_lpclkgr_clear_stop_mask(stop_mask);
        break;
    case HAL_CPM_GATE_RANGE_HP0:
        ll_aon_hpclkgr0_clear_stop_mask(stop_mask);
        break;
    case HAL_CPM_GATE_RANGE_HP1:
        ll_aon_hpclkgr1_clear_stop_mask(stop_mask);
        break;
    default:
        break;
    }
}

static bool hal_cpm_gate_is_stop_set(hal_cpm_gate_range_t range, uint8_t bit)
{
    uint32_t stop_mask = AON_CLKGR_STOP_MASK(bit);

    switch (range) {
    case HAL_CPM_GATE_RANGE_LP:
        return ll_aon_lpclkgr_is_stop_mask_set(stop_mask);
    case HAL_CPM_GATE_RANGE_HP0:
        return ll_aon_hpclkgr0_is_stop_mask_set(stop_mask);
    case HAL_CPM_GATE_RANGE_HP1:
        return ll_aon_hpclkgr1_is_stop_mask_set(stop_mask);
    default:
        break;
    }

    return true;
}

error_code_t hal_cpm_gate_open(hal_cpm_id_t id)
{
    hal_cpm_gate_range_t range;
    uint8_t bit;
    error_code_t ret = hal_cpm_gate_get_bit(id, &range, &bit);

    if (ret != IM_OK) {
        return ret;
    }

    hal_cpm_gate_clear_stop(range, bit);
    return IM_OK;
}

error_code_t hal_cpm_gate_close(hal_cpm_id_t id)
{
    hal_cpm_gate_range_t range;
    uint8_t bit;
    error_code_t ret = hal_cpm_gate_get_bit(id, &range, &bit);

    if (ret != IM_OK) {
        return ret;
    }

    hal_cpm_gate_set_stop(range, bit);
    return IM_OK;
}

error_code_t hal_cpm_gate_is_open(hal_cpm_id_t id, bool *is_open_out)
{
    hal_cpm_gate_range_t range;
    uint8_t bit;
    error_code_t ret;

    IM_HAL_PARAM_CHECK(is_open_out != NULL);

    ret = hal_cpm_gate_get_bit(id, &range, &bit);
    if (ret != IM_OK) {
        return ret;
    }

    *is_open_out = !hal_cpm_gate_is_stop_set(range, bit);
    return IM_OK;
}
