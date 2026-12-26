#include "hal_spi_slv.h"

#include <string.h>

#include "hal_cpm.h"
#include "im_check.h"
#include "im_debug.h"
#include "im_log.h"
#include "im_time.h"
#include "irqflags.h"

#define HAL_SPI_SLV_RESET_TIMEOUT_US               (10U)

typedef struct {
    spi_slv_regs_t *instance;
    hal_cpm_id_t module_clock;
    hal_cpm_id_t gate;
    hal_cpm_id_t parent;
} hal_spi_slv_clock_resource_t;

static const hal_spi_slv_clock_resource_t s_hal_spi_slv_clock_resources[] = {
    {
        .instance = SPI_SLV0,
        .module_clock = HAL_CPM_ID_CLK_CGU_SSI_SLV0,
        .gate = HAL_CPM_ID_GATE_SSI_SLV0,
        .parent = HAL_SPI_SLV_MODULE_CLOCK_PARENT,
    },
    {
        .instance = SPI_SLV1,
        .module_clock = HAL_CPM_ID_CLK_CGU_SSI_SLV1,
        .gate = HAL_CPM_ID_GATE_SSI_SLV1,
        .parent = HAL_SPI_SLV_MODULE_CLOCK_PARENT,
    },
};

static const hal_spi_slv_clock_resource_t *hal_spi_slv_clock_resource_get(
    const spi_slv_regs_t *spi_slvx)
{
    uint32_t index;

    for (index = 0U;
         index < (uint32_t)(sizeof(s_hal_spi_slv_clock_resources) /
                            sizeof(s_hal_spi_slv_clock_resources[0]));
         index++) {
        if (s_hal_spi_slv_clock_resources[index].instance == spi_slvx) {
            return &s_hal_spi_slv_clock_resources[index];
        }
    }

    return NULL;
}

static bool hal_spi_slv_is_instance(const spi_slv_regs_t *spi_slvx)
{
    return hal_spi_slv_clock_resource_get(spi_slvx) != NULL;
}

static bool hal_spi_slv_handle_is_bound(const hal_spi_slv_handle_t *hspi_slv)
{
    return (hspi_slv != NULL) && hal_spi_slv_is_instance(hspi_slv->instance);
}

static bool hal_spi_slv_handle_is_valid(const hal_spi_slv_handle_t *hspi_slv)
{
    return hal_spi_slv_handle_is_bound(hspi_slv) && hspi_slv->is_initialized;
}

static void hal_spi_slv_default_callback(hal_spi_slv_handle_t *hspi_slv, void *user_data)
{
    (void)hspi_slv;
    (void)user_data;
}

static void hal_spi_slv_default_callbacks_init(hal_spi_slv_handle_t *hspi_slv)
{
    if (hspi_slv->tx_ready_callback == NULL) {
        hspi_slv->tx_ready_callback = hal_spi_slv_default_callback;
    }
    if (hspi_slv->rx_ready_callback == NULL) {
        hspi_slv->rx_ready_callback = hal_spi_slv_default_callback;
    }
    if (hspi_slv->error_callback == NULL) {
        hspi_slv->error_callback = hal_spi_slv_default_callback;
    }
}

static bool hal_spi_slv_u8_bool_is_valid(uint8_t value)
{
    return (value == 0U) || (value == 1U);
}

static bool hal_spi_slv_channel_is_valid(uint8_t channel)
{
    return channel <= (uint8_t)HAL_SPI_SLV_CHANNEL_QUAD;
}

static bool hal_spi_slv_endian_is_valid(uint8_t endian)
{
    return endian <= (uint8_t)HAL_SPI_SLV_ENDIAN_WORD_LSB_BYTE_MSB;
}

static bool hal_spi_slv_bitwidth_is_valid(uint8_t bitwidth)
{
    return (bitwidth >= HAL_SPI_SLV_BITWIDTH_MIN) && (bitwidth <= HAL_SPI_SLV_BITWIDTH_MAX);
}

static bool hal_spi_slv_threshold_is_valid(uint8_t threshold)
{
    return threshold <= HAL_SPI_SLV_THRESHOLD_MAX;
}

static bool hal_spi_slv_rx_irq_mask_is_valid(uint32_t irq_mask)
{
    return (irq_mask & ~HAL_SPI_SLV_RX_IRQ_SOURCE_MASK) == 0U;
}

static bool hal_spi_slv_tx_irq_mask_is_valid(uint32_t irq_mask)
{
    return (irq_mask & ~HAL_SPI_SLV_TX_IRQ_SOURCE_MASK) == 0U;
}

static bool hal_spi_slv_direction_is_valid(uint32_t direction)
{
    return (direction != HAL_SPI_SLV_DIRECTION_NONE) &&
           ((direction & ~(uint32_t)HAL_SPI_SLV_DIRECTION_TX_RX) == 0U);
}

static bool hal_spi_slv_config_is_valid(const hal_spi_slv_init_config_t *config)
{
    if (config == NULL) {
        return false;
    }

    return hal_spi_slv_u8_bool_is_valid(config->cpol) &&
           hal_spi_slv_u8_bool_is_valid(config->cpha) &&
           hal_spi_slv_u8_bool_is_valid(config->loop_enable) &&
           (config->reset_count <= HAL_SPI_SLV_RESET_COUNT_MAX) &&
           hal_spi_slv_channel_is_valid(config->rx_channel) &&
           hal_spi_slv_channel_is_valid(config->tx_channel) &&
           hal_spi_slv_endian_is_valid(config->rx_endian) &&
           hal_spi_slv_endian_is_valid(config->tx_endian) &&
           hal_spi_slv_bitwidth_is_valid(config->rx_bitwidth) &&
           hal_spi_slv_bitwidth_is_valid(config->tx_bitwidth) &&
           hal_spi_slv_threshold_is_valid(config->rx_read_threshold) &&
           hal_spi_slv_threshold_is_valid(config->rx_write_threshold) &&
           hal_spi_slv_threshold_is_valid(config->tx_read_threshold) &&
           hal_spi_slv_threshold_is_valid(config->tx_write_threshold);
}

