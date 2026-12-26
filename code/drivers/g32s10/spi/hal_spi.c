#include "hal_spi.h"

#include <stdint.h>
#include <string.h>

#include "hal_cpm.h"
#include "im_check.h"
#include "im_config.h"
#include "im_log.h"

#define HAL_SPI_FIFO_THRESHOLD_MAX     0xFU
#define HAL_SPI_FRAME_FORMAT_MAX       ((uint32_t)HAL_SPI_FRAME_FORMAT_NM2)
#define HAL_SPI_IRQ_VALID_MASK         ((uint32_t)HAL_SPI_IRQ_TX_THRESHOLD | \
                                        (uint32_t)HAL_SPI_IRQ_RX_THRESHOLD | \
                                        (uint32_t)HAL_SPI_IRQ_TX_UNDERRUN | \
                                        (uint32_t)HAL_SPI_IRQ_RX_OVERRUN | \
                                        (uint32_t)HAL_SPI_IRQ_END)
#define HAL_SPI_DMA_REQUEST_VALID_MASK ((uint32_t)HAL_SPI_DMA_REQUEST_TX | \
                                        (uint32_t)HAL_SPI_DMA_REQUEST_RX)

typedef struct {
    spi_regs_t *instance;
    hal_cpm_id_t module_clock;
    hal_cpm_id_t gate;
    hal_cpm_id_t parent;
} hal_spi_clock_resource_t;

static const hal_spi_clock_resource_t s_hal_spi_clock_resources[] = {
    {
        .instance = SPI0,
        .module_clock = HAL_CPM_ID_CLK_CGU_SSI0,
        .gate = HAL_CPM_ID_GATE_SSI0,
        .parent = HAL_SPI_MODULE_CLOCK_PARENT,
    },
    {
        .instance = SPI1,
        .module_clock = HAL_CPM_ID_CLK_CGU_SSI1,
        .gate = HAL_CPM_ID_GATE_SSI1,
        .parent = HAL_SPI_MODULE_CLOCK_PARENT,
    },
};

#if (CONFIG_SDK_ENABLE_DEBUG_HELPERS) && (CONFIG_SPI_ENABLE_DEBUG_HELPERS)
static void hal_spi_dump_reg(const char *spi_name,
                             uint32_t offset,
                             const char *reg_name,
                             uint32_t value)
{
    IM_LOGI("%s[0x%03x] %-8s = 0x%08x",
            spi_name,
            (unsigned int)offset,
            reg_name,
            (unsigned int)value);
}
#endif

static const hal_spi_clock_resource_t *hal_spi_clock_resource_get(const spi_regs_t *spix)
{
    uint32_t index;

    for (index = 0U;
         index < (uint32_t)(sizeof(s_hal_spi_clock_resources) /
                            sizeof(s_hal_spi_clock_resources[0]));
         index++) {
        if (s_hal_spi_clock_resources[index].instance == spix) {
            return &s_hal_spi_clock_resources[index];
        }
    }

    return NULL;
}

static bool hal_spi_is_instance(const spi_regs_t *spix)
{
    return hal_spi_clock_resource_get(spix) != NULL;
}

static bool hal_spi_handle_is_valid(const hal_spi_handle_t *handle)
{
    return (handle != NULL) &&
           handle->is_initialized &&
           hal_spi_is_instance(handle->instance) &&
           (handle->config.instance == handle->instance);
}

static bool hal_spi_frame_format_is_valid(hal_spi_frame_format_t format)
{
    return (uint32_t)format <= HAL_SPI_FRAME_FORMAT_MAX;
}

static bool hal_spi_endian_is_valid(hal_spi_endian_t endian)
{
    return (endian >= HAL_SPI_ENDIAN_MSB_FIRST) &&
           (endian <= HAL_SPI_ENDIAN_LSB_FIRST_BYTE_SWAP);
}

static bool hal_spi_bool_field_is_valid(uint32_t value)
{
    return value <= 1U;
}

static uint32_t hal_spi_effective_clock_hz(uint32_t clock_hz)
{
    return (clock_hz == 0U) ? HAL_SPI_DEFAULT_CLOCK_HZ : clock_hz;
}

static uint32_t hal_spi_effective_command_bits(uint32_t command_bits)
{
    return (command_bits == 0U) ? HAL_SPI_COMMAND_BITS_DEFAULT : command_bits;
}

static bool hal_spi_interval_config_is_valid(const hal_spi_config_t *config)
{
    if ((config->interval_time > HAL_SPI_INTERVAL_TIME_MAX) ||
        (config->interval_frame_count > HAL_SPI_INTERVAL_FRAME_COUNT_MAX)) {
        return false;
    }

    if (config->interval_enable && (config->interval_time == 0U)) {
        return false;
    }

    return true;
}

