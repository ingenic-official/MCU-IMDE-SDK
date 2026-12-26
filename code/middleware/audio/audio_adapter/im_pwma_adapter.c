/**
 * @file im_pwma_adapter.c
 * @brief PWMA implementation of the common audio controller adapter.
 */

#include "im_pwma_adapter.h"

#include "hal_pwma.h"

#include "hal_dma.h"
#include "im_check.h"
#include "im_log.h"
#include "im_time.h"
#include "os/thread.h"

#define IM_PWMA_START_TIMEOUT_US       100000U
#define IM_PWMA_STOP_TIMEOUT_US        10000U
#define IM_PWMA_DMA_BUS_WIDTH_BYTES    4U
#define IM_PWMA_DMA_REQUEST_UNIT_BYTES 8U
static const im_audio_controller_capabilities_t s_im_pwma_capabilities = {
    .stream_mask = IM_AUDIO_STREAM_PLAYBACK,
    .dai_stream_mask = 0U,
    .transfer_mode_mask = IM_AUDIO_TRANSFER_DMA,
};

static im_pwma_adapter_t *im_pwma_context_get(
    const im_audio_controller_t *controller)
{
    return (im_pwma_adapter_t *)controller->driver_data;
}

static hal_pwma_handle_t *im_pwma_hal(const im_pwma_adapter_t *adapter)
{
    return (hal_pwma_handle_t *)adapter->hal;
}

static hal_pwma_data_type_t im_pwma_data_type_to_hal(im_pwma_data_type_t type)
{
    return (type == IM_PWMA_DATA_SIGNED) ? HAL_PWMA_DATA_SIGNED :
                                           HAL_PWMA_DATA_UNSIGNED;
}

static hal_pwma_endian_t im_pwma_endian_to_hal(im_pwma_endian_t endian)
{
    return (endian == IM_PWMA_ENDIAN_BIG) ? HAL_PWMA_ENDIAN_BIG :
                                            HAL_PWMA_ENDIAN_LITTLE;
}

static hal_pwma_level_t im_pwma_level_to_hal(im_pwma_level_t level)
{
    return (level == IM_PWMA_LEVEL_HIGH) ? HAL_PWMA_LEVEL_HIGH :
                                           HAL_PWMA_LEVEL_LOW;
}

static error_code_t im_pwma_speaker_enable_set(im_pwma_adapter_t *adapter,
                                               bool enabled)
{
    if (adapter->config->speaker_enable_set == NULL) {
        return IM_OK;
    }
    return adapter->config->speaker_enable_set(
        adapter->config->speaker_user_data,
        enabled);
}

static bool im_pwma_config_is_valid(const im_pwma_adapter_config_t *config)
{
    return (config != NULL) &&
           ((uint32_t)config->data_type <= (uint32_t)IM_PWMA_DATA_SIGNED) &&
           ((uint32_t)config->endian <= (uint32_t)IM_PWMA_ENDIAN_BIG) &&
           ((uint32_t)config->init_level <= (uint32_t)IM_PWMA_LEVEL_HIGH) &&
           ((uint32_t)config->idle_level <= (uint32_t)IM_PWMA_LEVEL_HIGH) &&
           ((config->prescaler & ~PWMA_AUDIO_CON_PRESCALE_MASK) == 0U) &&
           (config->period_threshold >= 2U) &&
           ((config->period_threshold & ~PWMA_AUDIO_TH_MASK) == 0U);
}

static error_code_t im_pwma_sample_rate_convert(im_audio_sample_rate_t sample_rate,
                                                hal_pwma_format_t *format_out)
{
    switch (sample_rate) {
    case IM_AUDIO_SAMPLE_RATE_8000_HZ:
        *format_out = HAL_PWMA_FORMAT_8K;
        return IM_OK;
    case IM_AUDIO_SAMPLE_RATE_16000_HZ:
        *format_out = HAL_PWMA_FORMAT_16K;
        return IM_OK;
    case IM_AUDIO_SAMPLE_RATE_32000_HZ:
        *format_out = HAL_PWMA_FORMAT_32K;
        return IM_OK;
    case IM_AUDIO_SAMPLE_RATE_44100_HZ:
        *format_out = HAL_PWMA_FORMAT_44_1K;
        return IM_OK;
    case IM_AUDIO_SAMPLE_RATE_48000_HZ:
        *format_out = HAL_PWMA_FORMAT_48K;
        return IM_OK;
    default:
        return IM_ERR_UNSUPPORTED;
    }
}

