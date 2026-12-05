#include "hal_aic.h"

#include "hal_cpm.h"
#include "im_check.h"
#include "im_config.h"
#include "im_log.h"
#include "im_time.h"

#define HAL_AIC_CAPTURE_FIFO_FLUSH_TIMEOUT_US (10000U)
#define HAL_AIC_MCLK_MULTIPLIER (256U)
#define HAL_AIC_DEFAULT_SAMPLE_RATE_HZ (48000U)
#define HAL_AIC_I2S_CLOCK_PARENT (HAL_CPM_ID_CLK_SCLK_A)

static bool hal_aic_handle_is_valid(const hal_aic_handle_t *haic)
{
    return (haic != NULL) && ll_aic_is_instance(haic->instance);
}

static bool hal_aic_wire_mode_is_valid(hal_aic_wire_mode_t wire_mode)
{
    return (uint32_t)wire_mode <= (uint32_t)HAL_AIC_WIRE_MODE_6;
}

static bool hal_aic_codec_source_is_valid(hal_aic_codec_source_t codec)
{
    return (uint32_t)codec <= (uint32_t)HAL_AIC_CODEC_INTERNAL;
}

static bool hal_aic_clock_role_is_valid(hal_aic_clock_role_t role)
{
    return (uint32_t)role <= (uint32_t)HAL_AIC_CLOCK_MASTER;
}

static bool hal_aic_format_is_valid(hal_aic_format_t format)
{
    return (uint32_t)format <= (uint32_t)HAL_AIC_FORMAT_MSB_JUSTIFIED;
}

static bool hal_aic_sample_width_is_valid(hal_aic_sample_width_t sample_width)
{
    return (uint32_t)sample_width <= (uint32_t)HAL_AIC_SAMPLE_WIDTH_24;
}

static bool hal_aic_sample_signedness_is_valid(hal_aic_sample_signedness_t signedness)
{
    return (uint32_t)signedness <= (uint32_t)HAL_AIC_SAMPLE_UNSIGNED;
}

static bool hal_aic_channel_order_is_valid(hal_aic_channel_order_t channel_order)
{
    return (uint32_t)channel_order <=
           (uint32_t)HAL_AIC_CHANNEL_ORDER_RIGHT_FIRST;
}

static bool hal_aic_underrun_output_is_valid(hal_aic_underrun_output_t underrun_output)
{
    return (uint32_t)underrun_output <=
           (uint32_t)HAL_AIC_UNDERRUN_OUTPUT_LAST_SAMPLE;
}

static bool hal_aic_capture_channel_is_valid(hal_aic_capture_channel_t channel)
{
    return (uint32_t)channel <= (uint32_t)HAL_AIC_CAPTURE_LEFT;
}

static bool hal_aic_endian_is_valid(hal_aic_endian_t endian)
{
    return (uint32_t)endian <= (uint32_t)HAL_AIC_ENDIAN_BIG;
}

static bool hal_aic_stream_is_valid(hal_aic_stream_t stream)
{
    return (stream == HAL_AIC_STREAM_PLAYBACK) ||
           (stream == HAL_AIC_STREAM_CAPTURE) ||
           (stream == HAL_AIC_STREAM_LOOP);
}

static bool hal_aic_transfer_mode_is_valid(hal_aic_transfer_mode_t mode)
{
    return (uint32_t)mode <= (uint32_t)HAL_AIC_TRANSFER_DMA;
}

static bool hal_aic_fifo_threshold_is_valid(hal_aic_stream_t stream,
                                            uint8_t threshold)
{
    if ((threshold & 1U) != 0U) {
        return false;
    }

    switch (stream) {
    case HAL_AIC_STREAM_PLAYBACK:
        return threshold <= 62U;
    case HAL_AIC_STREAM_CAPTURE:
        return (threshold >= 2U) && (threshold <= 64U);
    case HAL_AIC_STREAM_LOOP:
        return (threshold >= 2U) && (threshold <= 32U);
    default:
        return false;
    }
}

static bool hal_aic_connection_config_is_valid(const hal_aic_connection_config_t *config)
{
    if ((config == NULL) ||
        !hal_aic_wire_mode_is_valid(config->wire_mode) ||
        !hal_aic_codec_source_is_valid(config->playback_codec) ||
        !hal_aic_codec_source_is_valid(config->capture_codec) ||
        !hal_aic_clock_role_is_valid(config->playback_clock_role) ||
        !hal_aic_clock_role_is_valid(config->capture_clock_role)) {
        return false;
    }

    if ((config->playback_codec == HAL_AIC_CODEC_INTERNAL) &&
        (config->playback_clock_role != HAL_AIC_CLOCK_SLAVE)) {
        return false;
    }
    if ((config->capture_codec == HAL_AIC_CODEC_INTERNAL) &&
        (config->capture_clock_role != HAL_AIC_CLOCK_SLAVE)) {
        return false;
    }
    if ((config->wire_mode == HAL_AIC_WIRE_MODE_6) &&
        ((config->playback_codec != HAL_AIC_CODEC_EXTERNAL) ||
         (config->capture_codec != HAL_AIC_CODEC_EXTERNAL))) {
        return false;
    }
    if ((config->wire_mode == HAL_AIC_WIRE_MODE_4) &&
        (config->playback_clock_role != config->capture_clock_role)) {
        /*
         * A 4-wire connection uses the TX clock source. External TX may own
         * that shared clock while internal RX remains a clock slave.
         */
        const bool tx_owns_shared_clock =
            (config->playback_codec == HAL_AIC_CODEC_EXTERNAL) &&
            (config->capture_codec == HAL_AIC_CODEC_INTERNAL) &&
            (config->playback_clock_role == HAL_AIC_CLOCK_MASTER) &&
            (config->capture_clock_role == HAL_AIC_CLOCK_SLAVE);

        if (!tx_owns_shared_clock) {
            return false;
        }
    }

    return true;
}