static error_code_t hal_spi_slv_module_clock_enable(hal_spi_slv_handle_t *hspi_slv)
{
    const hal_spi_slv_clock_resource_t *resource;
    hal_cpm_id_t parent;
    hal_cpm_id_t previous_parent;
    uint32_t module_clock_hz;
    uint32_t previous_clock_hz;
    uint32_t requested_clock_hz;
    error_code_t ret;

    resource = hal_spi_slv_clock_resource_get(hspi_slv->instance);
    if (resource == NULL) {
        return IM_ERR_INVALID_PARAM;
    }

    parent = (hspi_slv->init.module_clock_parent != 0) ?
             hspi_slv->init.module_clock_parent : resource->parent;
    requested_clock_hz = (hspi_slv->init.module_clock_hz != 0U) ?
                         hspi_slv->init.module_clock_hz : HAL_SPI_SLV_MODULE_CLOCK_HZ;

    hspi_slv->init.module_clock_parent = parent;
    hspi_slv->init.module_clock_hz = requested_clock_hz;

    previous_parent = HAL_CPM_ID_CLK_NONE;
    ret = hal_cpm_clk_get_parent(resource->module_clock, &previous_parent);
    if (ret != IM_OK) {
        return ret;
    }

    previous_clock_hz = 0U;
    ret = hal_cpm_clk_get_rate_hz(resource->module_clock, &previous_clock_hz);
    if (ret != IM_OK) {
        return ret;
    }

    ret = hal_cpm_clk_set_parent(resource->module_clock, parent);
    if (ret != IM_OK) {
        return ret;
    }

    ret = hal_cpm_clk_set_rate_hz(resource->module_clock, requested_clock_hz);
    if (ret != IM_OK) {
        (void)hal_cpm_clk_set_parent(resource->module_clock, previous_parent);
        (void)hal_cpm_clk_set_rate_hz(resource->module_clock, previous_clock_hz);
        return ret;
    }

    ret = hal_cpm_clk_enable(resource->module_clock);
    if (ret != IM_OK) {
        (void)hal_cpm_clk_set_parent(resource->module_clock, previous_parent);
        (void)hal_cpm_clk_set_rate_hz(resource->module_clock, previous_clock_hz);
        return ret;
    }

    ret = hal_cpm_clk_enable(resource->gate);
    if (ret != IM_OK) {
        (void)hal_cpm_clk_disable(resource->module_clock);
        (void)hal_cpm_clk_set_parent(resource->module_clock, previous_parent);
        (void)hal_cpm_clk_set_rate_hz(resource->module_clock, previous_clock_hz);
        return ret;
    }

    module_clock_hz = 0U;
    ret = hal_cpm_clk_get_rate_hz(resource->module_clock, &module_clock_hz);
    if ((ret != IM_OK) || (module_clock_hz == 0U)) {
        IM_LOGW("hal_spi_slv: module clock read-back failed, assume %u Hz\n",
                (unsigned int)requested_clock_hz);
        module_clock_hz = requested_clock_hz;
    }
    hspi_slv->module_clock_hz = module_clock_hz;
    return IM_OK;
}

static error_code_t hal_spi_slv_module_clock_disable(hal_spi_slv_handle_t *hspi_slv)
{
    const hal_spi_slv_clock_resource_t *resource;
    error_code_t first_ret = IM_OK;
    error_code_t ret;

    resource = hal_spi_slv_clock_resource_get(hspi_slv->instance);
    if (resource == NULL) {
        return IM_ERR_INVALID_PARAM;
    }

    ret = hal_cpm_clk_disable(resource->gate);
    if (ret != IM_OK) {
        first_ret = ret;
    }

    ret = hal_cpm_clk_disable(resource->module_clock);
    if ((ret != IM_OK) && (first_ret == IM_OK)) {
        first_ret = ret;
    }

    hspi_slv->module_clock_hz = 0U;
    return first_ret;
}

static uint32_t hal_spi_slv_rx_hw_irq_mask(uint32_t enable_mask)
{
    uint32_t hw_mask = SSLVRXC_IRQ_MASK_ALL;

    if ((enable_mask & HAL_SPI_SLV_IRQ_READ_FLAG) != 0U) {
        hw_mask &= ~SSLVRXC_RDFLAG_IRQ_MASK;
    }
    if ((enable_mask & HAL_SPI_SLV_IRQ_READ_EMPTY_ERR) != 0U) {
        hw_mask &= ~SSLVRXC_RDEMPTY_ERR_IRQ_MASK;
    }
    if ((enable_mask & HAL_SPI_SLV_IRQ_WRITE_FULL_ERR) != 0U) {
        hw_mask &= ~SSLVRXC_WRFULL_ERR_IRQ_MASK;
    }

    return hw_mask;
}