static error_code_t im_pwma_sample_width_convert(im_audio_sample_width_t sample_width,
                                                 hal_pwma_precision_t *precision_out)
{
    switch (sample_width) {
    case IM_AUDIO_SAMPLE_WIDTH_8_BITS:
        *precision_out = HAL_PWMA_PRECISION_8BIT;
        return IM_OK;
    case IM_AUDIO_SAMPLE_WIDTH_16_BITS:
        *precision_out = HAL_PWMA_PRECISION_16BIT;
        return IM_OK;
    default:
        return IM_ERR_UNSUPPORTED;
    }
}

static error_code_t im_pwma_input_config_build(const im_pwma_adapter_t *adapter,
                                               im_audio_stream_t stream,
                                               const im_audio_stream_format_t *format,
                                               hal_pwma_input_config_t *input_config_out)
{
    error_code_t ret;

    if (stream != IM_AUDIO_STREAM_PLAYBACK) {
        return IM_ERR_UNSUPPORTED;
    }
    if (format->channels != 1U) {
        return IM_ERR_UNSUPPORTED;
    }

    ret = im_pwma_sample_rate_convert(format->sample_rate,
                                      &input_config_out->format);
    if (ret != IM_OK) {
        return ret;
    }
    ret = im_pwma_sample_width_convert(format->sample_width,
                                       &input_config_out->precision);
    if (ret != IM_OK) {
        return ret;
    }

    input_config_out->data_type =
        im_pwma_data_type_to_hal(adapter->config->data_type);
    input_config_out->endian = im_pwma_endian_to_hal(adapter->config->endian);
    return IM_OK;
}

/* 8/16/32/48 kHz streams are resampled onto the 48 kHz carrier; 44.1 kHz runs
 * as-is, so it needs a carrier of its own. */
#define IM_PWMA_CARRIER_HZ       (48000U)
#define IM_PWMA_CARRIER_44100_HZ (44100U)

static uint32_t im_pwma_carrier_hz(im_audio_sample_rate_t sample_rate)
{
    return (sample_rate == IM_AUDIO_SAMPLE_RATE_44100_HZ) ? IM_PWMA_CARRIER_44100_HZ
                                                          : IM_PWMA_CARRIER_HZ;
}

static uint32_t im_pwma_round_period(uint64_t clock_hz,
                                     uint32_t carrier_hz)
{
    return (uint32_t)((clock_hz + (carrier_hz / 2U)) / carrier_hz);
}

/* AUDIO_TH is the number of divided-clock cycles in one carrier period. The
 * counter starts at 0 and visits 0, 1, ..., AUDIO_TH - 1, which is AUDIO_TH
 * counts. The module clock is the rate the HAL reports as in effect, never
 * the rate that was merely requested. */
static error_code_t im_pwma_period_threshold_for_rate(const im_pwma_adapter_t *adapter,
                                                      im_audio_sample_rate_t sample_rate,
                                                      uint32_t *threshold_out)
{
    uint32_t carrier_hz = im_pwma_carrier_hz(sample_rate);
    uint64_t count_clock_hz;
    uint32_t module_clock_hz;
    uint32_t threshold;
    error_code_t ret;

    ret = hal_pwma_get_module_clock_hz(im_pwma_hal(adapter), &module_clock_hz);
    if (ret != IM_OK) {
        return ret;
    }
    if (module_clock_hz == 0U) {
        /*
         * The exact AUDIO_TH value cannot be derived without the module clock.
         * Do not fall back to the HAL initialization placeholder because that
         * would silently program an invalid carrier frequency.
         */
        IM_LOGE("pwma adapter: PWMA module clock is unavailable");
        return IM_ERR_NOT_READY;
    }

    count_clock_hz = module_clock_hz / (adapter->config->prescaler + 1U);
    threshold = im_pwma_round_period(count_clock_hz, carrier_hz);
    if ((threshold < 2U) || ((threshold & ~PWMA_AUDIO_TH_MASK) != 0U)) {
        IM_LOGE("pwma adapter: module clock %u Hz cannot carry %u Hz "
                "(prescaler=%u)",
                (unsigned int)module_clock_hz,
                (unsigned int)carrier_hz,
                (unsigned int)adapter->config->prescaler);
        return IM_ERR_INVALID_PARAM;
    }
    *threshold_out = threshold;
    return IM_OK;
}

/* Program AUDIO_TH during init/stream setup while CNT_EN is clear. Runtime
 * AUDIO_TH changes would require AUDIO_UPDATE. */