static bool hal_aic_playback_config_is_valid(const hal_aic_playback_config_t *config)
{
    if ((config == NULL) ||
        !hal_aic_sample_width_is_valid(config->sample_width) ||
        !hal_aic_channel_order_is_valid(config->channel_order) ||
        !hal_aic_underrun_output_is_valid(config->underrun_output) ||
        ((config->channels != 1U) && (config->channels != 2U))) {
        return false;
    }

    if ((config->packed_16bit || config->endian_swap) &&
        (config->sample_width != HAL_AIC_SAMPLE_WIDTH_16)) {
        return false;
    }
    if (config->packed_lr_swap &&
        ((config->sample_width != HAL_AIC_SAMPLE_WIDTH_16) ||
         !config->packed_16bit || (config->channels != 2U))) {
        return false;
    }
    if ((config->channel_order == HAL_AIC_CHANNEL_ORDER_RIGHT_FIRST) &&
        (config->channels != 2U)) {
        return false;
    }

    return true;
}

static bool hal_aic_capture_config_is_valid(const hal_aic_capture_config_t *config)
{
    if ((config == NULL) ||
        !hal_aic_sample_width_is_valid(config->sample_width) ||
        !hal_aic_capture_channel_is_valid(config->channel) ||
        !hal_aic_endian_is_valid(config->endian)) {
        return false;
    }

    return !config->echo_cancellation ||
           (config->channel == HAL_AIC_CAPTURE_LEFT);
}

static void hal_aic_default_callback(hal_aic_handle_t *haic,
                                     uint32_t event_mask)
{
    (void)haic;
    (void)event_mask;
}

static void hal_aic_default_callbacks_init(hal_aic_handle_t *haic)
{
    if (haic->playback_callback == NULL) {
        haic->playback_callback = hal_aic_default_callback;
    }
    if (haic->capture_callback == NULL) {
        haic->capture_callback = hal_aic_default_callback;
    }
    if (haic->loop_callback == NULL) {
        haic->loop_callback = hal_aic_default_callback;
    }
}

static void hal_aic_local_functions_disable(aic_regs_t *aicx)
{
    ll_aic_disable_runtime_controls(aicx);
    ll_aic_disable(aicx);
}

static void hal_aic_fifo_errors_clear(aic_regs_t *aicx)
{
    ll_aic_clear_tx_underrun(aicx);
    ll_aic_clear_rx_overrun(aicx);
    ll_aic_clear_loop_fifo_overrun(aicx);
}

static void hal_aic_stream_request_disable(aic_regs_t *aicx,
                                           hal_aic_stream_t stream)
{
    switch (stream) {
    case HAL_AIC_STREAM_PLAYBACK:
        ll_aic_disable_tx_fifo_service_irq(aicx);
        ll_aic_disable_tx_dma(aicx);
        break;
    case HAL_AIC_STREAM_CAPTURE:
        ll_aic_disable_rx_fifo_service_irq(aicx);
        ll_aic_disable_rx_dma(aicx);
        break;
    case HAL_AIC_STREAM_LOOP:
        ll_aic_disable_loop_fifo_service_irq(aicx);
        ll_aic_disable_tx_loopback_dma(aicx);
        break;
    default:
        break;
    }
}

static void hal_aic_stream_enable(aic_regs_t *aicx,
                                  hal_aic_stream_t stream)
{
    switch (stream) {
    case HAL_AIC_STREAM_PLAYBACK:
        ll_aic_enable_playback(aicx);
        break;
    case HAL_AIC_STREAM_CAPTURE:
        ll_aic_enable_capture(aicx);
        break;
    case HAL_AIC_STREAM_LOOP:
        ll_aic_enable_tx_fifo_loopback(aicx);
        break;
    default:
        break;
    }
}

static void hal_aic_stream_disable(aic_regs_t *aicx,
                                   hal_aic_stream_t stream)
{
    switch (stream) {
    case HAL_AIC_STREAM_PLAYBACK:
        ll_aic_disable_playback(aicx);
        break;
    case HAL_AIC_STREAM_CAPTURE:
        ll_aic_disable_capture(aicx);
        break;
    case HAL_AIC_STREAM_LOOP:
        ll_aic_disable_tx_fifo_loopback(aicx);
        break;
    default:
        break;
    }
}

static void hal_aic_stream_request_enable(aic_regs_t *aicx,
                                          hal_aic_stream_t stream,
                                          hal_aic_transfer_mode_t mode)
{
    if (mode == HAL_AIC_TRANSFER_INTERRUPT) {
        switch (stream) {
        case HAL_AIC_STREAM_PLAYBACK:
            ll_aic_enable_tx_fifo_service_irq(aicx);
            break;
        case HAL_AIC_STREAM_CAPTURE:
            ll_aic_enable_rx_fifo_service_irq(aicx);
            break;
        case HAL_AIC_STREAM_LOOP:
            ll_aic_enable_loop_fifo_service_irq(aicx);
            break;
        default:
            break;
        }
    } else if (mode == HAL_AIC_TRANSFER_DMA) {
        switch (stream) {
        case HAL_AIC_STREAM_PLAYBACK:
            ll_aic_enable_tx_dma(aicx);
            break;
        case HAL_AIC_STREAM_CAPTURE:
            ll_aic_enable_rx_dma(aicx);
            break;
        case HAL_AIC_STREAM_LOOP:
            ll_aic_enable_tx_loopback_dma(aicx);
            break;
        default:
            break;
        }
    }
}

error_code_t hal_aic_handle_init(hal_aic_handle_t *haic,
                                 aic_regs_t *instance)
{
    hal_aic_handle_t default_handle = {0};

    IM_HAL_PARAM_CHECK_RETURN(haic != NULL, IM_ERR_INVALID_PARAM);
    IM_HAL_PARAM_CHECK_RETURN(ll_aic_is_instance(instance),
                              IM_ERR_INVALID_PARAM);

    *haic = default_handle;
    haic->instance = instance;
    haic->state = HAL_AIC_STATE_RESET;
    haic->error_code = HAL_AIC_ERROR_NONE;
    hal_aic_default_callbacks_init(haic);

    return IM_OK;
}

error_code_t hal_aic_internal_codec_reset_assert(hal_aic_handle_t *haic)
{
    IM_HAL_PARAM_CHECK_RETURN(hal_aic_handle_is_valid(haic),
                              IM_ERR_INVALID_PARAM);

    ll_aic_internal_codec_reset_assert(haic->instance);

    return IM_OK;
}

error_code_t hal_aic_internal_codec_reset_deassert(hal_aic_handle_t *haic)
{
    IM_HAL_PARAM_CHECK_RETURN(hal_aic_handle_is_valid(haic),
                              IM_ERR_INVALID_PARAM);

    ll_aic_internal_codec_reset_deassert(haic->instance);

    return IM_OK;
}