static bool hal_spi_bits_per_word_is_valid(uint32_t bits_per_word)
{
    return (bits_per_word >= HAL_SPI_BITS_PER_WORD_MIN) &&
           (bits_per_word <= HAL_SPI_BITS_PER_WORD_MAX);
}

static bool hal_spi_hardware_chip_select_is_valid(const hal_spi_config_t *config)
{
    if (config->hardware_chip_select == HAL_SPI_HARDWARE_CHIP_SELECT_NONE) {
        return true;
    }

    if (config->hardware_chip_select > HAL_SPI_HARDWARE_CHIP_SELECT_MAX) {
        return false;
    }

    if ((config->instance == SPI1) && (config->hardware_chip_select == 1U)) {
        return false;
    }

    return true;
}

static bool hal_spi_config_is_valid(const hal_spi_config_t *config)
{
    if (config == NULL) {
        return false;
    }

    if (!hal_spi_is_instance(config->instance) ||
        !hal_spi_bits_per_word_is_valid(config->bits_per_word) ||
        !hal_spi_frame_format_is_valid(config->frame_format) ||
        !hal_spi_endian_is_valid(config->tx_endian) ||
        !hal_spi_endian_is_valid(config->rx_endian) ||
        !hal_spi_bool_field_is_valid((uint32_t)config->clock_polarity) ||
        !hal_spi_bool_field_is_valid((uint32_t)config->clock_phase) ||
        !hal_spi_bool_field_is_valid((uint32_t)config->hardware_cs_active_level) ||
        !hal_spi_interval_config_is_valid(config) ||
        !hal_spi_hardware_chip_select_is_valid(config) ||
        (config->command_bits > HAL_SPI_COMMAND_BITS_MAX) ||
        (config->tx_threshold > HAL_SPI_FIFO_THRESHOLD_MAX) ||
        (config->rx_threshold > HAL_SPI_FIFO_THRESHOLD_MAX)) {
        return false;
    }

    if ((config->frame_format == HAL_SPI_FRAME_FORMAT_SSP) &&
        (config->bits_per_word == HAL_SPI_BITS_PER_WORD_MIN)) {
        return false;
    }

    if (config->continue_on_tx_underrun &&
        (config->frame_format == HAL_SPI_FRAME_FORMAT_SSP)) {
        return false;
    }

    return true;
}

static void hal_spi_default_callback(hal_spi_handle_t *handle, void *user_data)
{
    (void)handle;
    (void)user_data;
}

static void hal_spi_default_callbacks_init(hal_spi_handle_t *handle)
{
    if (handle->tx_ready_callback == NULL) {
        handle->tx_ready_callback = hal_spi_default_callback;
    }
    if (handle->rx_ready_callback == NULL) {
        handle->rx_ready_callback = hal_spi_default_callback;
    }
    if (handle->error_callback == NULL) {
        handle->error_callback = hal_spi_default_callback;
    }
    if (handle->end_callback == NULL) {
        handle->end_callback = hal_spi_default_callback;
    }
}

static void hal_spi_record_hw_error(hal_spi_handle_t *handle, uint32_t status)
{
    uint32_t error_code = HAL_SPI_ERROR_NONE;

    if ((status & (uint32_t)HAL_SPI_STATUS_TX_UNDERRUN) != 0U) {
        error_code |= HAL_SPI_ERROR_TX_UNDERRUN;
    }
    if ((status & (uint32_t)HAL_SPI_STATUS_RX_OVERRUN) != 0U) {
        error_code |= HAL_SPI_ERROR_RX_OVERRUN;
    }

    if (error_code != HAL_SPI_ERROR_NONE) {
        handle->error_code |= error_code;
    }
}

static error_code_t hal_spi_calc_clock_divider(
    uint32_t module_clock_hz,
    uint32_t clock_hz,
    uint32_t *divider_out,
    uint32_t *actual_clock_hz_out)
{
    uint64_t denominator;
    uint64_t divider_plus_one;
    uint32_t actual_clock_hz;

    if ((module_clock_hz == 0U) || (clock_hz == 0U) ||
        (divider_out == NULL) || (actual_clock_hz_out == NULL)) {
        return IM_ERR_INVALID_PARAM;
    }

    denominator = 2ULL * (uint64_t)clock_hz;
    divider_plus_one = ((uint64_t)module_clock_hz + denominator - 1ULL) / denominator;
    if (divider_plus_one == 0U) {
        divider_plus_one = 1U;
    }
    if (divider_plus_one > ((uint64_t)HAL_SPI_CLOCK_DIVIDER_MAX + 1ULL)) {
        divider_plus_one = (uint64_t)HAL_SPI_CLOCK_DIVIDER_MAX + 1ULL;
    }

    actual_clock_hz = module_clock_hz / (2U * (uint32_t)divider_plus_one);

    *divider_out = (uint32_t)divider_plus_one - 1U;
    *actual_clock_hz_out = actual_clock_hz;
    return IM_OK;
}