static error_code_t im_pwma_period_threshold_apply(im_pwma_adapter_t *adapter,
                                                   im_audio_sample_rate_t sample_rate)
{
    hal_pwma_timing_config_t timing = {0};
    uint32_t threshold;
    error_code_t ret;

    ret = im_pwma_period_threshold_for_rate(adapter, sample_rate, &threshold);
    if (ret != IM_OK) {
        return ret;
    }
    if (threshold == adapter->period_threshold_applied) {
        return IM_OK;
    }

    timing.prescaler = adapter->config->prescaler;
    timing.period_threshold = threshold;
    timing.high_threshold = 0U;

    ret = hal_pwma_configure_timing(im_pwma_hal(adapter), &timing);
    if (ret != IM_OK) {
        return ret;
    }

    adapter->period_threshold_applied = threshold;
    /* AUDIO_TH is shadowed. Stream setup runs with CNT_EN=0, so apply the
     * update after start has enabled a waveform (see im_pwma_start()). */
    adapter->period_threshold_pending = true;
    return IM_OK;
}

static error_code_t im_pwma_init(im_audio_controller_t *controller)
{
    im_pwma_adapter_t *adapter = im_pwma_context_get(controller);
    hal_pwma_init_t init;
    error_code_t ret;

    ret = im_pwma_speaker_enable_set(adapter, false);
    if (ret != IM_OK) {
        return ret;
    }

    hal_pwma_struct_init(&init);
    init.data_type = im_pwma_data_type_to_hal(adapter->config->data_type);
    init.endian = im_pwma_endian_to_hal(adapter->config->endian);
    init.init_level = im_pwma_level_to_hal(adapter->config->init_level);
    init.idle_level = im_pwma_level_to_hal(adapter->config->idle_level);
    init.module_clock_hz = adapter->config->module_clock_hz;
    init.prescaler = adapter->config->prescaler;
    init.period_threshold = adapter->config->period_threshold;
    init.dma_enable = true;
    init.first_wave_interrupt_masked = true;
    init.dma_fifo_empty_interrupt_masked = true;

    ret = hal_pwma_init(im_pwma_hal(adapter), &init);
    if (ret != IM_OK) {
        return ret;
    }
    /* hal_pwma_init() programmed the board default; re-derive AUDIO_TH from the
     * module clock the HAL reports as in effect for the 48 kHz carrier. */
    adapter->period_threshold_applied = adapter->config->period_threshold;
    adapter->period_threshold_pending = false;
    return im_pwma_period_threshold_apply(adapter, IM_AUDIO_SAMPLE_RATE_48000_HZ);
}

static error_code_t im_pwma_deinit(im_audio_controller_t *controller)
{
    im_pwma_adapter_t *adapter = im_pwma_context_get(controller);
    error_code_t ret;

    ret = im_pwma_speaker_enable_set(adapter, false);
    if (ret != IM_OK) {
        return ret;
    }
    return hal_pwma_deinit(im_pwma_hal(adapter));
}

static error_code_t im_pwma_configure_stream(im_audio_controller_t *controller,
                                             im_audio_stream_t stream,
                                             const im_audio_stream_format_t *format)
{
    im_pwma_adapter_t *adapter = im_pwma_context_get(controller);
    hal_pwma_input_config_t input_config;
    error_code_t ret;

    ret = im_pwma_input_config_build(adapter,
                                     stream,
                                     format,
                                     &input_config);
    if (ret != IM_OK) {
        return ret;
    }
    ret = hal_pwma_configure_input(im_pwma_hal(adapter), &input_config);
    if (ret != IM_OK) {
        return ret;
    }

    /* AUDIO_TH follows the carrier of this stream. */
    return im_pwma_period_threshold_apply(adapter, format->sample_rate);
}

static error_code_t im_pwma_unconfigure_stream(im_audio_controller_t *controller,
                                               im_audio_stream_t stream)
{
    (void)controller;

    return (stream == IM_AUDIO_STREAM_PLAYBACK) ? IM_OK : IM_ERR_UNSUPPORTED;
}