error_code_t hal_aic_init(hal_aic_handle_t *haic)
{
    error_code_t ret;

    IM_HAL_PARAM_CHECK_RETURN(hal_aic_handle_is_valid(haic),
                              IM_ERR_INVALID_PARAM);

    /* The AIC module clock must be running before any register access below. */
    ret = hal_cpm_clk_enable(HAL_CPM_ID_GATE_AIC);
    if (ret != IM_OK) {
        return ret;
    }
    haic->clock_enabled = true;

    hal_aic_local_functions_disable(haic->instance);
    hal_aic_fifo_errors_clear(haic->instance);

    haic->active_stream_mask = 0U;
    haic->error_code = HAL_AIC_ERROR_NONE;
    hal_aic_default_callbacks_init(haic);
    haic->state = HAL_AIC_STATE_READY;

    return IM_OK;
}

error_code_t hal_aic_deinit(hal_aic_handle_t *haic)
{
    IM_HAL_PARAM_CHECK_RETURN(hal_aic_handle_is_valid(haic),
                              IM_ERR_INVALID_PARAM);

    hal_aic_local_functions_disable(haic->instance);
    hal_aic_fifo_errors_clear(haic->instance);

    /* Drop the stream bookkeeping first: the release below is guarded by it. */
    haic->active_stream_mask = 0U;
    haic->error_code = HAL_AIC_ERROR_NONE;

    /* Release the clocks this handle holds so that init and deinit are paired;
     * hal_aic_clock_disable() also marks the handle uninitialized on success, so
     * a failed release keeps the previous state and deinit stays retryable. */
    return hal_aic_clock_disable(haic);
}

error_code_t hal_aic_configure_connection(hal_aic_handle_t *haic,
                                          const hal_aic_connection_config_t *config)
{
    IM_HAL_PARAM_CHECK_RETURN(hal_aic_handle_is_valid(haic),
                              IM_ERR_INVALID_PARAM);
    IM_HAL_PARAM_CHECK_RETURN(hal_aic_connection_config_is_valid(config),
                              IM_ERR_INVALID_PARAM);

    if (haic->state == HAL_AIC_STATE_RESET) {
        return IM_ERR_NOT_READY;
    }
    if (haic->active_stream_mask != 0U) {
        return IM_ERR_BUSY;
    }

    hal_aic_local_functions_disable(haic->instance);
    ll_aic_select_audio_unit(haic->instance);

    if (config->wire_mode == HAL_AIC_WIRE_MODE_6) {
        ll_aic_set_six_wire_mode(haic->instance);
    } else {
        ll_aic_set_four_wire_mode(haic->instance);
    }
    haic->shared_i2s_clock = (config->wire_mode == HAL_AIC_WIRE_MODE_4);

    if (config->playback_codec == HAL_AIC_CODEC_INTERNAL) {
        ll_aic_select_internal_codec_tx(haic->instance);
    } else {
        ll_aic_select_external_codec_tx(haic->instance);
    }
    if (config->capture_codec == HAL_AIC_CODEC_INTERNAL) {
        ll_aic_select_internal_codec_rx(haic->instance);
    } else {
        ll_aic_select_external_codec_rx(haic->instance);
    }

    if (config->playback_clock_role == HAL_AIC_CLOCK_MASTER) {
        ll_aic_set_tx_master(haic->instance);
    } else {
        ll_aic_set_tx_slave(haic->instance);
    }
    if (config->capture_clock_role == HAL_AIC_CLOCK_MASTER) {
        ll_aic_set_rx_master(haic->instance);
    } else {
        ll_aic_set_rx_slave(haic->instance);
    }

    return IM_OK;
}

static void hal_aic_clock_state_clear(hal_aic_handle_t *haic)
{
    haic->clock_enabled = false;
    haic->tx_i2s_clock_enabled = false;
    haic->rx_i2s_clock_enabled = false;
}

error_code_t hal_aic_clock_disable(hal_aic_handle_t *haic)
{
    error_code_t first_ret = IM_OK;
    error_code_t ret;

    IM_HAL_PARAM_CHECK_RETURN(hal_aic_handle_is_valid(haic),
                              IM_ERR_INVALID_PARAM);
    if (haic->active_stream_mask != 0U) {
        return IM_ERR_BUSY;
    }

    if (haic->rx_i2s_clock_enabled) {
        ret = hal_cpm_clk_disable(HAL_CPM_ID_CLK_CGU_I2S_RX);
        if ((first_ret == IM_OK) && (ret != IM_OK)) {
            first_ret = ret;
        } else if (ret == IM_OK) {
            haic->rx_i2s_clock_enabled = false;
        }
    }
    if (haic->tx_i2s_clock_enabled) {
        ret = hal_cpm_clk_disable(HAL_CPM_ID_CLK_CGU_I2S_TX);
        if ((first_ret == IM_OK) && (ret != IM_OK)) {
            first_ret = ret;
        } else if (ret == IM_OK) {
            haic->tx_i2s_clock_enabled = false;
        }
    }
    if (haic->clock_enabled) {
        ret = hal_cpm_clk_disable(HAL_CPM_ID_GATE_AIC);
        if ((first_ret == IM_OK) && (ret != IM_OK)) {
            first_ret = ret;
        } else if (ret == IM_OK) {
            haic->clock_enabled = false;
        }
    }

    if (first_ret == IM_OK) {
        hal_aic_clock_state_clear(haic);
        /* No register access is effective without the module gate, so report the
         * handle as uninitialized; hal_aic_init() re-arms it. */
        haic->state = HAL_AIC_STATE_RESET;
    }
    return first_ret;
}