static uint32_t hal_spi_slv_tx_hw_irq_mask(uint32_t enable_mask)
{
    uint32_t hw_mask = SSLVTXC_IRQ_MASK_ALL;

    if ((enable_mask & HAL_SPI_SLV_IRQ_WRITE_FLAG) != 0U) {
        hw_mask &= ~SSLVTXC_WRFLAG_IRQ_MASK;
    }
    if ((enable_mask & HAL_SPI_SLV_IRQ_READ_EMPTY_ERR) != 0U) {
        hw_mask &= ~SSLVTXC_RDEMPTY_ERR_IRQ_MASK;
    }
    if ((enable_mask & HAL_SPI_SLV_IRQ_WRITE_FULL_ERR) != 0U) {
        hw_mask &= ~SSLVTXC_WRFULL_ERR_IRQ_MASK;
    }

    return hw_mask;
}

static uint32_t hal_spi_slv_status_from_hw(const spi_slv_regs_t *spi_slvx)
{
    uint32_t raw_status = ll_spi_slv_get_raw_status(spi_slvx);
    uint32_t status = 0U;

    if ((raw_status & SSLVCTRL_TX_RDFLAG_MASK) != 0U) {
        status |= HAL_SPI_SLV_STATUS_TX_READ_FLAG;
    }
    if ((raw_status & SSLVCTRL_TX_WRFLAG_MASK) != 0U) {
        status |= HAL_SPI_SLV_STATUS_TX_WRITE_FLAG;
    }
    if ((raw_status & SSLVCTRL_TX_RDEMPTY_ERR_MASK) != 0U) {
        status |= HAL_SPI_SLV_STATUS_TX_READ_EMPTY_ERR;
    }
    if ((raw_status & SSLVCTRL_TX_WRFULL_ERR_MASK) != 0U) {
        status |= HAL_SPI_SLV_STATUS_TX_WRITE_FULL_ERR;
    }
    if ((raw_status & SSLVCTRL_TX_EMPTY_MASK) != 0U) {
        status |= HAL_SPI_SLV_STATUS_TX_EMPTY;
    }
    if ((raw_status & SSLVCTRL_TX_FULL_MASK) != 0U) {
        status |= HAL_SPI_SLV_STATUS_TX_FULL;
    }
    if ((raw_status & SSLVCTRL_RX_RDFLAG_MASK) != 0U) {
        status |= HAL_SPI_SLV_STATUS_RX_READ_FLAG;
    }
    if ((raw_status & SSLVCTRL_RX_WRFLAG_MASK) != 0U) {
        status |= HAL_SPI_SLV_STATUS_RX_WRITE_FLAG;
    }
    if ((raw_status & SSLVCTRL_RX_RDEMPTY_ERR_MASK) != 0U) {
        status |= HAL_SPI_SLV_STATUS_RX_READ_EMPTY_ERR;
    }
    if ((raw_status & SSLVCTRL_RX_WRFULL_ERR_MASK) != 0U) {
        status |= HAL_SPI_SLV_STATUS_RX_WRITE_FULL_ERR;
    }
    if ((raw_status & SSLVCTRL_RX_EMPTY_MASK) != 0U) {
        status |= HAL_SPI_SLV_STATUS_RX_EMPTY;
    }
    if ((raw_status & SSLVCTRL_RX_FULL_MASK) != 0U) {
        status |= HAL_SPI_SLV_STATUS_RX_FULL;
    }
    if (ll_spi_slv_get_irq_flags(spi_slvx) != 0U) {
        status |= HAL_SPI_SLV_STATUS_IRQ;
    }

    return status;
}

static error_code_t hal_spi_slv_hw_reset(hal_spi_slv_handle_t *hspi_slv)
{
    uint64_t start_us;

    if (!sys_time_is_initialized()) {
        return IM_ERR_NOT_READY;
    }

    ll_spi_slv_disable_tx(hspi_slv->instance);
    ll_spi_slv_disable_rx(hspi_slv->instance);
    ll_spi_slv_enable_loop(hspi_slv->instance);
    ll_spi_slv_set_reset(hspi_slv->instance, hspi_slv->init.reset_count);

    start_us = sys_time_get_us();
    while (ll_spi_slv_get_reset_value(hspi_slv->instance) != 0U) {
        if ((sys_time_get_us() - start_us) >= HAL_SPI_SLV_RESET_TIMEOUT_US) {
            if (ll_spi_slv_get_reset_value(hspi_slv->instance) == 0U) {
                break;
            }
            return IM_ERR_TIMEOUT;
        }
    }

    if (hspi_slv->init.loop_enable != 0U) {
        ll_spi_slv_enable_loop(hspi_slv->instance);
    } else {
        ll_spi_slv_disable_loop(hspi_slv->instance);
    }

    return IM_OK;
}

static void hal_spi_slv_apply_static_config(hal_spi_slv_handle_t *hspi_slv)
{
    ll_spi_slv_keep_select(hspi_slv->instance);
    ll_spi_slv_set_pol(hspi_slv->instance, hspi_slv->init.cpol);
    ll_spi_slv_set_pha(hspi_slv->instance, hspi_slv->init.cpha);

    ll_spi_slv_set_rx_ch(hspi_slv->instance, hspi_slv->init.rx_channel);
    ll_spi_slv_set_tx_ch(hspi_slv->instance, hspi_slv->init.tx_channel);
    ll_spi_slv_set_rx_endian(hspi_slv->instance, hspi_slv->init.rx_endian);
    ll_spi_slv_set_tx_endian(hspi_slv->instance, hspi_slv->init.tx_endian);
    ll_spi_slv_set_rx_bitwidth(hspi_slv->instance, hspi_slv->init.rx_bitwidth);
    ll_spi_slv_set_tx_bitwidth(hspi_slv->instance, hspi_slv->init.tx_bitwidth);

    ll_spi_slv_set_rx_rdthr(hspi_slv->instance, hspi_slv->init.rx_read_threshold);
    ll_spi_slv_set_rx_wrthr(hspi_slv->instance, hspi_slv->init.rx_write_threshold);
    ll_spi_slv_set_tx_rdthr(hspi_slv->instance, hspi_slv->init.tx_read_threshold);
    ll_spi_slv_set_tx_wrthr(hspi_slv->instance, hspi_slv->init.tx_write_threshold);
}