static error_code_t hal_spi_module_clock_enable(hal_spi_handle_t *handle)
{
    const hal_spi_clock_resource_t *resource;
    hal_cpm_id_t parent;
    hal_cpm_id_t previous_parent;
    uint32_t module_clock_hz;
    uint32_t previous_clock_hz;
    uint32_t requested_clock_hz;
    error_code_t ret;

    resource = hal_spi_clock_resource_get(handle->instance);
    if (resource == NULL) {
        return IM_ERR_INVALID_PARAM;
    }

    parent = (handle->config.module_clock_parent != 0) ?
             handle->config.module_clock_parent : resource->parent;
    requested_clock_hz = (handle->config.module_clock_hz != 0U) ?
                         handle->config.module_clock_hz : HAL_SPI_MODULE_CLOCK_HZ;

    handle->config.module_clock_parent = parent;
    handle->config.module_clock_hz = requested_clock_hz;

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
        IM_LOGW("hal_spi: module clock read-back failed, assume %u Hz\n",
                (unsigned int)requested_clock_hz);
        module_clock_hz = requested_clock_hz;
    }
    handle->module_clock_hz = module_clock_hz;
    return IM_OK;
}

static error_code_t hal_spi_module_clock_disable(hal_spi_handle_t *handle)
{
    const hal_spi_clock_resource_t *resource;
    error_code_t first_ret = IM_OK;
    error_code_t ret;

    resource = hal_spi_clock_resource_get(handle->instance);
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

    handle->module_clock_hz = 0U;
    return first_ret;
}

static void hal_spi_fifo_flush_and_clear(spi_regs_t *spix)
{
    ll_spi_set_tflush(spix);
    ll_spi_set_rflush(spix);
    ll_spi_clear_tundr(spix);
    ll_spi_clear_rover(spix);
    ll_spi_clear_end(spix);
}

static void hal_spi_config_reset_hw(spi_regs_t *spix)
{
    ll_spi_disable(spix);
    ll_spi_disable_end_intr(spix);
    ll_spi_disable_tie(spix);
    ll_spi_disable_rie(spix);
    ll_spi_disable_teie(spix);
    ll_spi_disable_reie(spix);

    ll_spi_enable_eaclrun(spix);
    ll_spi_set_new_tfmode(spix);
    ll_spi_disable_rfine(spix);
    ll_spi_enable_rfinc(spix);
    ll_spi_disable_rcnt(spix);
    ll_spi_disable_sen_rff(spix);
    ll_spi_disable_sen_tff(spix);
    hal_spi_fifo_flush_and_clear(spix);
}

static void hal_spi_apply_irq_threshold_gate(hal_spi_handle_t *handle)
{
    if ((handle->irq_enable_mask & (uint32_t)HAL_SPI_IRQ_TX_THRESHOLD) != 0U) {
        ll_spi_enable_tie(handle->instance);
    } else {
        ll_spi_disable_tie(handle->instance);
    }

    if ((handle->irq_enable_mask & (uint32_t)HAL_SPI_IRQ_RX_THRESHOLD) != 0U) {
        ll_spi_enable_rie(handle->instance);
    } else {
        ll_spi_disable_rie(handle->instance);
    }
}

static void hal_spi_config_cr0(spi_regs_t *spix, const hal_spi_config_t *config)
{
    ll_spi_set_txendian(spix, (uint32_t)config->tx_endian);
    ll_spi_set_rxendian(spix, (uint32_t)config->rx_endian);
    if (config->loopback) {
        ll_spi_enable_loop(spix);
    } else {
        ll_spi_disable_loop(spix);
    }

    if (config->hardware_chip_select != HAL_SPI_HARDWARE_CHIP_SELECT_NONE) {
        ll_spi_set_fsel(spix, config->hardware_chip_select);
    } else {
        ll_spi_set_fsel(spix, 0U);
    }
    ll_spi_enable_receive(spix);
}

static void hal_spi_config_cr1_timing(spi_regs_t *spix, const hal_spi_config_t *config)
{
    if (config->hardware_chip_select != HAL_SPI_HARDWARE_CHIP_SELECT_NONE) {
        ll_spi_set_frmhl(spix,
                         (uint32_t)config->hardware_cs_active_level << config->hardware_chip_select);
    }
    ll_spi_set_tfvck(spix, 0U);
    ll_spi_set_tckfi(spix, 0U);
    ll_spi_set_gpc_normal(spix);
}