static error_code_t im_pwma_dma_endpoint_get(im_audio_controller_t *controller,
                                             im_audio_stream_t stream,
                                             const im_audio_stream_format_t *format,
                                             uint32_t fifo_threshold,
                                             im_audio_dma_endpoint_t *endpoint_out)
{
    im_pwma_adapter_t *adapter = im_pwma_context_get(controller);
    hal_pwma_input_config_t input_config;
    void *data_address;
    error_code_t ret;

    (void)fifo_threshold;

    ret = im_pwma_input_config_build(adapter,
                                     stream,
                                     format,
                                     &input_config);
    if (ret != IM_OK) {
        return ret;
    }
    ret = hal_pwma_get_dma_data_addr(im_pwma_hal(adapter), &data_address);
    if (ret != IM_OK) {
        return ret;
    }

    endpoint_out->data_address = (uintptr_t)data_address;
    endpoint_out->request_id = (uint32_t)HAL_DMA_REQUEST_PWMA_TX;
    endpoint_out->bus_width_bytes = IM_PWMA_DMA_BUS_WIDTH_BYTES;
    endpoint_out->request_unit_bytes = IM_PWMA_DMA_REQUEST_UNIT_BYTES;
    return IM_OK;
}

static error_code_t im_pwma_start(im_audio_controller_t *controller,
                                  im_audio_stream_t stream,
                                  im_audio_transfer_mode_t mode)
{
    im_pwma_adapter_t *adapter = im_pwma_context_get(controller);
    error_code_t ret;

    if (stream != IM_AUDIO_STREAM_PLAYBACK) {
        return IM_ERR_UNSUPPORTED;
    }
    if (mode != IM_AUDIO_TRANSFER_DMA) {
        return IM_ERR_UNSUPPORTED;
    }

    ret = hal_pwma_clear_first_wave_flag(im_pwma_hal(adapter));
    if (ret != IM_OK) {
        return ret;
    }

    ret = hal_pwma_start(im_pwma_hal(adapter));
    if (ret != IM_OK) {
        return ret;
    }

    /* FIFO non-empty only proves that a DMA word arrived. Keep the
     * amplifier disabled until PWMA reports that the first waveform event
     * has occurred, so the idle-low to PWM-level transition is inaudible. */
    {
        hal_pwma_status_t status = {0};
        uint64_t deadline_us = sys_time_get_us() + IM_PWMA_START_TIMEOUT_US;

        do {
            ret = hal_pwma_get_status(im_pwma_hal(adapter), &status);
            if (ret != IM_OK) {
                (void)hal_pwma_stop(im_pwma_hal(adapter));
                return ret;
            }
            if (status.is_first_wave) {
                break;
            }
            /* Yield so the playback producer thread can keep filling the PCM
             * ring while waiting for the first waveform. */
            os_msleep(1U);
        } while (sys_time_get_us() < deadline_us);

        if (!status.is_first_wave) {
            IM_LOGE("pwma adapter: FST_WAVE timeout (busy=%u working=%u "
                    "dma_fe=%u first_wave=%u dma_en=%u cnt_en=%u rst=%u)",
                    (unsigned int)status.is_busy,
                    (unsigned int)status.is_working,
                    (unsigned int)status.is_dma_fifo_empty,
                    (unsigned int)status.is_first_wave,
                    (unsigned int)status.is_dma_enabled,
                    (unsigned int)status.is_output_enabled,
                    (unsigned int)status.is_soft_reset_asserted);
            (void)hal_pwma_stop(im_pwma_hal(adapter));
            return IM_ERR_TIMEOUT;
        }
    }

    /* AUDIO_TH is a shadow register. Now CNT_EN is set and the first waveform
     * is running, latching it makes a changed carrier (for example 44.1 kHz)
     * take effect on the pin. */
    if (adapter->period_threshold_pending) {
        ret = hal_pwma_apply_update(im_pwma_hal(adapter));
        if (ret != IM_OK) {
            (void)hal_pwma_stop(im_pwma_hal(adapter));
            return ret;
        }
        adapter->period_threshold_pending = false;
        sys_time_delay_us(100U);
    }

    ret = im_pwma_speaker_enable_set(adapter, true);
    if (ret != IM_OK) {
        (void)hal_pwma_stop(im_pwma_hal(adapter));
    }
    return ret;
}

static error_code_t im_pwma_stop(im_audio_controller_t *controller,
                                 im_audio_stream_t stream)
{
    im_pwma_adapter_t *adapter = im_pwma_context_get(controller);
    error_code_t ret;

    if (stream != IM_AUDIO_STREAM_PLAYBACK) {
        return IM_ERR_UNSUPPORTED;
    }
    ret = im_pwma_speaker_enable_set(adapter, false);
    if (ret != IM_OK) {
        return ret;
    }

    /* Keep CNT_EN asserted until PDMA has stopped and PWMA has drained. */
    return IM_OK;
}