static void hal_spi_slv_apply_irq_config(hal_spi_slv_handle_t *hspi_slv)
{
    ll_spi_slv_mask_irq(hspi_slv->instance);
    ll_spi_slv_set_rx_irq_mask(hspi_slv->instance,
                               hal_spi_slv_rx_hw_irq_mask(hspi_slv->rx_irq_enable_mask));
    ll_spi_slv_set_tx_irq_mask(hspi_slv->instance,
                               hal_spi_slv_tx_hw_irq_mask(hspi_slv->tx_irq_enable_mask));

    if (hspi_slv->aggregate_irq_enabled) {
        ll_spi_slv_unmask_irq(hspi_slv->instance);
    } else {
        ll_spi_slv_mask_irq(hspi_slv->instance);
    }
}

error_code_t hal_spi_slv_init_config_default(hal_spi_slv_init_config_t *init)
{
    IM_HAL_PARAM_CHECK_RETURN(init != NULL, IM_ERR_INVALID_PARAM);

    init->cpol = HAL_SPI_SLV_CLOCK_POLARITY_LOW;
    init->cpha = HAL_SPI_SLV_CLOCK_PHASE_FIRST_EDGE;
    init->loop_enable = 0U;
    init->reset_count = HAL_SPI_SLV_DEFAULT_RESET_COUNT;
    init->rx_channel = (uint8_t)HAL_SPI_SLV_CHANNEL_SINGLE;
    init->tx_channel = (uint8_t)HAL_SPI_SLV_CHANNEL_SINGLE;
    init->rx_endian = (uint8_t)HAL_SPI_SLV_ENDIAN_WORD_MSB_BYTE_MSB;
    init->tx_endian = (uint8_t)HAL_SPI_SLV_ENDIAN_WORD_MSB_BYTE_MSB;
    init->rx_bitwidth = HAL_SPI_SLV_DEFAULT_BITWIDTH;
    init->tx_bitwidth = HAL_SPI_SLV_DEFAULT_BITWIDTH;

    init->rx_read_threshold = 0U;
    init->rx_write_threshold = 0U;
    init->tx_read_threshold = 0U;
    init->tx_write_threshold = 0U;
    init->module_clock_parent = (hal_cpm_id_t)0;
    init->module_clock_hz = 0U;

    return IM_OK;
}

error_code_t hal_spi_slv_handle_init(hal_spi_slv_handle_t *hspi_slv, spi_slv_regs_t *instance)
{
    IM_HAL_PARAM_CHECK_RETURN(hspi_slv != NULL, IM_ERR_INVALID_PARAM);
    IM_HAL_PARAM_CHECK_RETURN(hal_spi_slv_is_instance(instance), IM_ERR_INVALID_PARAM);

    (void)memset(hspi_slv, 0, sizeof(*hspi_slv));
    hspi_slv->instance = instance;
    (void)hal_spi_slv_init_config_default(&hspi_slv->init);
    hspi_slv->tx_ready_callback = hal_spi_slv_default_callback;
    hspi_slv->rx_ready_callback = hal_spi_slv_default_callback;
    hspi_slv->error_callback = hal_spi_slv_default_callback;
    hspi_slv->user_data = NULL;
    hspi_slv->is_initialized = false;

    return IM_OK;
}

error_code_t hal_spi_slv_init(hal_spi_slv_handle_t *hspi_slv)
{
    error_code_t ret;

    IM_HAL_PARAM_CHECK_RETURN(hal_spi_slv_handle_is_bound(hspi_slv), IM_ERR_INVALID_PARAM);
    IM_HAL_PARAM_CHECK_RETURN(hal_spi_slv_config_is_valid(&hspi_slv->init), IM_ERR_INVALID_PARAM);
    if (hspi_slv->is_initialized) {
        return IM_ERR_BUSY;
    }

    hspi_slv->rx_irq_enable_mask = 0U;
    hspi_slv->tx_irq_enable_mask = 0U;
    hspi_slv->aggregate_irq_enabled = false;
    hspi_slv->is_initialized = false;
    hal_spi_slv_default_callbacks_init(hspi_slv);

    ret = hal_spi_slv_module_clock_enable(hspi_slv);
    if (ret != IM_OK) {
        return ret;
    }

    ll_spi_slv_mask_irq(hspi_slv->instance);
    ll_spi_slv_set_rx_irq_mask(hspi_slv->instance, SSLVRXC_IRQ_MASK_ALL);
    ll_spi_slv_set_tx_irq_mask(hspi_slv->instance, SSLVTXC_IRQ_MASK_ALL);
    ll_spi_slv_clear_irq_flags(hspi_slv->instance);

    ret = hal_spi_slv_hw_reset(hspi_slv);
    if (ret != IM_OK) {
        (void)hal_spi_slv_module_clock_disable(hspi_slv);
        hspi_slv->is_initialized = false;
        return ret;
    }

    hal_spi_slv_apply_static_config(hspi_slv);
    hspi_slv->is_initialized = true;
    return IM_OK;
}