error_code_t hal_aic_clock_enable(hal_aic_handle_t *haic)
{
    IM_HAL_PARAM_CHECK_RETURN(hal_aic_handle_is_valid(haic),
                              IM_ERR_INVALID_PARAM);
    if (haic->state == HAL_AIC_STATE_RESET) {
        return IM_ERR_NOT_READY;
    }
    if (haic->active_stream_mask != 0U) {
        return IM_ERR_BUSY;
    }
    if (!haic->clock_enabled) {
        return IM_ERR_NOT_READY;
    }
    /* Idempotent: the clock domain is configured once per init. */
    if (haic->tx_i2s_clock_enabled || haic->rx_i2s_clock_enabled) {
        return IM_OK;
    }

#if !defined(CONFIG_CPM_ENABLE_STUB)
    error_code_t ret;

    ret = hal_cpm_clk_set_parent(HAL_CPM_ID_CLK_CGU_I2S_TX,
                                 HAL_AIC_I2S_CLOCK_PARENT);
    if (ret != IM_OK) {
        (void)hal_aic_clock_disable(haic);
        return ret;
    }
    ret = hal_cpm_clk_set_rate_hz(HAL_CPM_ID_CLK_CGU_I2S_TX,
                                  HAL_AIC_DEFAULT_SAMPLE_RATE_HZ *
                                  HAL_AIC_MCLK_MULTIPLIER);
    if (ret != IM_OK) {
        (void)hal_aic_clock_disable(haic);
        return ret;
    }
    ret = hal_cpm_clk_enable(HAL_CPM_ID_CLK_CGU_I2S_TX);
    if (ret != IM_OK) {
        (void)hal_aic_clock_disable(haic);
        return ret;
    }
    haic->tx_i2s_clock_enabled = true;

    ret = hal_cpm_clk_set_parent(HAL_CPM_ID_CLK_CGU_I2S_RX,
                                 HAL_AIC_I2S_CLOCK_PARENT);
    if (ret != IM_OK) {
        (void)hal_aic_clock_disable(haic);
        return ret;
    }
    ret = hal_cpm_clk_set_rate_hz(HAL_CPM_ID_CLK_CGU_I2S_RX,
                                  HAL_AIC_DEFAULT_SAMPLE_RATE_HZ *
                                  HAL_AIC_MCLK_MULTIPLIER);
    if (ret != IM_OK) {
        (void)hal_aic_clock_disable(haic);
        return ret;
    }
    ret = hal_cpm_clk_enable(HAL_CPM_ID_CLK_CGU_I2S_RX);
    if (ret != IM_OK) {
        (void)hal_aic_clock_disable(haic);
        return ret;
    }
    haic->rx_i2s_clock_enabled = true;
#endif

    return IM_OK;
}

error_code_t hal_aic_clock_set_sample_rate(hal_aic_handle_t *haic,
                                           hal_aic_stream_t stream,
                                           uint32_t sample_rate_hz)
{
    uint64_t rate_hz;
    error_code_t ret;

    IM_HAL_PARAM_CHECK_RETURN(hal_aic_handle_is_valid(haic),
                              IM_ERR_INVALID_PARAM);
    IM_HAL_PARAM_CHECK_RETURN((stream == HAL_AIC_STREAM_PLAYBACK) ||
                              (stream == HAL_AIC_STREAM_CAPTURE),
                              IM_ERR_INVALID_PARAM);
    IM_HAL_PARAM_CHECK_RETURN(sample_rate_hz != 0U, IM_ERR_INVALID_PARAM);
    if (!haic->clock_enabled) {
        return IM_ERR_NOT_READY;
    }
    rate_hz = (uint64_t)sample_rate_hz * HAL_AIC_MCLK_MULTIPLIER;
    if (rate_hz > UINT32_MAX) {
        return IM_ERR_UNSUPPORTED;
    }
    /*
     * In 4-wire mode the transmit and receive clocks are shared and share the
     * transmit clock source, so both dividers must carry the same rate: a
     * capture-only stream still has to update the TX divider. The 6-wire mode
     * keeps the directions independent, so only the requested one is updated.
     */
    bool update_tx = (stream == HAL_AIC_STREAM_PLAYBACK) || haic->shared_i2s_clock;
    bool update_rx = (stream == HAL_AIC_STREAM_CAPTURE) || haic->shared_i2s_clock;

    if (update_tx && haic->tx_i2s_clock_enabled) {
        ret = hal_cpm_clk_set_rate_hz(HAL_CPM_ID_CLK_CGU_I2S_TX,
                                      (uint32_t)rate_hz);
        if (ret != IM_OK) {
            return ret;
        }
    }
    if (update_rx && haic->rx_i2s_clock_enabled) {
        ret = hal_cpm_clk_set_rate_hz(HAL_CPM_ID_CLK_CGU_I2S_RX,
                                      (uint32_t)rate_hz);
        if (ret != IM_OK) {
            return ret;
        }
    }
    return IM_OK;
}

static void hal_aic_reset_restore_roles(aic_regs_t *aicx,
                                        bool tx_was_master,
                                        bool rx_was_master)
{
    if (tx_was_master) {
        ll_aic_set_tx_master(aicx);
    } else {
        ll_aic_set_tx_slave(aicx);
    }
    if (rx_was_master) {
        ll_aic_set_rx_master(aicx);
    } else {
        ll_aic_set_rx_slave(aicx);
    }
}