static void hal_spi_config_interval(spi_regs_t *spix, const hal_spi_config_t *config)
{
    if (config->interval_enable) {
        ll_spi_set_cntclk(spix, config->interval_count_32k ? 1U : 0U);
        ll_spi_set_ivltm(spix, config->interval_time);
        ll_spi_set_icc(spix, config->interval_frame_count);
        if (config->interval_keep_cs) {
            ll_spi_enable_itfrm(spix);
        } else {
            ll_spi_disable_itfrm(spix);
        }
    } else {
        ll_spi_disable_itfrm(spix);
        ll_spi_set_cntclk(spix, 0U);
        ll_spi_set_ivltm(spix, 0U);
        ll_spi_set_icc(spix, 0U);
    }
}

static void hal_spi_config_cr1_transfer(spi_regs_t *spix, const hal_spi_config_t *config)
{
    if (config->continue_on_tx_underrun) {
        ll_spi_enable_unfin(spix);
    } else {
        ll_spi_disable_unfin(spix);
    }
    ll_spi_set_fmat(spix, (uint32_t)config->frame_format);
    ll_spi_set_ttrg(spix, config->tx_threshold);
    ll_spi_set_mcom(spix, hal_spi_effective_command_bits(config->command_bits) - 1U);
    ll_spi_set_rtrg(spix, config->rx_threshold);
    ll_spi_set_flen(spix, config->bits_per_word - 2U);
    ll_spi_set_pha_value(spix, (uint32_t)config->clock_phase);
    ll_spi_set_pol_value(spix, (uint32_t)config->clock_polarity);
}

static error_code_t hal_spi_config_hw(hal_spi_handle_t *handle, const hal_spi_config_t *config)
{
    spi_regs_t *spix = config->instance;
    uint32_t divider;
    uint32_t actual_clock_hz;
    error_code_t ret;

    ret = hal_spi_calc_clock_divider(handle->module_clock_hz,
                                     hal_spi_effective_clock_hz(config->clock_hz),
                                     &divider,
                                     &actual_clock_hz);
    if (ret != IM_OK) {
        return ret;
    }

    hal_spi_config_reset_hw(spix);
    hal_spi_config_cr0(spix, config);
    hal_spi_config_cr1_timing(spix, config);
    hal_spi_config_interval(spix, config);
    hal_spi_config_cr1_transfer(spix, config);
    ll_spi_set_cgv(spix, divider);

    handle->actual_clock_hz = actual_clock_hz;
    return IM_OK;
}

void hal_spi_config_struct_init(hal_spi_config_t *config)
{
    IM_HAL_PARAM_CHECK_RETURN_VOID(config != NULL);

    (void)memset(config, 0, sizeof(*config));
    config->instance = SPI0;
    config->clock_hz = HAL_SPI_DEFAULT_CLOCK_HZ;
    config->bits_per_word = 8U;
    config->command_bits = HAL_SPI_COMMAND_BITS_DEFAULT;
    config->frame_format = HAL_SPI_FRAME_FORMAT_SPI;
    config->clock_polarity = HAL_SPI_CLOCK_POLARITY_LOW;
    config->clock_phase = HAL_SPI_CLOCK_PHASE_FIRST_EDGE;
    config->tx_endian = HAL_SPI_ENDIAN_MSB_FIRST;
    config->rx_endian = HAL_SPI_ENDIAN_MSB_FIRST;
    config->hardware_chip_select = 0U;
    config->hardware_cs_active_level = HAL_SPI_CS_ACTIVE_LOW;
    config->continue_on_tx_underrun = false;
    config->interval_enable = false;
    config->interval_count_32k = false;
    config->interval_keep_cs = false;
    config->interval_time = 0U;
    config->interval_frame_count = 0U;
    config->loopback = false;
    config->tx_threshold = 1U;
    config->rx_threshold = 1U;
}

error_code_t hal_spi_init(hal_spi_handle_t *handle, const hal_spi_config_t *config)
{
    error_code_t ret;

    IM_HAL_PARAM_CHECK_RETURN(handle != NULL, IM_ERR_INVALID_PARAM);
    IM_HAL_PARAM_CHECK_RETURN(hal_spi_config_is_valid(config), IM_ERR_INVALID_PARAM);

    (void)memset(handle, 0, sizeof(*handle));
    handle->instance = config->instance;
    handle->config = *config;
    handle->config.clock_hz = hal_spi_effective_clock_hz(config->clock_hz);

    ret = hal_spi_module_clock_enable(handle);
    if (ret != IM_OK) {
        (void)memset(handle, 0, sizeof(*handle));
        return ret;
    }

    ret = hal_spi_config_hw(handle, &handle->config);
    if (ret != IM_OK) {
        (void)hal_spi_module_clock_disable(handle);
        (void)memset(handle, 0, sizeof(*handle));
        return ret;
    }

    handle->error_code = HAL_SPI_ERROR_NONE;
    hal_spi_default_callbacks_init(handle);
    handle->is_initialized = true;
    return IM_OK;
}