error_code_t hal_spi_slv_reset(hal_spi_slv_handle_t *hspi_slv)
{
    error_code_t ret;

    IM_HAL_PARAM_CHECK_RETURN(hal_spi_slv_handle_is_valid(hspi_slv), IM_ERR_INVALID_PARAM);

    ll_spi_slv_disable_tx(hspi_slv->instance);
    ll_spi_slv_disable_rx(hspi_slv->instance);
    ll_spi_slv_mask_irq(hspi_slv->instance);
    ll_spi_slv_set_rx_irq_mask(hspi_slv->instance, SSLVRXC_IRQ_MASK_ALL);
    ll_spi_slv_set_tx_irq_mask(hspi_slv->instance, SSLVTXC_IRQ_MASK_ALL);
    ll_spi_slv_clear_irq_flags(hspi_slv->instance);

    hspi_slv->rx_irq_enable_mask = 0U;
    hspi_slv->tx_irq_enable_mask = 0U;
    hspi_slv->aggregate_irq_enabled = false;

    ret = hal_spi_slv_hw_reset(hspi_slv);
    if (ret != IM_OK) {
        return ret;
    }

    hal_spi_slv_apply_static_config(hspi_slv);
    hal_spi_slv_apply_irq_config(hspi_slv);
    ll_spi_slv_set_rx_num(hspi_slv->instance, 0U);
    ll_spi_slv_set_tx_num(hspi_slv->instance, 0U);
    return IM_OK;
}

error_code_t hal_spi_slv_deinit(hal_spi_slv_handle_t *hspi_slv)
{
    error_code_t ret;

    IM_HAL_PARAM_CHECK_RETURN(hal_spi_slv_handle_is_valid(hspi_slv), IM_ERR_INVALID_PARAM);

    ll_spi_slv_disable_tx(hspi_slv->instance);
    ll_spi_slv_disable_rx(hspi_slv->instance);
    ll_spi_slv_mask_irq(hspi_slv->instance);
    ll_spi_slv_set_rx_irq_mask(hspi_slv->instance, SSLVRXC_IRQ_MASK_ALL);
    ll_spi_slv_set_tx_irq_mask(hspi_slv->instance, SSLVTXC_IRQ_MASK_ALL);
    ll_spi_slv_clear_irq_flags(hspi_slv->instance);

    hspi_slv->rx_irq_enable_mask = 0U;
    hspi_slv->tx_irq_enable_mask = 0U;
    hspi_slv->aggregate_irq_enabled = false;
    hspi_slv->is_initialized = false;
    ret = hal_spi_slv_module_clock_disable(hspi_slv);
    return ret;
}

error_code_t hal_spi_slv_enable(hal_spi_slv_handle_t *hspi_slv, uint32_t direction)
{
    irq_flags_t irq_flags;

    IM_HAL_PARAM_CHECK_RETURN(hal_spi_slv_handle_is_valid(hspi_slv), IM_ERR_INVALID_PARAM);
    IM_HAL_PARAM_CHECK_RETURN(hal_spi_slv_direction_is_valid(direction), IM_ERR_INVALID_PARAM);

    local_irq_save(irq_flags);

    if ((direction & HAL_SPI_SLV_DIRECTION_RX) != 0U) {
        ll_spi_slv_enable_rx(hspi_slv->instance);
    }
    if ((direction & HAL_SPI_SLV_DIRECTION_TX) != 0U) {
        ll_spi_slv_enable_tx(hspi_slv->instance);
    }

    local_irq_restore(irq_flags);
    return IM_OK;
}

error_code_t hal_spi_slv_disable(hal_spi_slv_handle_t *hspi_slv, uint32_t direction)
{
    irq_flags_t irq_flags;

    IM_HAL_PARAM_CHECK_RETURN(hal_spi_slv_handle_is_valid(hspi_slv), IM_ERR_INVALID_PARAM);
    IM_HAL_PARAM_CHECK_RETURN(hal_spi_slv_direction_is_valid(direction), IM_ERR_INVALID_PARAM);

    local_irq_save(irq_flags);

    if ((direction & HAL_SPI_SLV_DIRECTION_RX) != 0U) {
        ll_spi_slv_disable_rx(hspi_slv->instance);
    }
    if ((direction & HAL_SPI_SLV_DIRECTION_TX) != 0U) {
        ll_spi_slv_disable_tx(hspi_slv->instance);
    }

    local_irq_restore(irq_flags);
    return IM_OK;
}

error_code_t hal_spi_slv_fifo_write(hal_spi_slv_handle_t *hspi_slv, uint32_t data)
{
    IM_HAL_PARAM_CHECK_RETURN(hal_spi_slv_handle_is_valid(hspi_slv), IM_ERR_INVALID_PARAM);
    if (ll_spi_slv_get_tfifo_space(hspi_slv->instance) == 0U) {
        return IM_ERR_BUSY;
    }

    ll_spi_slv_write_data(hspi_slv->instance, data);
    return IM_OK;
}

error_code_t hal_spi_slv_fifo_read(hal_spi_slv_handle_t *hspi_slv, uint32_t *data_out)
{
    IM_HAL_PARAM_CHECK_RETURN(hal_spi_slv_handle_is_valid(hspi_slv), IM_ERR_INVALID_PARAM);
    IM_HAL_PARAM_CHECK_RETURN(data_out != NULL, IM_ERR_INVALID_PARAM);
    if (ll_spi_slv_get_rfifo_num(hspi_slv->instance) == 0U) {
        return IM_ERR_NOT_READY;
    }

    *data_out = ll_spi_slv_read_data(hspi_slv->instance);
    return IM_OK;
}