error_code_t hal_aic_reset(hal_aic_handle_t *haic,
                           hal_aic_stream_t stream,
                           uint32_t timeout_us)
{
    bool was_enabled;
    bool tx_was_master;
    bool rx_was_master;
    uint64_t start_us;

    IM_HAL_PARAM_CHECK_RETURN(hal_aic_handle_is_valid(haic),
                              IM_ERR_INVALID_PARAM);
    IM_HAL_PARAM_CHECK_RETURN((stream == HAL_AIC_STREAM_PLAYBACK) ||
                              (stream == HAL_AIC_STREAM_CAPTURE) ||
                              (stream == HAL_AIC_STREAM_LOOP),
                              IM_ERR_INVALID_PARAM);

    if (haic->state == HAL_AIC_STATE_RESET) {
        return IM_ERR_NOT_READY;
    }
    if (haic->active_stream_mask != 0U) {
        return IM_ERR_BUSY;
    }

    tx_was_master = ll_aic_is_tx_master(haic->instance);
    rx_was_master = ll_aic_is_rx_master(haic->instance);

    was_enabled = ll_aic_is_enabled(haic->instance);
    ll_aic_enable(haic->instance);
#if !defined(CONFIG_CPM_ENABLE_STUB)
    ll_aic_set_tx_master(haic->instance);
    ll_aic_set_rx_master(haic->instance);
#endif
    ll_aic_reset_assert(haic->instance);

    start_us = sys_time_get_us();
    for (;;) {
        bool tx_busy = ll_aic_get_tx_fifo_reset_status(haic->instance);
        bool rx_busy = ll_aic_get_rx_fifo_reset_status(haic->instance);
        /* Wait only for the FIFO reset bit of the direction being configured.
         * An idle direction can stall its reset (for example the TX path of an
         * internal capture-only codec has no DAC clock), so waiting for both
         * directions would time out. */
        bool reset_pending;

        switch (stream) {
        case HAL_AIC_STREAM_PLAYBACK:
            reset_pending = tx_busy;
            break;
        case HAL_AIC_STREAM_CAPTURE:
            reset_pending = rx_busy;
            break;
        default:
            /* LOOP drives both directions, so one reset serves both FIFOs and
             * the wait covers both of them. */
            reset_pending = (ll_aic_is_tx_master(haic->instance) ||
                             ll_aic_is_rx_master(haic->instance)) ?
                            (tx_busy || rx_busy) : (tx_busy && rx_busy);
            break;
        }

        if (!reset_pending) {
            break;
        }
        if ((sys_time_get_us() - start_us) >= (uint64_t)timeout_us) {
            IM_LOGE("AIC reset timeout stream=%u tx_busy=%u rx_busy=%u",
                    (unsigned int)stream,
                    (unsigned int)tx_busy,
                    (unsigned int)rx_busy);
            hal_aic_reset_restore_roles(haic->instance,
                                        tx_was_master,
                                        rx_was_master);
            ll_aic_disable(haic->instance);
            haic->active_stream_mask = 0U;
            haic->error_code |= HAL_AIC_ERROR_RESET_TIMEOUT;
            haic->state = HAL_AIC_STATE_ERROR;
            return IM_ERR_TIMEOUT;
        }
    }

    hal_aic_reset_restore_roles(haic->instance, tx_was_master, rx_was_master);

    if (!was_enabled) {
        ll_aic_disable(haic->instance);
    }

    hal_aic_fifo_errors_clear(haic->instance);
    haic->active_stream_mask = 0U;
    haic->error_code = HAL_AIC_ERROR_NONE;
    haic->state = HAL_AIC_STATE_READY;

    return IM_OK;
}

error_code_t hal_aic_configure_format(hal_aic_handle_t *haic,
                                      hal_aic_format_t format)
{
    IM_HAL_PARAM_CHECK_RETURN(hal_aic_handle_is_valid(haic),
                              IM_ERR_INVALID_PARAM);
    IM_HAL_PARAM_CHECK_RETURN(hal_aic_format_is_valid(format),
                              IM_ERR_INVALID_PARAM);

    if (haic->state == HAL_AIC_STATE_RESET) {
        return IM_ERR_NOT_READY;
    }
    if (haic->active_stream_mask != 0U) {
        return IM_ERR_BUSY;
    }
    if (format == HAL_AIC_FORMAT_MSB_JUSTIFIED) {
        ll_aic_set_msb_justified_mode(haic->instance);
    } else {
        ll_aic_set_i2s_mode(haic->instance);
    }

    ll_aic_set_i2s_first_channel_left(haic->instance);

    return IM_OK;
}

error_code_t hal_aic_sample_signedness_configure(hal_aic_handle_t *haic,
                                                 hal_aic_sample_signedness_t signedness)
{
    IM_HAL_PARAM_CHECK_RETURN(hal_aic_handle_is_valid(haic),
                              IM_ERR_INVALID_PARAM);
    IM_HAL_PARAM_CHECK_RETURN(
        hal_aic_sample_signedness_is_valid(signedness),
        IM_ERR_INVALID_PARAM);

    if (haic->state == HAL_AIC_STATE_RESET) {
        return IM_ERR_NOT_READY;
    }
    if (haic->active_stream_mask != 0U) {
        return IM_ERR_BUSY;
    }

    if (signedness == HAL_AIC_SAMPLE_UNSIGNED) {
        ll_aic_enable_sign_convert(haic->instance);
    } else {
        ll_aic_disable_sign_convert(haic->instance);
    }

    return IM_OK;
}

error_code_t hal_aic_configure_playback(hal_aic_handle_t *haic,
                                        const hal_aic_playback_config_t *config)
{
    IM_HAL_PARAM_CHECK_RETURN(hal_aic_handle_is_valid(haic),
                              IM_ERR_INVALID_PARAM);
    IM_HAL_PARAM_CHECK_RETURN(hal_aic_playback_config_is_valid(config),
                              IM_ERR_INVALID_PARAM);

    if (haic->state == HAL_AIC_STATE_RESET) {
        return IM_ERR_NOT_READY;
    }
    if ((haic->active_stream_mask &
         (HAL_AIC_STREAM_PLAYBACK | HAL_AIC_STREAM_LOOP)) != 0U) {
        return IM_ERR_BUSY;
    }

    ll_aic_set_output_sample_size(haic->instance,
                                  (uint32_t)config->sample_width);
    ll_aic_set_channel_count(haic->instance,
                             (uint32_t)config->channels - 1U);

    if (config->packed_16bit) {
        ll_aic_set_packed_mode(haic->instance);
    } else {
        ll_aic_set_unpacked_mode(haic->instance);
    }
    if (config->packed_lr_swap) {
        ll_aic_enable_i2s_lr_swap(haic->instance);
    } else {
        ll_aic_disable_i2s_lr_swap(haic->instance);
    }
    if (config->mono_to_stereo) {
        ll_aic_enable_mono_to_stereo(haic->instance);
    } else {
        ll_aic_disable_mono_to_stereo(haic->instance);
    }
    if (config->endian_swap) {
        ll_aic_enable_endian_swap(haic->instance);
    } else {
        ll_aic_disable_endian_swap(haic->instance);
    }
    if (config->channel_order == HAL_AIC_CHANNEL_ORDER_RIGHT_FIRST) {
        ll_aic_set_i2s_right_first(haic->instance);
    } else {
        ll_aic_set_i2s_left_first(haic->instance);
    }
    if (config->underrun_output == HAL_AIC_UNDERRUN_OUTPUT_LAST_SAMPLE) {
        ll_aic_set_underrun_last_sample(haic->instance);
    } else {
        ll_aic_set_underrun_zero(haic->instance);
    }

    return IM_OK;
}