error_code_t hal_spi_deinit(hal_spi_handle_t *handle)
{
    error_code_t ret;

    IM_HAL_PARAM_CHECK_RETURN(hal_spi_handle_is_valid(handle), IM_ERR_INVALID_PARAM);

    (void)hal_spi_irq_config(handle, 0U);
    (void)hal_spi_dma_request_config(handle, 0U);
    ll_spi_disable(handle->instance);
    hal_spi_fifo_flush_and_clear(handle->instance);
    handle->error_code = HAL_SPI_ERROR_NONE;
    handle->is_initialized = false;
    ret = hal_spi_module_clock_disable(handle);
    return ret;
}

error_code_t hal_spi_enable(hal_spi_handle_t *handle)
{
    IM_HAL_PARAM_CHECK_RETURN(hal_spi_handle_is_valid(handle), IM_ERR_INVALID_PARAM);

    ll_spi_enable(handle->instance);
    return IM_OK;
}

error_code_t hal_spi_disable(hal_spi_handle_t *handle)
{
    IM_HAL_PARAM_CHECK_RETURN(hal_spi_handle_is_valid(handle), IM_ERR_INVALID_PARAM);

    ll_spi_disable(handle->instance);
    return IM_OK;
}

error_code_t hal_spi_set_clock(hal_spi_handle_t *handle, uint32_t clock_hz)
{
    uint32_t divider;
    uint32_t module_clock_hz;
    uint32_t actual_clock_hz;
    error_code_t ret;

    IM_HAL_PARAM_CHECK_RETURN(hal_spi_handle_is_valid(handle), IM_ERR_INVALID_PARAM);
    IM_HAL_PARAM_CHECK_RETURN(clock_hz != 0U, IM_ERR_INVALID_PARAM);

    if (ll_spi_is_enabled(handle->instance)) {
        return IM_ERR_BUSY;
    }

    module_clock_hz = handle->module_clock_hz;
    if (module_clock_hz == 0U) {
        return IM_ERR_NOT_READY;
    }

    ret = hal_spi_calc_clock_divider(module_clock_hz,
                                     clock_hz,
                                     &divider,
                                     &actual_clock_hz);
    if (ret != IM_OK) {
        return ret;
    }

    ll_spi_set_cgv(handle->instance, divider);
    handle->module_clock_hz = module_clock_hz;
    handle->actual_clock_hz = actual_clock_hz;

    handle->config.clock_hz = clock_hz;
    return IM_OK;
}

error_code_t hal_spi_fifo_flush(hal_spi_handle_t *handle)
{
    IM_HAL_PARAM_CHECK_RETURN(hal_spi_handle_is_valid(handle), IM_ERR_INVALID_PARAM);

    hal_spi_fifo_flush_and_clear(handle->instance);
    return IM_OK;
}

error_code_t hal_spi_fifo_write(hal_spi_handle_t *handle, uint32_t data)
{
    IM_HAL_PARAM_CHECK_RETURN(hal_spi_handle_is_valid(handle), IM_ERR_INVALID_PARAM);

    if (ll_spi_is_tx_fifo_full(handle->instance)) {
        return IM_ERR_BUSY;
    }

    ll_spi_write_data(handle->instance, data);
    return IM_OK;
}

error_code_t hal_spi_fifo_read(hal_spi_handle_t *handle, uint32_t *data_out)
{
    IM_HAL_PARAM_CHECK_RETURN(hal_spi_handle_is_valid(handle), IM_ERR_INVALID_PARAM);
    IM_HAL_PARAM_CHECK_RETURN(data_out != NULL, IM_ERR_INVALID_PARAM);

    if (ll_spi_is_rx_fifo_empty(handle->instance)) {
        return IM_ERR_NOT_READY;
    }

    *data_out = ll_spi_read_data(handle->instance);
    return IM_OK;
}

error_code_t hal_spi_fifo_level_get(const hal_spi_handle_t *handle,
                                    hal_spi_fifo_level_t *level_out)
{
    uint32_t tx_count;

    IM_HAL_PARAM_CHECK_RETURN(hal_spi_handle_is_valid(handle), IM_ERR_INVALID_PARAM);
    IM_HAL_PARAM_CHECK_RETURN(level_out != NULL, IM_ERR_INVALID_PARAM);

    tx_count = ll_spi_get_tfifo_num(handle->instance);
    level_out->tx_count = tx_count;
    level_out->rx_count = ll_spi_get_rfifo_num(handle->instance);
    level_out->tx_space = (tx_count < HAL_SPI_FIFO_DEPTH) ?
                          (HAL_SPI_FIFO_DEPTH - tx_count) : 0U;
    return IM_OK;
}

