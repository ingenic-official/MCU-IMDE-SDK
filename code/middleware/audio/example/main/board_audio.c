#include "board_audio.h"

#include "codec_es8311.h"
#include "im_aic_adapter.h"
#include "im_audio_dma_transport.h"
#include "im_audio_pdma_backend.h"
#include "im_gpio.h"
#include "im_gpio_i2c.h"
#include "im_gpio_i2c_bus.h"
#include "im_log.h"
#include "im_pwma_adapter.h"
#include "im_utils.h"

#define AUDIO_EXAMPLE_AIC_RESET_TIMEOUT_US (10000U)
#define AUDIO_EXAMPLE_AIC_FIFO_THRESHOLD   (32U)
#define AUDIO_EXAMPLE_PWMA_FIFO_THRESHOLD  (0U)
#define AUDIO_EXAMPLE_PWMA_CLOCK_HZ        (200000000U)
#define AUDIO_EXAMPLE_PWMA_CARRIER_HZ      (48000U)
#define AUDIO_EXAMPLE_PWMA_PRESCALER       (0U)
#define AUDIO_EXAMPLE_PWMA_PERIOD_THRESHOLD \
    ((AUDIO_EXAMPLE_PWMA_CLOCK_HZ / \
      ((AUDIO_EXAMPLE_PWMA_PRESCALER + 1U) * AUDIO_EXAMPLE_PWMA_CARRIER_HZ)) + 1U)
#define AUDIO_EXAMPLE_ES8311_I2C_BUS_ID    (0U)

static const im_gpio_signal_t s_es8311_i2c_scl =
    IM_GPIO_SIGNAL(IM_GPIO_PORT_D, 3U, false);
static const im_gpio_signal_t s_es8311_i2c_sda =
    IM_GPIO_SIGNAL(IM_GPIO_PORT_D, 2U, false);
static const im_gpio_signal_t s_es8311_speaker_enable =
    IM_GPIO_SIGNAL(IM_GPIO_PORT_D, 4U, true);
static const im_gpio_signal_t s_pwma_speaker_enable =
    IM_GPIO_SIGNAL(IM_GPIO_PORT_A, 19U, true);

static error_code_t audio_example_speaker_enable_set(void *user_data,
                                                     bool enabled);