error_code_t hal_aic_configure_capture(hal_aic_handle_t *haic,
                                       const hal_aic_capture_config_t *config)
{
    IM_HAL_PARAM_CHECK_RETURN(hal_aic_handle_is_valid(haic),
                              IM_ERR_INVALID_PARAM);
    IM_HAL_PARAM_CHECK_RETURN(hal_aic_capture_config_is_valid(config),
                              IM_ERR_INVALID_PARAM);

    if (haic->state == HAL_AIC_STATE_RESET) {
        return IM_ERR_NOT_READY;
    }
    if ((haic->active_stream_mask & HAL_AIC_STREAM_CAPTURE) != 0U) {
        return IM_ERR_BUSY;
    }

    ll_aic_set_input_sample_size(haic->instance,
                                 (uint32_t)config->sample_width);
    ll_aic_set_mono_capture(haic->instance, (uint32_t)config->channel);

    if (config->endian == HAL_AIC_ENDIAN_BIG) {
        ll_aic_set_big_endian(haic->instance);
    } else {
        ll_aic_set_little_endian(haic->instance);
    }
    if (config->echo_cancellation) {
        ll_aic_enable_echo_cancellation(haic->instance);
    } else {
        ll_aic_disable_echo_cancellation(haic->instance);
    }

    return IM_OK;
}

error_code_t hal_aic_fifo_threshold_configure(hal_aic_handle_t *haic,
                                              hal_aic_stream_t stream,
                                              uint8_t threshold)
{
    IM_HAL_PARAM_CHECK_RETURN(hal_aic_handle_is_valid(haic),
                              IM_ERR_INVALID_PARAM);
    IM_HAL_PARAM_CHECK_RETURN(
        hal_aic_fifo_threshold_is_valid(stream, threshold),
        IM_ERR_INVALID_PARAM);

    if (haic->state == HAL_AIC_STATE_RESET) {
        return IM_ERR_NOT_READY;
    }
    if ((haic->active_stream_mask & (uint32_t)stream) != 0U) {
        return IM_ERR_BUSY;
    }

    switch (stream) {
    case HAL_AIC_STREAM_PLAYBACK:
        ll_aic_set_tx_fifo_threshold(haic->instance,
                                     (uint32_t)threshold / 2U);
        break;
    case HAL_AIC_STREAM_CAPTURE:
        ll_aic_set_rx_fifo_threshold(haic->instance,
                                     ((uint32_t)threshold / 2U) - 1U);
        break;
    case HAL_AIC_STREAM_LOOP:
        ll_aic_set_loop_fifo_threshold(haic->instance,
                                       ((uint32_t)threshold / 2U) - 1U);
        break;
    default:
        return IM_ERR_INVALID_PARAM;
    }

    return IM_OK;
}

error_code_t hal_aic_fifo_status_get(const hal_aic_handle_t *haic,
                                     hal_aic_stream_t stream,
                                     hal_aic_fifo_status_t *status)
{
    uint32_t raw_status;

    IM_HAL_PARAM_CHECK_RETURN(hal_aic_handle_is_valid(haic),
                              IM_ERR_INVALID_PARAM);
    IM_HAL_PARAM_CHECK_RETURN(hal_aic_stream_is_valid(stream),
                              IM_ERR_INVALID_PARAM);
    IM_HAL_PARAM_CHECK_RETURN(status != NULL, IM_ERR_INVALID_PARAM);

    if (haic->state == HAL_AIC_STATE_RESET) {
        return IM_ERR_NOT_READY;
    }

    raw_status = ll_aic_get_sr(haic->instance);
    status->event_mask = 0U;

    switch (stream) {
    case HAL_AIC_STREAM_PLAYBACK:
        status->level = (raw_status & AIC_SR_TFL_MASK) >> AIC_SR_TFL_SHIFT;
        if ((raw_status & AIC_SR_TFS_MASK) != 0U) {
            status->event_mask |= HAL_AIC_EVENT_FIFO_SERVICE;
        }
        if ((raw_status & AIC_SR_TUR_MASK) != 0U) {
            status->event_mask |= HAL_AIC_EVENT_UNDERRUN;
        }
        break;
    case HAL_AIC_STREAM_CAPTURE:
        status->level = (raw_status & AIC_SR_RFL_MASK) >> AIC_SR_RFL_SHIFT;
        if ((raw_status & AIC_SR_RFS_MASK) != 0U) {
            status->event_mask |= HAL_AIC_EVENT_FIFO_SERVICE;
        }
        if ((raw_status & AIC_SR_ROR_MASK) != 0U) {
            status->event_mask |= HAL_AIC_EVENT_OVERRUN;
        }
        break;
    case HAL_AIC_STREAM_LOOP:
        status->level = (raw_status & AIC_SR_TFLL_MASK) >> AIC_SR_TFLL_SHIFT;
        if ((raw_status & AIC_SR_TFLS_MASK) != 0U) {
            status->event_mask |= HAL_AIC_EVENT_FIFO_SERVICE;
        }
        if ((raw_status & AIC_SR_TFLOR_MASK) != 0U) {
            status->event_mask |= HAL_AIC_EVENT_OVERRUN;
        }
        break;
    default:
        return IM_ERR_INVALID_PARAM;
    }

    return IM_OK;
}

error_code_t hal_aic_fifo_data_address_get(const hal_aic_handle_t *haic,
                                           hal_aic_stream_t stream,
                                           uintptr_t *address)
{
    IM_HAL_PARAM_CHECK_RETURN(hal_aic_handle_is_valid(haic),
                              IM_ERR_INVALID_PARAM);
    IM_HAL_PARAM_CHECK_RETURN(hal_aic_stream_is_valid(stream),
                              IM_ERR_INVALID_PARAM);
    IM_HAL_PARAM_CHECK_RETURN(address != NULL, IM_ERR_INVALID_PARAM);

    if (stream == HAL_AIC_STREAM_LOOP) {
        *address = (uintptr_t)&haic->instance->aiclr;
    } else {
        *address = (uintptr_t)&haic->instance->aicdr;
    }

    return IM_OK;
}