error_code_t hal_spi_slv_threshold_config(hal_spi_slv_handle_t *hspi_slv,
                                          uint8_t rx_read_threshold,
                                          uint8_t rx_write_threshold,
                                          uint8_t tx_read_threshold,
                                          uint8_t tx_write_threshold)
{
    IM_HAL_PARAM_CHECK_RETURN(hal_spi_slv_handle_is_valid(hspi_slv), IM_ERR_INVALID_PARAM);
    IM_HAL_PARAM_CHECK_RETURN(hal_spi_slv_threshold_is_valid(rx_read_threshold),
                              IM_ERR_INVALID_PARAM);
    IM_HAL_PARAM_CHECK_RETURN(hal_spi_slv_threshold_is_valid(rx_write_threshold),
                              IM_ERR_INVALID_PARAM);
    IM_HAL_PARAM_CHECK_RETURN(hal_spi_slv_threshold_is_valid(tx_read_threshold),
                              IM_ERR_INVALID_PARAM);
    IM_HAL_PARAM_CHECK_RETURN(hal_spi_slv_threshold_is_valid(tx_write_threshold),
                              IM_ERR_INVALID_PARAM);
    hspi_slv->init.rx_read_threshold = rx_read_threshold;
    hspi_slv->init.rx_write_threshold = rx_write_threshold;
    hspi_slv->init.tx_read_threshold = tx_read_threshold;
    hspi_slv->init.tx_write_threshold = tx_write_threshold;

    ll_spi_slv_set_rx_rdthr(hspi_slv->instance, rx_read_threshold);
    ll_spi_slv_set_rx_wrthr(hspi_slv->instance, rx_write_threshold);
    ll_spi_slv_set_tx_rdthr(hspi_slv->instance, tx_read_threshold);
    ll_spi_slv_set_tx_wrthr(hspi_slv->instance, tx_write_threshold);
    return IM_OK;
}

error_code_t hal_spi_slv_listen_threshold_get(uint32_t watermark_frames,
                                              uint8_t *threshold_out)
{
    if ((threshold_out == NULL) || (watermark_frames == 0U) ||
        (watermark_frames > HAL_SPI_SLV_FIFO_DEPTH)) {
        return IM_ERR_INVALID_PARAM;
    }
    /* RX_RDFLAG asserts when the FIFO count exceeds the raw threshold. */
    *threshold_out = (uint8_t)(watermark_frames - 1U);
    return IM_OK;
}

error_code_t hal_spi_slv_transfer_count_set(hal_spi_slv_handle_t *hspi_slv,
                                            uint32_t rx_count,
                                            uint32_t tx_count)
{
    irq_flags_t irq_flags;
    error_code_t ret = IM_OK;

    IM_HAL_PARAM_CHECK_RETURN(hal_spi_slv_handle_is_valid(hspi_slv),
                              IM_ERR_INVALID_PARAM);

    local_irq_save(irq_flags);

    if ((ll_spi_slv_get_rx_status(hspi_slv->instance) != 0U) ||
        (ll_spi_slv_get_tx_status(hspi_slv->instance) != 0U)) {
        ret = IM_ERR_BUSY;
    } else {
        ll_spi_slv_set_rx_num(hspi_slv->instance, rx_count);
        ll_spi_slv_set_tx_num(hspi_slv->instance, tx_count);
    }

    local_irq_restore(irq_flags);
    return ret;
}

error_code_t hal_spi_slv_irq_config(hal_spi_slv_handle_t *hspi_slv,
                                    uint32_t rx_irq_enable_mask,
                                    uint32_t tx_irq_enable_mask,
                                    uint8_t aggregate_irq_enable)
{
    irq_flags_t irq_flags;

    IM_HAL_PARAM_CHECK_RETURN(hal_spi_slv_handle_is_valid(hspi_slv), IM_ERR_INVALID_PARAM);
    IM_HAL_PARAM_CHECK_RETURN(hal_spi_slv_rx_irq_mask_is_valid(rx_irq_enable_mask),
                              IM_ERR_INVALID_PARAM);
    IM_HAL_PARAM_CHECK_RETURN(hal_spi_slv_tx_irq_mask_is_valid(tx_irq_enable_mask),
                              IM_ERR_INVALID_PARAM);
    IM_HAL_PARAM_CHECK_RETURN(hal_spi_slv_u8_bool_is_valid(aggregate_irq_enable),
                              IM_ERR_INVALID_PARAM);

    local_irq_save(irq_flags);
    hspi_slv->rx_irq_enable_mask = rx_irq_enable_mask;
    hspi_slv->tx_irq_enable_mask = tx_irq_enable_mask;
    hspi_slv->aggregate_irq_enabled = aggregate_irq_enable != 0U;
    hal_spi_slv_apply_irq_config(hspi_slv);
    local_irq_restore(irq_flags);
    return IM_OK;
}

error_code_t hal_spi_slv_irq_clear(hal_spi_slv_handle_t *hspi_slv)
{
    IM_HAL_PARAM_CHECK_RETURN(hal_spi_slv_handle_is_valid(hspi_slv), IM_ERR_INVALID_PARAM);

    ll_spi_slv_clear_irq_flags(hspi_slv->instance);
    return IM_OK;
}