static const im_gpio_pinmux_config_t s_audio_pinmux[] = {
    IM_GPIO_PINMUX_CONFIG("I2S_MCLK",
                           IM_GPIO_PORT_C, 4U, IM_GPIO_FUNCTION_2,
                           IM_GPIO_PULL_NONE, IM_GPIO_SLEW_LOW,
                           IM_GPIO_DRIVE_STRENGTH_10MA, false),
    IM_GPIO_PINMUX_CONFIG("I2S_LRCK",
                           IM_GPIO_PORT_C, 5U, IM_GPIO_FUNCTION_2,
                           IM_GPIO_PULL_NONE, IM_GPIO_SLEW_LOW,
                           IM_GPIO_DRIVE_STRENGTH_10MA, false),
    IM_GPIO_PINMUX_CONFIG("I2S_BCLK",
                           IM_GPIO_PORT_C, 6U, IM_GPIO_FUNCTION_2,
                           IM_GPIO_PULL_NONE, IM_GPIO_SLEW_LOW,
                           IM_GPIO_DRIVE_STRENGTH_10MA, false),
    IM_GPIO_PINMUX_CONFIG("I2S_DO",
                           IM_GPIO_PORT_C, 7U, IM_GPIO_FUNCTION_2,
                           IM_GPIO_PULL_NONE, IM_GPIO_SLEW_LOW,
                           IM_GPIO_DRIVE_STRENGTH_10MA, false),
    IM_GPIO_PINMUX_CONFIG("I2S_DI",
                           IM_GPIO_PORT_C, 8U, IM_GPIO_FUNCTION_2,
                           IM_GPIO_PULL_NONE, IM_GPIO_SLEW_LOW,
                           IM_GPIO_DRIVE_STRENGTH_10MA, false),
    IM_GPIO_PINMUX_CONFIG("PWMA",
                           IM_GPIO_PORT_C, 15U, IM_GPIO_FUNCTION_2,
                           IM_GPIO_PULL_NONE, IM_GPIO_SLEW_LOW,
                           IM_GPIO_DRIVE_STRENGTH_10MA, false),
    IM_GPIO_PINMUX_CONFIG("GPIO_I2C_SDA",
                           IM_GPIO_PORT_D, 2U, IM_GPIO_FUNCTION_INPUT,
                           IM_GPIO_PULL_UP, IM_GPIO_SLEW_LOW,
                           IM_GPIO_DRIVE_STRENGTH_10MA, false),
    IM_GPIO_PINMUX_CONFIG("GPIO_I2C_SCL",
                           IM_GPIO_PORT_D, 3U, IM_GPIO_FUNCTION_INPUT,
                           IM_GPIO_PULL_UP, IM_GPIO_SLEW_LOW,
                           IM_GPIO_DRIVE_STRENGTH_10MA, false),
    IM_GPIO_PINMUX_CONFIG("CODEC_SPK_EN",
                           IM_GPIO_PORT_D, 4U, IM_GPIO_FUNCTION_OUTPUT_LOW,
                           IM_GPIO_PULL_NONE, IM_GPIO_SLEW_LOW,
                           IM_GPIO_DRIVE_STRENGTH_10MA, false),
    IM_GPIO_PINMUX_CONFIG("PWMA_EN",
                           IM_GPIO_PORT_A, 19U, IM_GPIO_FUNCTION_OUTPUT_LOW,
                           IM_GPIO_PULL_NONE, IM_GPIO_SLEW_LOW,
                           IM_GPIO_DRIVE_STRENGTH_10MA, false),
    IM_GPIO_PINMUX_CONFIG("UART0_RXD",
                           IM_GPIO_PORT_D, 8U, IM_GPIO_FUNCTION_0,
                           IM_GPIO_PULL_NONE, IM_GPIO_SLEW_LOW,
                           IM_GPIO_DRIVE_STRENGTH_10MA, false),
    IM_GPIO_PINMUX_CONFIG("UART0_TXD",
                           IM_GPIO_PORT_D, 9U, IM_GPIO_FUNCTION_0,
                           IM_GPIO_PULL_NONE, IM_GPIO_SLEW_LOW,
                           IM_GPIO_DRIVE_STRENGTH_10MA, false),
};

static im_aic_adapter_config_t s_aic_config = {
    .connection = {
        .wire_mode = IM_AIC_WIRE_MODE_4,
        .playback_codec = IM_AIC_CODEC_EXTERNAL,
        .capture_codec = IM_AIC_CODEC_EXTERNAL,
        .playback_clock_role = IM_AIC_CLOCK_MASTER,
        .capture_clock_role = IM_AIC_CLOCK_MASTER,
    },
    .reset_timeout_us = AUDIO_EXAMPLE_AIC_RESET_TIMEOUT_US,
    .sample_signedness = IM_AIC_SAMPLE_SIGNED,
    .playback_underrun_output = IM_AIC_UNDERRUN_OUTPUT_ZERO,
    .mono_capture_channel = IM_AIC_CAPTURE_LEFT,
    .capture_endian = IM_AIC_ENDIAN_LITTLE,
    .playback_packed_16bit = false,
    .playback_packed_lr_swap = false,
    .playback_mono_to_stereo = true,
    .playback_endian_swap = false,
    .capture_echo_cancellation = false,
};