error_code_t hal_aic_fifo_flush(hal_aic_handle_t *haic,
                                hal_aic_stream_t stream,
                                uint32_t timeout_us)
{
    bool was_enabled;
    uint32_t busy_mask;
    uint32_t fifo_level;
    uint64_t start_us;

    IM_HAL_PARAM_CHECK_RETURN(hal_aic_handle_is_valid(haic),
                              IM_ERR_INVALID_PARAM);
    IM_HAL_PARAM_CHECK_RETURN(hal_aic_stream_is_valid(stream),
                              IM_ERR_INVALID_PARAM);

    if (haic->state == HAL_AIC_STATE_RESET) {
        return IM_ERR_NOT_READY;
    }
    if (stream == HAL_AIC_STREAM_LOOP) {
        return IM_ERR_UNSUPPORTED;
    }

    busy_mask = (uint32_t)stream;
    if (stream == HAL_AIC_STREAM_PLAYBACK) {
        busy_mask |= (uint32_t)HAL_AIC_STREAM_LOOP;
    }
    if ((haic->active_stream_mask & busy_mask) != 0U) {
        return IM_ERR_BUSY;
    }

    was_enabled = ll_aic_is_enabled(haic->instance);
    if (!was_enabled) {
        ll_aic_enable(haic->instance);
    }

    if (stream == HAL_AIC_STREAM_PLAYBACK) {
        ll_aic_flush_tx_fifo(haic->instance);
    } else {
        ll_aic_flush_rx_fifo(haic->instance);
    }

    start_us = sys_time_get_us();
    do {
        if (stream == HAL_AIC_STREAM_PLAYBACK) {
            fifo_level = ll_aic_get_tx_fifo_level(haic->instance);
        } else {
            fifo_level = ll_aic_get_rx_fifo_level(haic->instance);
        }
        if (fifo_level == 0U) {
            break;
        }
        if ((sys_time_get_us() - start_us) >= (uint64_t)timeout_us) {
            IM_LOGE("AIC FIFO flush timeout stream=%u level=%u timeout_us=%u",
                    (unsigned int)stream,
                    (unsigned int)fifo_level,
                    (unsigned int)timeout_us);
            if (!was_enabled) {
                ll_aic_disable(haic->instance);
            }
            return IM_ERR_TIMEOUT;
        }
    } while (true);

    if (!was_enabled) {
        ll_aic_disable(haic->instance);
    }

    return IM_OK;
}

error_code_t hal_aic_fifo_error_clear(hal_aic_handle_t *haic,
                                      hal_aic_stream_t stream)
{
    IM_HAL_PARAM_CHECK_RETURN(hal_aic_handle_is_valid(haic),
                              IM_ERR_INVALID_PARAM);
    IM_HAL_PARAM_CHECK_RETURN(hal_aic_stream_is_valid(stream),
                              IM_ERR_INVALID_PARAM);

    if (haic->state == HAL_AIC_STATE_RESET) {
        return IM_ERR_NOT_READY;
    }

    switch (stream) {
    case HAL_AIC_STREAM_PLAYBACK:
        ll_aic_clear_tx_underrun(haic->instance);
        haic->error_code &= ~HAL_AIC_ERROR_PLAYBACK_UNDERRUN;
        break;
    case HAL_AIC_STREAM_CAPTURE:
        ll_aic_clear_rx_overrun(haic->instance);
        haic->error_code &= ~HAL_AIC_ERROR_CAPTURE_OVERRUN;
        break;
    case HAL_AIC_STREAM_LOOP:
        ll_aic_clear_loop_fifo_overrun(haic->instance);
        haic->error_code &= ~HAL_AIC_ERROR_LOOP_OVERRUN;
        break;
    default:
        return IM_ERR_INVALID_PARAM;
    }

    return IM_OK;
}

error_code_t hal_aic_fifo_error_irq_configure(hal_aic_handle_t *haic,
                                              hal_aic_stream_t stream,
                                              bool enable)
{
    IM_HAL_PARAM_CHECK_RETURN(hal_aic_handle_is_valid(haic),
                              IM_ERR_INVALID_PARAM);
    IM_HAL_PARAM_CHECK_RETURN(hal_aic_stream_is_valid(stream),
                              IM_ERR_INVALID_PARAM);

    if (haic->state == HAL_AIC_STATE_RESET) {
        return IM_ERR_NOT_READY;
    }

    switch (stream) {
    case HAL_AIC_STREAM_PLAYBACK:
        if (enable) {
            ll_aic_enable_tx_underrun_irq(haic->instance);
        } else {
            ll_aic_disable_tx_underrun_irq(haic->instance);
        }
        break;
    case HAL_AIC_STREAM_CAPTURE:
        if (enable) {
            ll_aic_enable_rx_overrun_irq(haic->instance);
        } else {
            ll_aic_disable_rx_overrun_irq(haic->instance);
        }
        break;
    case HAL_AIC_STREAM_LOOP:
        if (enable) {
            ll_aic_enable_loop_fifo_overrun_irq(haic->instance);
        } else {
            ll_aic_disable_loop_fifo_overrun_irq(haic->instance);
        }
        break;
    default:
        return IM_ERR_INVALID_PARAM;
    }

    return IM_OK;
}

error_code_t hal_aic_stream_start(hal_aic_handle_t *haic,
                                  hal_aic_stream_t stream,
                                  hal_aic_transfer_mode_t mode)
{
    error_code_t ret;
    bool enabled_here = false;

    IM_HAL_PARAM_CHECK_RETURN(hal_aic_handle_is_valid(haic),
                              IM_ERR_INVALID_PARAM);
    IM_HAL_PARAM_CHECK_RETURN(hal_aic_stream_is_valid(stream),
                              IM_ERR_INVALID_PARAM);
    IM_HAL_PARAM_CHECK_RETURN(hal_aic_transfer_mode_is_valid(mode),
                              IM_ERR_INVALID_PARAM);

    if ((haic->state == HAL_AIC_STATE_RESET) ||
        (haic->state == HAL_AIC_STATE_ERROR)) {
        return IM_ERR_NOT_READY;
    }
    if ((haic->active_stream_mask & (uint32_t)stream) != 0U) {
        return IM_ERR_BUSY;
    }

    hal_aic_stream_request_disable(haic->instance, stream);
    if (haic->active_stream_mask == 0U) {
        ll_aic_enable(haic->instance);
        enabled_here = true;
    }

    if (stream == HAL_AIC_STREAM_CAPTURE) {
        ret = hal_aic_fifo_error_clear(haic, stream);
        if (ret != IM_OK) {
            if (enabled_here) {
                ll_aic_disable(haic->instance);
            }
            return ret;
        }
        ret = hal_aic_fifo_flush(haic,
                                 stream,
                                 HAL_AIC_CAPTURE_FIFO_FLUSH_TIMEOUT_US);
        if (ret != IM_OK) {
            if (enabled_here) {
                ll_aic_disable(haic->instance);
            }
            return ret;
        }
    }

    haic->active_stream_mask |= (uint32_t)stream;
    haic->state = HAL_AIC_STATE_ACTIVE;
    hal_aic_stream_enable(haic->instance, stream);
    hal_aic_stream_request_enable(haic->instance, stream, mode);

    return IM_OK;
}