error_code_t hal_spi_slv_status_get(const hal_spi_slv_handle_t *hspi_slv, uint32_t *status_out)
{
    IM_HAL_PARAM_CHECK_RETURN(hal_spi_slv_handle_is_valid(hspi_slv), IM_ERR_INVALID_PARAM);
    IM_HAL_PARAM_CHECK_RETURN(status_out != NULL, IM_ERR_INVALID_PARAM);

    *status_out = hal_spi_slv_status_from_hw(hspi_slv->instance);
    return IM_OK;
}

error_code_t hal_spi_slv_fifo_level_get(const hal_spi_slv_handle_t *hspi_slv,
                                        hal_spi_slv_fifo_level_t *level_out)
{
    IM_HAL_PARAM_CHECK_RETURN(hal_spi_slv_handle_is_valid(hspi_slv), IM_ERR_INVALID_PARAM);
    IM_HAL_PARAM_CHECK_RETURN(level_out != NULL, IM_ERR_INVALID_PARAM);

    level_out->tx_fill_count = ll_spi_slv_get_tfifo_num(hspi_slv->instance);
    level_out->tx_available_count = ll_spi_slv_get_tfifo_space(hspi_slv->instance);
    level_out->rx_fill_count = ll_spi_slv_get_rfifo_num(hspi_slv->instance);
    level_out->rx_available_count = ll_spi_slv_get_rfifo_space(hspi_slv->instance);
    return IM_OK;
}

error_code_t hal_spi_slv_tx_dma_address_get(const hal_spi_slv_handle_t *hspi_slv,
                                            uintptr_t *address_out)
{
    IM_HAL_PARAM_CHECK_RETURN(hal_spi_slv_handle_is_valid(hspi_slv), IM_ERR_INVALID_PARAM);
    IM_HAL_PARAM_CHECK_RETURN(address_out != NULL, IM_ERR_INVALID_PARAM);

    *address_out = (uintptr_t)&hspi_slv->instance->sslvtxd;
    return IM_OK;
}

error_code_t hal_spi_slv_rx_dma_address_get(const hal_spi_slv_handle_t *hspi_slv,
                                            uintptr_t *address_out)
{
    IM_HAL_PARAM_CHECK_RETURN(hal_spi_slv_handle_is_valid(hspi_slv), IM_ERR_INVALID_PARAM);
    IM_HAL_PARAM_CHECK_RETURN(address_out != NULL, IM_ERR_INVALID_PARAM);

    *address_out = (uintptr_t)&hspi_slv->instance->sslvrxd;
    return IM_OK;
}

error_code_t hal_spi_slv_dma_request_get(const hal_spi_slv_handle_t *hspi_slv,
                                         uint32_t direction,
                                         hal_dma_request_t *request_out)
{
    hal_dma_request_t request;

    IM_HAL_PARAM_CHECK_RETURN(hal_spi_slv_handle_is_valid(hspi_slv),
                              IM_ERR_INVALID_PARAM);
    IM_HAL_PARAM_CHECK_RETURN(request_out != NULL, IM_ERR_INVALID_PARAM);
    IM_HAL_PARAM_CHECK_RETURN((direction == (uint32_t)HAL_SPI_SLV_DIRECTION_TX) ||
                              (direction == (uint32_t)HAL_SPI_SLV_DIRECTION_RX),
                              IM_ERR_INVALID_PARAM);

    if (hspi_slv->instance == SPI_SLV0) {
        request = (direction == (uint32_t)HAL_SPI_SLV_DIRECTION_TX) ?
                  HAL_DMA_REQUEST_SSI_SLV0_TX : HAL_DMA_REQUEST_SSI_SLV0_RX;
    } else if (hspi_slv->instance == SPI_SLV1) {
        request = (direction == (uint32_t)HAL_SPI_SLV_DIRECTION_TX) ?
                  HAL_DMA_REQUEST_SSI_SLV1_TX : HAL_DMA_REQUEST_SSI_SLV1_RX;
    } else {
        return IM_ERR_UNSUPPORTED;
    }

    *request_out = request;
    return IM_OK;
}

error_code_t hal_spi_slv_instance_get(uint32_t logical_instance,
                                      spi_slv_regs_t **instance_out)
{
    IM_HAL_PARAM_CHECK_RETURN(instance_out != NULL, IM_ERR_INVALID_PARAM);

    if (logical_instance == 0U) {
        *instance_out = SPI_SLV0;
    } else if (logical_instance == 1U) {
        *instance_out = SPI_SLV1;
    } else {
        return IM_ERR_INVALID_PARAM;
    }

    return IM_OK;
}

error_code_t hal_spi_slv_callback_register(hal_spi_slv_handle_t *hspi_slv,
                                           hal_spi_slv_callback_id_t callback_id,
                                           hal_spi_slv_callback_t callback)
{
    hal_spi_slv_callback_t target_callback = callback;

    IM_HAL_PARAM_CHECK_RETURN(hal_spi_slv_handle_is_valid(hspi_slv), IM_ERR_INVALID_PARAM);

    if (target_callback == NULL) {
        target_callback = hal_spi_slv_default_callback;
    }

    switch (callback_id) {
    case HAL_SPI_SLV_CALLBACK_TX_READY:
        hspi_slv->tx_ready_callback = target_callback;
        break;
    case HAL_SPI_SLV_CALLBACK_RX_READY:
        hspi_slv->rx_ready_callback = target_callback;
        break;
    case HAL_SPI_SLV_CALLBACK_ERROR:
        hspi_slv->error_callback = target_callback;
        break;
    default:
        return IM_ERR_INVALID_PARAM;
    }

    return IM_OK;
}