static im_audio_dai_bus_config_t s_es8311_dai_bus = {
    .format = IM_AUDIO_DAI_FORMAT_I2S,
    .bit_clock_role = IM_AUDIO_DAI_CLOCK_CODEC_SLAVE,
    .frame_clock_role = IM_AUDIO_DAI_CLOCK_CODEC_SLAVE,
    .bit_clock_polarity = IM_AUDIO_DAI_CLOCK_POLARITY_NORMAL,
    .frame_clock_polarity = IM_AUDIO_DAI_CLOCK_POLARITY_NORMAL,
    .channel_order = IM_AUDIO_DAI_CHANNEL_ORDER_LEFT_FIRST,
};

static im_pwma_adapter_config_t s_pwma_config = {
    .data_type = IM_PWMA_DATA_SIGNED,
    .endian = IM_PWMA_ENDIAN_LITTLE,
    .init_level = IM_PWMA_LEVEL_LOW,
    .idle_level = IM_PWMA_LEVEL_LOW,
    .prescaler = AUDIO_EXAMPLE_PWMA_PRESCALER,
    .period_threshold = AUDIO_EXAMPLE_PWMA_PERIOD_THRESHOLD,
    .module_clock_hz = AUDIO_EXAMPLE_PWMA_CLOCK_HZ,
    .speaker_enable_set = audio_example_speaker_enable_set,
    .speaker_user_data = (void *)&s_pwma_speaker_enable,
};

static im_aic_adapter_t s_aic_adapter;
static im_pwma_adapter_t s_pwma_adapter;
static im_gpio_i2c_t s_es8311_gpio_i2c;
static im_i2c_bus_t s_es8311_i2c_bus;
static im_i2c_device_t *s_es8311_i2c_device;
static codec_es8311_config_t s_es8311_config;
static codec_es8311_device_t s_es8311;
static im_audio_dma_transport_t s_aic_play_transport;
static im_audio_dma_transport_t s_aic_cap_transport;
static im_audio_dma_transport_t s_pwma_play_transport;
static im_audio_pdma_backend_t s_aic_play_backend;
static im_audio_pdma_backend_t s_aic_cap_backend;
static im_audio_pdma_backend_t s_pwma_play_backend;
static im_audio_stream_transport_t s_aic_play_transport_desc;
static im_audio_stream_transport_t s_aic_cap_transport_desc;
static im_audio_stream_transport_t s_pwma_play_transport_desc;

static audio_device_t s_audio_devices[] = {
    {
        .name = "es8311-playback",
        .controller = &s_aic_adapter.controller,
        .codec = &s_es8311.device,
        .direction = AUDIO_DIRECTION_PLAYBACK,
        .dai_bus = &s_es8311_dai_bus,
        .transport = &s_aic_play_transport_desc,
        .clock_domain_id = AUDIO_CLOCK_DOMAIN_LOCAL_MTIME,
    },
    {
        .name = "es8311-capture",
        .controller = &s_aic_adapter.controller,
        .codec = &s_es8311.device,
        .direction = AUDIO_DIRECTION_CAPTURE,
        .dai_bus = &s_es8311_dai_bus,
        .transport = &s_aic_cap_transport_desc,
        .clock_domain_id = AUDIO_CLOCK_DOMAIN_LOCAL_MTIME,
    },
    {
        .name = "pwma-playback",
        .controller = &s_pwma_adapter.controller,
        .codec = NULL,
        .direction = AUDIO_DIRECTION_PLAYBACK,
        .dai_bus = NULL,
        .transport = &s_pwma_play_transport_desc,
        .clock_domain_id = AUDIO_CLOCK_DOMAIN_LOCAL_MTIME,
    },
};

static const board_audio_config_t s_board_audio_config = {
    .devices = s_audio_devices,
    .device_count = (uint32_t)IM_ARRAY_SIZE(s_audio_devices),
};

static gpio_regs_t *audio_example_gpio_port_get(im_gpio_port_t port)
{
    switch (port) {
    case IM_GPIO_PORT_A:
        return GPIOA;
    case IM_GPIO_PORT_B:
        return GPIOB;
    case IM_GPIO_PORT_C:
        return GPIOC;
    case IM_GPIO_PORT_D:
        return GPIOD;
    case IM_GPIO_PORT_E:
        return GPIOE;
    default:
        return NULL;
    }
}