error_code_t hal_spi_threshold_config(hal_spi_handle_t *handle,
                                      uint32_t tx_threshold,
                                      uint32_t rx_threshold)
{
    IM_HAL_PARAM_CHECK_RETURN(hal_spi_handle_is_valid(handle), IM_ERR_INVALID_PARAM);
    IM_HAL_PARAM_CHECK_RETURN(tx_threshold <= HAL_SPI_FIFO_THRESHOLD_MAX,
                              IM_ERR_INVALID_PARAM);
    IM_HAL_PARAM_CHECK_RETURN(rx_threshold <= HAL_SPI_FIFO_THRESHOLD_MAX,
                              IM_ERR_INVALID_PARAM);

    ll_spi_set_ttrg(handle->instance, tx_threshold);
    ll_spi_set_rtrg(handle->instance, rx_threshold);
    handle->config.tx_threshold = tx_threshold;
    handle->config.rx_threshold = rx_threshold;
    return IM_OK;
}

error_code_t hal_spi_receive_count_config(hal_spi_handle_t *handle, uint32_t frame_count)
{
    IM_HAL_PARAM_CHECK_RETURN(hal_spi_handle_is_valid(handle), IM_ERR_INVALID_PARAM);
    IM_HAL_PARAM_CHECK_RETURN(frame_count <= HAL_SPI_RECEIVE_COUNT_MAX, IM_ERR_INVALID_PARAM);
    ll_spi_set_rcnt(handle->instance, frame_count);
    if (frame_count == 0U) {
        ll_spi_disable_rcnt(handle->instance);
    } else {
        ll_spi_enable_rcnt(handle->instance);
    }
    return IM_OK;
}

error_code_t hal_spi_status_get(const hal_spi_handle_t *handle, uint32_t *status_out)
{
    uint32_t raw_status;
    uint32_t status = 0U;

    IM_HAL_PARAM_CHECK_RETURN(hal_spi_handle_is_valid(handle), IM_ERR_INVALID_PARAM);
    IM_HAL_PARAM_CHECK_RETURN(status_out != NULL, IM_ERR_INVALID_PARAM);

    raw_status = ll_spi_status_raw_get(handle->instance);

    if ((raw_status & SSISR_TFHE_MASK) != 0U) {
        status |= (uint32_t)HAL_SPI_STATUS_TX_HALF_EMPTY;
    }
    if ((raw_status & SSISR_RFHF_MASK) != 0U) {
        status |= (uint32_t)HAL_SPI_STATUS_RX_HALF_FULL;
    }
    if ((raw_status & SSISR_TUNDR_MASK) != 0U) {
        status |= (uint32_t)HAL_SPI_STATUS_TX_UNDERRUN;
    }
    if ((raw_status & SSISR_ROVER_MASK) != 0U) {
        status |= (uint32_t)HAL_SPI_STATUS_RX_OVERRUN;
    }
    if ((raw_status & SSISR_END_MASK) != 0U) {
        status |= (uint32_t)HAL_SPI_STATUS_END;
    }
    if ((raw_status & SSISR_BUSY_MASK) != 0U) {
        status |= (uint32_t)HAL_SPI_STATUS_BUSY;
    }
    if ((raw_status & SSISR_TFF_MASK) != 0U) {
        status |= (uint32_t)HAL_SPI_STATUS_TX_FULL;
    }
    if ((raw_status & SSISR_RFE_MASK) != 0U) {
        status |= (uint32_t)HAL_SPI_STATUS_RX_EMPTY;
    }

    *status_out = status;
    return IM_OK;
}

error_code_t hal_spi_status_clear(hal_spi_handle_t *handle, uint32_t status_mask)
{
    IM_HAL_PARAM_CHECK_RETURN(hal_spi_handle_is_valid(handle), IM_ERR_INVALID_PARAM);

    if ((status_mask & (uint32_t)HAL_SPI_STATUS_TX_UNDERRUN) != 0U) {
        ll_spi_clear_tundr(handle->instance);
    }
    if ((status_mask & (uint32_t)HAL_SPI_STATUS_RX_OVERRUN) != 0U) {
        ll_spi_clear_rover(handle->instance);
    }
    if ((status_mask & (uint32_t)HAL_SPI_STATUS_END) != 0U) {
        ll_spi_clear_end(handle->instance);
    }

    return IM_OK;
}