error_code_t hal_aic_stream_stop(hal_aic_handle_t *haic,
                                 hal_aic_stream_t stream)
{
    error_code_t first_error = IM_OK;
    error_code_t ret;

    IM_HAL_PARAM_CHECK_RETURN(hal_aic_handle_is_valid(haic),
                              IM_ERR_INVALID_PARAM);
    IM_HAL_PARAM_CHECK_RETURN(hal_aic_stream_is_valid(stream),
                              IM_ERR_INVALID_PARAM);

    if (haic->state == HAL_AIC_STATE_RESET) {
        return IM_ERR_NOT_READY;
    }
    if ((haic->active_stream_mask & (uint32_t)stream) == 0U) {
        return IM_OK;
    }

    hal_aic_stream_request_disable(haic->instance, stream);
    hal_aic_stream_disable(haic->instance, stream);
    haic->active_stream_mask &= ~(uint32_t)stream;

    if (stream == HAL_AIC_STREAM_CAPTURE) {
        uint64_t deadline_us = sys_time_get_us() +
                               (uint64_t)HAL_AIC_CAPTURE_FIFO_FLUSH_TIMEOUT_US;

        do {
            if (ll_aic_get_rx_fifo_level(haic->instance) == 0U) {
                break;
            }
            (void)ll_aic_read_data(haic->instance); /* pop one RX FIFO entry */
            if (sys_time_get_us() >= deadline_us) {
                IM_LOGE("AIC RX FIFO drain timeout level=%u",
                        (unsigned int)ll_aic_get_rx_fifo_level(haic->instance));
                first_error = IM_ERR_TIMEOUT;
                break;
            }
        } while (true);

        ret = hal_aic_fifo_error_clear(haic, stream);
        if ((ret != IM_OK) && (first_error == IM_OK)) {
            first_error = ret;
        }
    }

    if (haic->active_stream_mask == 0U) {
        ll_aic_disable(haic->instance);
        if (haic->state != HAL_AIC_STATE_ERROR) {
            haic->state = HAL_AIC_STATE_READY;
        }
    }

    return first_error;
}

error_code_t hal_aic_callback_register(hal_aic_handle_t *haic,
                                       hal_aic_callback_id_t callback_id,
                                       hal_aic_callback_t callback)
{
    hal_aic_callback_t registered_callback = (callback != NULL) ?
        callback : hal_aic_default_callback;

    IM_HAL_PARAM_CHECK_RETURN(hal_aic_handle_is_valid(haic),
                              IM_ERR_INVALID_PARAM);

    switch (callback_id) {
    case HAL_AIC_CALLBACK_PLAYBACK:
        haic->playback_callback = registered_callback;
        break;
    case HAL_AIC_CALLBACK_CAPTURE:
        haic->capture_callback = registered_callback;
        break;
    case HAL_AIC_CALLBACK_LOOP:
        haic->loop_callback = registered_callback;
        break;
    default:
        return IM_ERR_INVALID_PARAM;
    }

    return IM_OK;
}

void hal_aic_irq_handler(hal_aic_handle_t *haic)
{
    aic_regs_t *aicx;
    uint32_t control;
    uint32_t status;
    uint32_t playback_events = 0U;
    uint32_t capture_events = 0U;
    uint32_t loop_events = 0U;

    IM_HAL_PARAM_CHECK_RETURN_VOID(hal_aic_handle_is_valid(haic));

    aicx = haic->instance;
    control = ll_aic_get_cr(aicx);
    status = ll_aic_get_sr(aicx);

    if (((control & AIC_CR_ETFS_MASK) != 0U) &&
        ((status & AIC_SR_TFS_MASK) != 0U)) {
        playback_events |= HAL_AIC_EVENT_FIFO_SERVICE;
    }
    if (((control & AIC_CR_ETUR_MASK) != 0U) &&
        ((status & AIC_SR_TUR_MASK) != 0U)) {
        playback_events |= HAL_AIC_EVENT_UNDERRUN;
        haic->error_code |= HAL_AIC_ERROR_PLAYBACK_UNDERRUN;
    }

    if (((control & AIC_CR_ERFS_MASK) != 0U) &&
        ((status & AIC_SR_RFS_MASK) != 0U)) {
        capture_events |= HAL_AIC_EVENT_FIFO_SERVICE;
    }
    if (((control & AIC_CR_EROR_MASK) != 0U) &&
        ((status & AIC_SR_ROR_MASK) != 0U)) {
        capture_events |= HAL_AIC_EVENT_OVERRUN;
        haic->error_code |= HAL_AIC_ERROR_CAPTURE_OVERRUN;
    }

    if (((control & AIC_CR_ETFLS_MASK) != 0U) &&
        ((status & AIC_SR_TFLS_MASK) != 0U)) {
        loop_events |= HAL_AIC_EVENT_FIFO_SERVICE;
    }
    if (((control & AIC_CR_ETFLOR_MASK) != 0U) &&
        ((status & AIC_SR_TFLOR_MASK) != 0U)) {
        loop_events |= HAL_AIC_EVENT_OVERRUN;
        haic->error_code |= HAL_AIC_ERROR_LOOP_OVERRUN;
    }

    if ((playback_events & HAL_AIC_EVENT_UNDERRUN) != 0U) {
        ll_aic_clear_tx_underrun(aicx);
    }
    if ((capture_events & HAL_AIC_EVENT_OVERRUN) != 0U) {
        ll_aic_clear_rx_overrun(aicx);
    }
    if ((loop_events & HAL_AIC_EVENT_OVERRUN) != 0U) {
        ll_aic_clear_loop_fifo_overrun(aicx);
    }

    if (playback_events != 0U) {
        haic->playback_callback(haic, playback_events);
    }
    if (capture_events != 0U) {
        haic->capture_callback(haic, capture_events);
    }
    if (loop_events != 0U) {
        haic->loop_callback(haic, loop_events);
    }
}