static error_code_t audio_example_speaker_enable_set(void *user_data,
                                                     bool enabled)
{
    const im_gpio_signal_t *speaker_enable =
        (const im_gpio_signal_t *)user_data;

    if (speaker_enable == NULL) {
        return IM_ERR_INVALID_PARAM;
    }
    return enabled ? im_gpio_signal_enable(speaker_enable) :
                     im_gpio_signal_disable(speaker_enable);
}

static error_code_t audio_example_es8311_i2c_register(void)
{
    error_code_t ret;

    im_gpio_i2c_struct_init(&s_es8311_gpio_i2c);
    s_es8311_gpio_i2c.scl_gpiox =
        audio_example_gpio_port_get(s_es8311_i2c_scl.port);
    s_es8311_gpio_i2c.scl_pin_mask =
        (uint32_t)1UL << s_es8311_i2c_scl.pin_index;
    s_es8311_gpio_i2c.sda_gpiox =
        audio_example_gpio_port_get(s_es8311_i2c_sda.port);
    s_es8311_gpio_i2c.sda_pin_mask =
        (uint32_t)1UL << s_es8311_i2c_sda.pin_index;
    if ((s_es8311_gpio_i2c.scl_gpiox == NULL) ||
        (s_es8311_gpio_i2c.sda_gpiox == NULL)) {
        return IM_ERR_INVALID_PARAM;
    }

    ret = im_gpio_i2c_bus_register(&s_es8311_i2c_bus,
                                   AUDIO_EXAMPLE_ES8311_I2C_BUS_ID,
                                   "audio-example-es8311",
                                   &s_es8311_gpio_i2c);
    if (ret != IM_OK) {
        return ret;
    }

    ret = im_i2c_device_register(&s_es8311_i2c_device,
                                 AUDIO_EXAMPLE_ES8311_I2C_BUS_ID,
                                 0x18U,
                                 "audio-example-es8311");
    if (ret != IM_OK) {
        (void)im_gpio_i2c_bus_unregister(&s_es8311_i2c_bus);
        return ret;
    }
    return IM_OK;
}

static error_code_t audio_example_es8311_register(void)
{
    error_code_t ret;

    ret = audio_example_es8311_i2c_register();
    if (ret != IM_OK) {
        return ret;
    }

    s_es8311_config = (codec_es8311_config_t){
        .platform = {
            .i2c_device = s_es8311_i2c_device,
            .user_data = (void *)&s_es8311_speaker_enable,
            .speaker_enable_set = audio_example_speaker_enable_set,
        },
        .initial_adc_gain_code = 0xF5U,
        .initial_dac_gain_code = 0xBFU,
    };
    ret = codec_es8311_device_register(&s_es8311, &s_es8311_config);
    if (ret != IM_OK) {
        (void)im_i2c_device_unregister(s_es8311_i2c_device);
        s_es8311_i2c_device = NULL;
        (void)im_gpio_i2c_bus_unregister(&s_es8311_i2c_bus);
    }
    return ret;
}

static error_code_t audio_example_transport_register(
    im_audio_dma_transport_t *transport,
    im_audio_pdma_backend_t *backend,
    im_audio_stream_transport_t *transport_desc,
    im_audio_controller_t *controller,
    im_audio_stream_t stream,
    uint32_t fifo_threshold)
{
    error_code_t ret;

    ret = im_audio_pdma_backend_init(backend);
    if (ret != IM_OK) {
        return ret;
    }
    ret = im_audio_dma_transport_register(transport,
                                          controller,
                                          stream,
                                          fifo_threshold,
                                          &im_audio_pdma_backend_ops,
                                          backend);
    if (ret != IM_OK) {
        return ret;
    }

    transport_desc->ops = &im_audio_dma_transport_provider_ops;
    transport_desc->context = transport;
    transport_desc->transfer_mode = IM_AUDIO_TRANSFER_DMA;
    return IM_OK;
}