error_code_t hal_spi_irq_config(hal_spi_handle_t *handle, uint32_t irq_enable_mask)
{
    IM_HAL_PARAM_CHECK_RETURN(hal_spi_handle_is_valid(handle), IM_ERR_INVALID_PARAM);
    IM_HAL_PARAM_CHECK_RETURN((irq_enable_mask & ~HAL_SPI_IRQ_VALID_MASK) == 0U,
                              IM_ERR_INVALID_PARAM);

    handle->irq_enable_mask = irq_enable_mask;
    hal_spi_apply_irq_threshold_gate(handle);

    if ((irq_enable_mask & (uint32_t)HAL_SPI_IRQ_TX_UNDERRUN) != 0U) {
        ll_spi_enable_teie(handle->instance);
    } else {
        ll_spi_disable_teie(handle->instance);
    }

    if ((irq_enable_mask & (uint32_t)HAL_SPI_IRQ_RX_OVERRUN) != 0U) {
        ll_spi_enable_reie(handle->instance);
    } else {
        ll_spi_disable_reie(handle->instance);
    }

    if ((irq_enable_mask & (uint32_t)HAL_SPI_IRQ_END) != 0U) {
        ll_spi_enable_end_intr(handle->instance);
    } else {
        ll_spi_disable_end_intr(handle->instance);
    }

    return IM_OK;
}

error_code_t hal_spi_dma_request_config(hal_spi_handle_t *handle, uint32_t request_mask)
{
    IM_HAL_PARAM_CHECK_RETURN(hal_spi_handle_is_valid(handle), IM_ERR_INVALID_PARAM);
    IM_HAL_PARAM_CHECK_RETURN((request_mask & ~HAL_SPI_DMA_REQUEST_VALID_MASK) == 0U,
                              IM_ERR_INVALID_PARAM);

    handle->dma_request_mask = request_mask;

    return IM_OK;
}

error_code_t hal_spi_dma_request_get(const hal_spi_handle_t *handle,
                                     uint32_t direction,
                                     hal_dma_request_t *request_out)
{
    hal_dma_request_t request;

    IM_HAL_PARAM_CHECK_RETURN(hal_spi_handle_is_valid(handle), IM_ERR_INVALID_PARAM);
    IM_HAL_PARAM_CHECK_RETURN(request_out != NULL, IM_ERR_INVALID_PARAM);
    IM_HAL_PARAM_CHECK_RETURN((direction == (uint32_t)HAL_SPI_DMA_REQUEST_TX) ||
                              (direction == (uint32_t)HAL_SPI_DMA_REQUEST_RX),
                              IM_ERR_INVALID_PARAM);

    if (handle->instance == SPI0) {
        request = (direction == (uint32_t)HAL_SPI_DMA_REQUEST_TX) ?
                  HAL_DMA_REQUEST_SSI0_TX : HAL_DMA_REQUEST_SSI0_RX;
    } else if (handle->instance == SPI1) {
        request = (direction == (uint32_t)HAL_SPI_DMA_REQUEST_TX) ?
                  HAL_DMA_REQUEST_SSI1_TX : HAL_DMA_REQUEST_SSI1_RX;
    } else {
        return IM_ERR_UNSUPPORTED;
    }

    *request_out = request;
    return IM_OK;
}

error_code_t hal_spi_callback_register(hal_spi_handle_t *handle,
                                       hal_spi_callback_id_t callback_id,
                                       hal_spi_callback_t callback)
{
    IM_HAL_PARAM_CHECK_RETURN(hal_spi_handle_is_valid(handle), IM_ERR_INVALID_PARAM);

    switch (callback_id) {
    case HAL_SPI_CALLBACK_TX_READY:
        handle->tx_ready_callback = (callback != NULL) ?
            callback : hal_spi_default_callback;
        break;
    case HAL_SPI_CALLBACK_RX_READY:
        handle->rx_ready_callback = (callback != NULL) ?
            callback : hal_spi_default_callback;
        break;
    case HAL_SPI_CALLBACK_ERROR:
        handle->error_callback = (callback != NULL) ?
            callback : hal_spi_default_callback;
        break;
    case HAL_SPI_CALLBACK_END:
        handle->end_callback = (callback != NULL) ?
            callback : hal_spi_default_callback;
        break;
    default:
        return IM_ERR_INVALID_PARAM;
    }

    return IM_OK;
}

error_code_t hal_spi_user_data_set(hal_spi_handle_t *handle, void *user_data)
{
    IM_HAL_PARAM_CHECK_RETURN(hal_spi_handle_is_valid(handle), IM_ERR_INVALID_PARAM);

    handle->user_data = user_data;
    return IM_OK;
}

error_code_t hal_spi_tx_dma_address_get(const hal_spi_handle_t *handle, uintptr_t *address_out)
{
    IM_HAL_PARAM_CHECK_RETURN(hal_spi_handle_is_valid(handle), IM_ERR_INVALID_PARAM);
    IM_HAL_PARAM_CHECK_RETURN(address_out != NULL, IM_ERR_INVALID_PARAM);

    *address_out = (uintptr_t)&handle->instance->ssidr;
    return IM_OK;
}