error_code_t hal_spi_slv_user_data_set(hal_spi_slv_handle_t *hspi_slv, void *user_data)
{
    IM_HAL_PARAM_CHECK_RETURN(hal_spi_slv_handle_is_valid(hspi_slv), IM_ERR_INVALID_PARAM);

    hspi_slv->user_data = user_data;
    return IM_OK;
}

void hal_spi_slv_irq_handler(hal_spi_slv_handle_t *hspi_slv)
{
    uint32_t status;
    uint32_t error_status = 0U;

    IM_HAL_PARAM_CHECK_RETURN_VOID(hal_spi_slv_handle_is_valid(hspi_slv));

    status = hal_spi_slv_status_from_hw(hspi_slv->instance);
    ll_spi_slv_clear_irq_flags(hspi_slv->instance);

    if (!hspi_slv->aggregate_irq_enabled) {
        return;
    }

    if (((status & HAL_SPI_SLV_STATUS_TX_READ_EMPTY_ERR) != 0U) &&
        ((hspi_slv->tx_irq_enable_mask & HAL_SPI_SLV_IRQ_READ_EMPTY_ERR) != 0U)) {
        error_status |= HAL_SPI_SLV_STATUS_TX_READ_EMPTY_ERR;
    }
    if (((status & HAL_SPI_SLV_STATUS_TX_WRITE_FULL_ERR) != 0U) &&
        ((hspi_slv->tx_irq_enable_mask & HAL_SPI_SLV_IRQ_WRITE_FULL_ERR) != 0U)) {
        error_status |= HAL_SPI_SLV_STATUS_TX_WRITE_FULL_ERR;
    }
    if (((status & HAL_SPI_SLV_STATUS_RX_READ_EMPTY_ERR) != 0U) &&
        ((hspi_slv->rx_irq_enable_mask & HAL_SPI_SLV_IRQ_READ_EMPTY_ERR) != 0U)) {
        error_status |= HAL_SPI_SLV_STATUS_RX_READ_EMPTY_ERR;
    }
    if (((status & HAL_SPI_SLV_STATUS_RX_WRITE_FULL_ERR) != 0U) &&
        ((hspi_slv->rx_irq_enable_mask & HAL_SPI_SLV_IRQ_WRITE_FULL_ERR) != 0U)) {
        error_status |= HAL_SPI_SLV_STATUS_RX_WRITE_FULL_ERR;
    }
    if (error_status != 0U) {
        if (hspi_slv->error_callback != NULL) {
            hspi_slv->error_callback(hspi_slv, hspi_slv->user_data);
        }
    }

    if (((status & HAL_SPI_SLV_STATUS_TX_WRITE_FLAG) != 0U) &&
        ((hspi_slv->tx_irq_enable_mask & HAL_SPI_SLV_IRQ_WRITE_FLAG) != 0U) &&
        (hspi_slv->tx_ready_callback != NULL)) {
        hspi_slv->tx_ready_callback(hspi_slv, hspi_slv->user_data);
    }
    if (((status & HAL_SPI_SLV_STATUS_RX_READ_FLAG) != 0U) &&
        ((hspi_slv->rx_irq_enable_mask & HAL_SPI_SLV_IRQ_READ_FLAG) != 0U) &&
        (hspi_slv->rx_ready_callback != NULL)) {
        hspi_slv->rx_ready_callback(hspi_slv, hspi_slv->user_data);
    }
}

#if (CONFIG_SDK_ENABLE_DEBUG_HELPERS) && (CONFIG_SPI_SLV_ENABLE_DEBUG_HELPERS)
static const char *hal_spi_slv_instance_name(const spi_slv_regs_t *instance)
{
    if (instance == SPI_SLV0) {
        return "SPI_SLV0";
    }
    if (instance == SPI_SLV1) {
        return "SPI_SLV1";
    }

    return "SPI_SLV?";
}

static void hal_spi_slv_dump_reg(const char *name,
                                 uint32_t offset,
                                 const char *reg_name,
                                 uint32_t value)
{
    IM_LOGI("%s[0x%02x] %-8s = 0x%08x",
            name,
            (unsigned int)offset,
            reg_name,
            (unsigned int)value);
}

#endif

error_code_t hal_spi_slv_regs_dump(const hal_spi_slv_handle_t *hspi_slv)
{
#if (CONFIG_SDK_ENABLE_DEBUG_HELPERS) && (CONFIG_SPI_SLV_ENABLE_DEBUG_HELPERS)
    const char *name;

    IM_HAL_PARAM_CHECK_RETURN(hal_spi_slv_handle_is_valid(hspi_slv), IM_ERR_INVALID_PARAM);

    name = hal_spi_slv_instance_name(hspi_slv->instance);
    hal_spi_slv_dump_reg(name, 0x00U, "SSLVCTRL", hspi_slv->instance->sslvctrl);
    hal_spi_slv_dump_reg(name, 0x04U, "SSLVRXC", hspi_slv->instance->sslvrxc);
    hal_spi_slv_dump_reg(name, 0x08U, "SSLVTXC", hspi_slv->instance->sslvtxc);
    hal_spi_slv_dump_reg(name, 0x14U, "SSLVRXN", hspi_slv->instance->sslvrxn);
    hal_spi_slv_dump_reg(name, 0x18U, "SSLVTXN", hspi_slv->instance->sslvtxn);
    hal_spi_slv_dump_reg(name, 0x1cU, "SSLVFLR", hspi_slv->instance->sslvflr);
    return IM_OK;
#else
    (void)hspi_slv;
    return IM_ERR_UNSUPPORTED;
#endif
}