static error_code_t im_pwma_post_stop(im_audio_controller_t *controller,
                                      im_audio_stream_t stream)
{
    im_pwma_adapter_t *adapter = im_pwma_context_get(controller);
    hal_pwma_dma_config_t dma_config = {
        .dma_enable = false,
    };
    hal_pwma_status_t status;
    uint64_t deadline_us;
    error_code_t ret;

    if (stream != IM_AUDIO_STREAM_PLAYBACK) {
        return IM_ERR_UNSUPPORTED;
    }

    /* Let the final PWMA waveform drain after the PDMA channel is stopped. */
    sys_time_delay_ms(10U);

    /* The PDMA transport is stopped. Wait for PWMA FIFO empty first. */
    deadline_us = sys_time_get_us() + IM_PWMA_STOP_TIMEOUT_US;
    do {
        ret = hal_pwma_get_status(im_pwma_hal(adapter), &status);
        if (ret != IM_OK) {
            (void)hal_pwma_stop(im_pwma_hal(adapter));
            return ret;
        }
        if (status.is_dma_fifo_empty) {
            break;
        }
    } while (sys_time_get_us() < deadline_us);

    if (!status.is_dma_fifo_empty) {
        (void)hal_pwma_stop(im_pwma_hal(adapter));
        return IM_ERR_TIMEOUT;
    }

    /* Normal PWMA stop order: DMA_FE=1 -> DMA_EN=0. */
    ret = hal_pwma_configure_dma(im_pwma_hal(adapter), &dma_config);
    if (ret != IM_OK) {
        (void)hal_pwma_stop(im_pwma_hal(adapter));
        return ret;
    }

    deadline_us = sys_time_get_us() + IM_PWMA_STOP_TIMEOUT_US;
    do {
        ret = hal_pwma_get_status(im_pwma_hal(adapter), &status);
        if (ret != IM_OK) {
            (void)hal_pwma_stop(im_pwma_hal(adapter));
            return ret;
        }
        if (!status.is_busy && !status.is_working) {
            break;
        }
    } while (sys_time_get_us() < deadline_us);

    ret = hal_pwma_stop(im_pwma_hal(adapter));
    if (ret != IM_OK) {
        return ret;
    }
    if (status.is_busy || status.is_working) {
        return IM_ERR_TIMEOUT;
    }
    return IM_OK;
}

static const im_audio_controller_ops_t s_im_pwma_ops = {
    .init = im_pwma_init,
    .deinit = im_pwma_deinit,
    .configure_stream = im_pwma_configure_stream,
    .configure_dai = NULL,
    .unconfigure_stream = im_pwma_unconfigure_stream,
    .get_dma_endpoint = im_pwma_dma_endpoint_get,
    .configure_fifo_threshold = NULL,
    .start = im_pwma_start,
    .stop = im_pwma_stop,
    .post_stop = im_pwma_post_stop,
};

static hal_pwma_handle_t s_hal_pwma;

error_code_t im_pwma_adapter_register(im_pwma_adapter_t *adapter,
                                      im_pwma_instance_t instance,
                                      im_pwma_adapter_config_t *config)
{
    im_pwma_adapter_t default_adapter = {0};
    error_code_t ret;

    IM_PARAM_CHECK(adapter != NULL);
    IM_PARAM_CHECK(config != NULL);
    IM_PARAM_CHECK(instance == IM_PWMA_INSTANCE_0);
    IM_PARAM_CHECK(im_pwma_config_is_valid(config));

    ret = hal_pwma_handle_init(&s_hal_pwma, PWMA);
    if (ret != IM_OK) {
        return ret;
    }

    *adapter = default_adapter;
    adapter->controller.name = "pwma";
    adapter->controller.ops = &s_im_pwma_ops;
    adapter->controller.capabilities = &s_im_pwma_capabilities;
    adapter->controller.driver_data = adapter;
    adapter->controller.state = IM_AUDIO_CONTROLLER_STATE_RESET;
    adapter->hal = &s_hal_pwma;
    adapter->config = config;

    return IM_OK;
}