error_code_t hal_spi_rx_dma_address_get(const hal_spi_handle_t *handle, uintptr_t *address_out)
{
    IM_HAL_PARAM_CHECK_RETURN(hal_spi_handle_is_valid(handle), IM_ERR_INVALID_PARAM);
    IM_HAL_PARAM_CHECK_RETURN(address_out != NULL, IM_ERR_INVALID_PARAM);

    *address_out = (uintptr_t)&handle->instance->ssidr;
    return IM_OK;
}

error_code_t hal_spi_regs_dump(const hal_spi_handle_t *handle)
{
#if (CONFIG_SDK_ENABLE_DEBUG_HELPERS) && (CONFIG_SPI_ENABLE_DEBUG_HELPERS)
    const char *name;
    spi_regs_t *spix;

    IM_HAL_PARAM_CHECK_RETURN(hal_spi_handle_is_valid(handle), IM_ERR_INVALID_PARAM);

    spix = handle->instance;
    name = (spix == SPI0) ? "SPI0" : "SPI1";

    IM_LOGI("%s register dump begin", name);
    IM_LOGI("%s addr: 0x%08x", name, (unsigned int)(uintptr_t)spix);
    hal_spi_dump_reg(name, 0x004U, "SSICR0", spix->ssicr0);
    hal_spi_dump_reg(name, 0x008U, "SSICR1", spix->ssicr1);
    hal_spi_dump_reg(name, 0x00CU, "SSISR", spix->ssisr);
    hal_spi_dump_reg(name, 0x010U, "SSIITR", spix->ssiitr);
    hal_spi_dump_reg(name, 0x014U, "SSIICR", spix->ssiicr);
    hal_spi_dump_reg(name, 0x018U, "SSIGR", spix->ssigr);
    hal_spi_dump_reg(name, 0x01CU, "SSIRCNT", spix->ssircnt);
    hal_spi_dump_reg(name, 0x020U, "SSITEN", spix->ssiten);
    hal_spi_dump_reg(name, 0x028U, "SSITCNT", spix->ssitcnt);
    IM_LOGI("%s register dump end", name);
    return IM_OK;
#else
    (void)handle;
    return IM_ERR_UNSUPPORTED;
#endif
}

void hal_spi_irq_handler(hal_spi_handle_t *handle)
{
    uint32_t status;
    uint32_t error_status = 0U;

    if (hal_spi_handle_is_valid(handle) == false) {
        return;
    }

    if (hal_spi_status_get(handle, &status) != IM_OK) {
        return;
    }

    if (((status & (uint32_t)HAL_SPI_STATUS_TX_UNDERRUN) != 0U) &&
        ((handle->irq_enable_mask & (uint32_t)HAL_SPI_IRQ_TX_UNDERRUN) != 0U)) {
        error_status |= (uint32_t)HAL_SPI_STATUS_TX_UNDERRUN;
    }
    if (((status & (uint32_t)HAL_SPI_STATUS_RX_OVERRUN) != 0U) &&
        ((handle->irq_enable_mask & (uint32_t)HAL_SPI_IRQ_RX_OVERRUN) != 0U)) {
        error_status |= (uint32_t)HAL_SPI_STATUS_RX_OVERRUN;
    }
    if (error_status != 0U) {
        hal_spi_record_hw_error(handle, error_status);
        (void)hal_spi_status_clear(handle, error_status);
        if (handle->error_callback != NULL) {
            handle->error_callback(handle, handle->user_data);
        }
    }

    if (((status & (uint32_t)HAL_SPI_STATUS_RX_HALF_FULL) != 0U) &&
        ((handle->irq_enable_mask & (uint32_t)HAL_SPI_IRQ_RX_THRESHOLD) != 0U) &&
        (handle->rx_ready_callback != NULL)) {
        handle->rx_ready_callback(handle, handle->user_data);
    }

    if (((status & (uint32_t)HAL_SPI_STATUS_TX_HALF_EMPTY) != 0U) &&
        ((handle->irq_enable_mask & (uint32_t)HAL_SPI_IRQ_TX_THRESHOLD) != 0U) &&
        (handle->tx_ready_callback != NULL)) {
        handle->tx_ready_callback(handle, handle->user_data);
    }

    if (((status & (uint32_t)HAL_SPI_STATUS_END) != 0U) &&
        ((handle->irq_enable_mask & (uint32_t)HAL_SPI_IRQ_END) != 0U) &&
        (ll_spi_get_end_intr_status(handle->instance) != 0U)) {
        (void)hal_spi_status_clear(handle, (uint32_t)HAL_SPI_STATUS_END);
        if (handle->end_callback != NULL) {
            handle->end_callback(handle, handle->user_data);
        }
    }
}