static error_code_t audio_example_apply_pinmux_shared(void)
{
    error_code_t ret;
    uint32_t index;

    for (index = 0U; index < IM_ARRAY_SIZE(s_audio_pinmux); index++) {
        const im_gpio_pinmux_config_t *entry = &s_audio_pinmux[index];

        ret = im_gpio_request_pin(entry->pin.port,
                                  entry->pin.pin_index,
                                  entry->owner);
        if ((ret == IM_OK) || (ret == IM_ERR_BUSY)) {
            ret = im_gpio_configure_pin(&entry->pin);
        }
        if (ret != IM_OK) {
            return ret;
        }
    }
    return IM_OK;
}

error_code_t board_audio_register(void)
{
    static bool s_registered;
    bool es8311_registered = false;
    error_code_t ret;

    if (s_registered) {
        return IM_OK;
    }

    ret = audio_example_apply_pinmux_shared();
    if (ret != IM_OK) {
        IM_LOGE("Audio example board: pinmux failed ret=%d", (int)ret);
        return ret;
    }

    ret = im_aic_adapter_register(&s_aic_adapter,
                                  IM_AIC_INSTANCE_0,
                                  &s_aic_config);
    if (ret != IM_OK) {
        IM_LOGE("Audio example board: AIC register failed ret=%d", (int)ret);
        goto fail;
    }

    ret = audio_example_es8311_register();
    if (ret != IM_OK) {
        IM_LOGE("Audio example board: ES8311 register failed ret=%d", (int)ret);
        goto fail;
    }
    es8311_registered = true;

    ret = im_pwma_adapter_register(&s_pwma_adapter,
                                   IM_PWMA_INSTANCE_0,
                                   &s_pwma_config);
    if (ret != IM_OK) {
        IM_LOGE("Audio example board: PWMA register failed ret=%d", (int)ret);
        goto fail;
    }

    ret = audio_example_transport_register(&s_aic_play_transport,
                                           &s_aic_play_backend,
                                           &s_aic_play_transport_desc,
                                           &s_aic_adapter.controller,
                                           IM_AUDIO_STREAM_PLAYBACK,
                                           AUDIO_EXAMPLE_AIC_FIFO_THRESHOLD);
    if (ret != IM_OK) {
        IM_LOGE("Audio example board: AIC playback transport failed ret=%d", (int)ret);
        goto fail;
    }
    ret = audio_example_transport_register(&s_aic_cap_transport,
                                           &s_aic_cap_backend,
                                           &s_aic_cap_transport_desc,
                                           &s_aic_adapter.controller,
                                           IM_AUDIO_STREAM_CAPTURE,
                                           AUDIO_EXAMPLE_AIC_FIFO_THRESHOLD);
    if (ret != IM_OK) {
        IM_LOGE("Audio example board: AIC capture transport failed ret=%d", (int)ret);
        goto fail;
    }
    ret = audio_example_transport_register(&s_pwma_play_transport,
                                           &s_pwma_play_backend,
                                           &s_pwma_play_transport_desc,
                                           &s_pwma_adapter.controller,
                                           IM_AUDIO_STREAM_PLAYBACK,
                                           AUDIO_EXAMPLE_PWMA_FIFO_THRESHOLD);
    if (ret != IM_OK) {
        IM_LOGE("Audio example board: PWMA transport failed ret=%d", (int)ret);
        goto fail;
    }

    s_registered = true;
    return IM_OK;

fail:
    if (es8311_registered) {
        if (s_es8311_i2c_device != NULL) {
            (void)im_i2c_device_unregister(s_es8311_i2c_device);
            s_es8311_i2c_device = NULL;
        }
        (void)im_gpio_i2c_bus_unregister(&s_es8311_i2c_bus);
    }
    return ret;
}

const board_audio_config_t *board_audio_config_get(void)
{
    return &s_board_audio_config;
}