error_code_t im_pwma_adapter_state_get(const im_pwma_adapter_t *adapter,
                                       im_pwma_state_t *state_out)
{
    IM_PARAM_CHECK(adapter != NULL);
    IM_PARAM_CHECK(state_out != NULL);
    if (adapter->hal == NULL) {
        return IM_ERR_NOT_READY;
    }

    switch (im_pwma_hal(adapter)->state) {
    case HAL_PWMA_STATE_RESET:
        *state_out = IM_PWMA_STATE_RESET;
        break;
    case HAL_PWMA_STATE_READY:
        *state_out = IM_PWMA_STATE_READY;
        break;
    case HAL_PWMA_STATE_ACTIVE:
        *state_out = IM_PWMA_STATE_ACTIVE;
        break;
    default:
        return IM_ERR_NOT_READY;
    }
    return IM_OK;
}

error_code_t im_pwma_adapter_param_set(im_pwma_adapter_t *adapter,
                                       im_pwma_param_t param,
                                       uint32_t value)
{
    IM_PARAM_CHECK(adapter != NULL);
    IM_PARAM_CHECK(adapter->config != NULL);
    if (adapter->hal == NULL) {
        return IM_ERR_NOT_READY;
    }

    if (im_pwma_hal(adapter)->state != HAL_PWMA_STATE_RESET) {
        return IM_ERR_BUSY;
    }

    switch (param) {
    case IM_PWMA_PARAM_PRESCAL:
        if ((value & ~PWMA_AUDIO_CON_PRESCALE_MASK) != 0U) {
            return IM_ERR_INVALID_PARAM;
        }
        adapter->config->prescaler = value;
        break;
    case IM_PWMA_PARAM_PERIOD_THRESHOLD:
        if ((value < 2U) || ((value & ~PWMA_AUDIO_TH_MASK) != 0U)) {
            return IM_ERR_INVALID_PARAM;
        }
        adapter->config->period_threshold = value;
        break;
    case IM_PWMA_PARAM_DATA_TYPE:
        if (value > (uint32_t)IM_PWMA_DATA_SIGNED) {
            return IM_ERR_INVALID_PARAM;
        }
        adapter->config->data_type = (value != 0U) ? IM_PWMA_DATA_SIGNED :
                                                     IM_PWMA_DATA_UNSIGNED;
        break;
    case IM_PWMA_PARAM_ENDIAN:
        if (value > (uint32_t)IM_PWMA_ENDIAN_BIG) {
            return IM_ERR_INVALID_PARAM;
        }
        adapter->config->endian = (value != 0U) ? IM_PWMA_ENDIAN_BIG :
                                                  IM_PWMA_ENDIAN_LITTLE;
        break;
    case IM_PWMA_PARAM_INIT_LEVEL:
        if (value > (uint32_t)IM_PWMA_LEVEL_HIGH) {
            return IM_ERR_INVALID_PARAM;
        }
        adapter->config->init_level = (value != 0U) ? IM_PWMA_LEVEL_HIGH :
                                                      IM_PWMA_LEVEL_LOW;
        break;
    case IM_PWMA_PARAM_IDLE_LEVEL:
        if (value > (uint32_t)IM_PWMA_LEVEL_HIGH) {
            return IM_ERR_INVALID_PARAM;
        }
        adapter->config->idle_level = (value != 0U) ? IM_PWMA_LEVEL_HIGH :
                                                      IM_PWMA_LEVEL_LOW;
        break;
    default:
        return IM_ERR_INVALID_PARAM;
    }
    return IM_OK;
}

error_code_t im_pwma_adapter_param_get(const im_pwma_adapter_t *adapter,
                                       im_pwma_param_t param,
                                       uint32_t *value_out)
{
    IM_PARAM_CHECK(adapter != NULL);
    IM_PARAM_CHECK(adapter->config != NULL);
    IM_PARAM_CHECK(value_out != NULL);

    switch (param) {
    case IM_PWMA_PARAM_PRESCAL:
        *value_out = adapter->config->prescaler;
        break;
    case IM_PWMA_PARAM_PERIOD_THRESHOLD:
        *value_out = adapter->config->period_threshold;
        break;
    case IM_PWMA_PARAM_DATA_TYPE:
        *value_out = (uint32_t)adapter->config->data_type;
        break;
    case IM_PWMA_PARAM_ENDIAN:
        *value_out = (uint32_t)adapter->config->endian;
        break;
    case IM_PWMA_PARAM_INIT_LEVEL:
        *value_out = (uint32_t)adapter->config->init_level;
        break;
    case IM_PWMA_PARAM_IDLE_LEVEL:
        *value_out = (uint32_t)adapter->config->idle_level;
        break;
    default:
        return IM_ERR_INVALID_PARAM;
    }
    return IM_OK;
}
