/*
 * Audio core stream implementation.
 *
 * Opens board-declared audio_device_t records, owns the per-stream static pool,
 * and performs the controller/codec sequencing for one direction. The old
 * link/registry layers are gone: a device record carries the controller, the
 * optional codec, the DAI wiring, and the transport resource as pure data.
 */

#include "audio/audio.h"
#include "audio/audio_ext.h"

#include "irqflags.h"
#include "im_check.h"
#include "im_config.h"
#include "im_time.h"
#include "im_audio_util.h"
#include "audio_internal.h"
#include "os/thread.h"

#if defined(CONFIG_DEVICE_AUDIO_CODEC)
#include "audio_codec.h"
#endif

#if defined(CONFIG_MIDDLEWARE_AUDIO_BOARD)
#include "board_audio.h"
#endif

#ifndef CONFIG_MIDDLEWARE_AUDIO_CORE_MAX_STREAMS
#define CONFIG_MIDDLEWARE_AUDIO_CORE_MAX_STREAMS 4U
#endif

#define AUDIO_EVENT_MASK_ALL \
    ((uint32_t)AUDIO_EVENT_PERIOD_DONE | \
     (uint32_t)AUDIO_EVENT_XRUN | \
     (uint32_t)AUDIO_EVENT_STATE_CHANGED | \
     (uint32_t)AUDIO_EVENT_ERROR)

struct audio_stream {
    /** Board-declared directional device opened by this stream. */
    audio_device_t *device;
    /** Basic ring/transport state machine. */
    im_audio_stream_handle_t basic;
    thread_ptr_t waiting_thread;
    volatile uint32_t pending_events;
    audio_stream_state_t state;
    audio_direction_t direction;
    bool transport_attached;
};

static audio_stream_t s_audio_streams[CONFIG_MIDDLEWARE_AUDIO_CORE_MAX_STREAMS];

static void audio_stream_notify(im_audio_stream_handle_t *basic,
                                uint32_t notify_mask,
                                void *user_data)
{
    audio_stream_t *stream = (audio_stream_t *)user_data;
    thread_ptr_t waiting_thread;
    uint32_t events = 0U;
    irq_flags_t irq_state;

    if ((stream == NULL) || (basic != &stream->basic)) {
        return;
    }
    if ((notify_mask & IM_AUDIO_STREAM_NOTIFY_PERIOD_COMPLETE) != 0U) {
        events |= (uint32_t)AUDIO_EVENT_PERIOD_DONE;
    }
    if ((notify_mask & IM_AUDIO_STREAM_NOTIFY_XRUN) != 0U) {
        events |= (uint32_t)AUDIO_EVENT_XRUN |
                  (uint32_t)AUDIO_EVENT_STATE_CHANGED;
    }
    if ((notify_mask & IM_AUDIO_STREAM_NOTIFY_ERROR) != 0U) {
        events |= (uint32_t)AUDIO_EVENT_ERROR |
                  (uint32_t)AUDIO_EVENT_STATE_CHANGED;
    }
    if (events == 0U) {
        return;
    }

    local_irq_save(irq_state);
    stream->pending_events |= events;
    waiting_thread = stream->waiting_thread;
    local_irq_restore(irq_state);
    if (waiting_thread != NULL) {
        os_thread_wakeup(waiting_thread);
    }
}

static void audio_stream_pending_events_clear(audio_stream_t *stream)
{
    irq_flags_t irq_state;

    local_irq_save(irq_state);
    stream->pending_events = 0U;
    local_irq_restore(irq_state);
}

static uint32_t audio_stream_pending_events_take(audio_stream_t *stream,
                                                 uint32_t event_mask)
{
    uint32_t events;
    irq_flags_t irq_state;

    local_irq_save(irq_state);
    events = stream->pending_events & event_mask;
    stream->pending_events &= ~events;
    local_irq_restore(irq_state);
    return events;
}

static bool audio_stream_is_open(const audio_stream_t *stream)
{
    uint32_t index;

    if (stream == NULL) {
        return false;
    }
    for (index = 0U; index < CONFIG_MIDDLEWARE_AUDIO_CORE_MAX_STREAMS;
         index++) {
        if ((stream == &s_audio_streams[index]) &&
            (stream->device != NULL) &&
            (stream->state != AUDIO_STREAM_STATE_CLOSED)) {
            return true;
        }
    }
    return false;
}

static audio_stream_state_t audio_stream_state_from_basic(const audio_stream_t *stream)
{
    switch (stream->basic.state) {
    case IM_AUDIO_STREAM_STATE_RESET:
        return AUDIO_STREAM_STATE_OPEN;
    case IM_AUDIO_STREAM_STATE_CONFIGURED:
        return AUDIO_STREAM_STATE_CONFIGURED;
    case IM_AUDIO_STREAM_STATE_PREPARED:
        return AUDIO_STREAM_STATE_PREPARED;
    case IM_AUDIO_STREAM_STATE_RUNNING:
        return AUDIO_STREAM_STATE_RUNNING;
    case IM_AUDIO_STREAM_STATE_XRUN:
        return AUDIO_STREAM_STATE_XRUN;
    case IM_AUDIO_STREAM_STATE_ERROR:
    default:
        return AUDIO_STREAM_STATE_ERROR;
    }
}

static audio_stream_state_t audio_stream_state_sync(audio_stream_t *stream)
{
    if (stream->state != AUDIO_STREAM_STATE_ERROR) {
        stream->state = audio_stream_state_from_basic(stream);
    }
    return stream->state;
}

static audio_stream_t *audio_stream_slot_get(void)
{
    uint32_t index;

    for (index = 0U; index < CONFIG_MIDDLEWARE_AUDIO_CORE_MAX_STREAMS;
         index++) {
        if ((s_audio_streams[index].device == NULL) &&
            (s_audio_streams[index].state == AUDIO_STREAM_STATE_CLOSED)) {
            return &s_audio_streams[index];
        }
    }
    return NULL;
}

static audio_stream_t *audio_device_stream_get(const audio_device_t *device)
{
    uint32_t index;

    for (index = 0U; index < CONFIG_MIDDLEWARE_AUDIO_CORE_MAX_STREAMS;
         index++) {
        audio_stream_t *stream = &s_audio_streams[index];

        if ((stream->device == device) &&
            (stream->state != AUDIO_STREAM_STATE_CLOSED)) {
            return stream;
        }
    }
    return NULL;
}

static audio_stream_t *audio_controller_stream_get(const im_audio_controller_t *controller,
                                                   audio_direction_t direction)
{
    uint32_t index;

    for (index = 0U; index < CONFIG_MIDDLEWARE_AUDIO_CORE_MAX_STREAMS;
         index++) {
        audio_stream_t *stream = &s_audio_streams[index];

        if ((stream->device != NULL) &&
            (stream->device->controller == controller) &&
            (stream->direction == direction) &&
            (stream->state != AUDIO_STREAM_STATE_CLOSED)) {
            return stream;
        }
    }
    return NULL;
}

static bool audio_stream_format_is_equal(const im_audio_stream_format_t *left,
                                         const im_audio_stream_format_t *right)
{
    return (left->sample_rate == right->sample_rate) &&
           (left->sample_width == right->sample_width) &&
           (left->channels == right->channels);
}

static bool audio_device_is_valid(const audio_device_t *device)
{
    const im_audio_stream_transport_t *transport;
    const im_audio_controller_capabilities_t *capabilities;
    bool codec_present;
    bool dai_present;

    if ((device == NULL) || (device->controller == NULL) ||
        (device->controller->capabilities == NULL) ||
        !im_audio_stream_is_single(device->direction) ||
        ((uint32_t)device->state > (uint32_t)AUDIO_DEVICE_STATE_ERROR)) {
        return false;
    }

    capabilities = device->controller->capabilities;
    if ((capabilities->stream_mask & (uint32_t)device->direction) == 0U) {
        return false;
    }

    codec_present = (device->codec != NULL);
    dai_present = (device->dai_bus != NULL);
    if (device->direction == AUDIO_DIRECTION_LOOP) {
        if (codec_present || dai_present) {
            return false;
        }
    } else if (codec_present && !dai_present) {
        return false;
    }

    transport = device->transport;
    if ((transport == NULL) || (transport->ops == NULL) ||
        (transport->ops->attach == NULL) ||
        (transport->ops->detach == NULL) ||
        (transport->context == NULL) ||
        !im_audio_transfer_mode_is_single(transport->transfer_mode) ||
        ((capabilities->transfer_mode_mask &
          (uint32_t)transport->transfer_mode) == 0U)) {
        return false;
    }
    return true;
}

#if defined(CONFIG_DEVICE_AUDIO_CODEC)
static error_code_t audio_device_codec_init(audio_device_t *device,
                                            bool *initialized)
{
    error_code_t ret;

    if (device->codec == NULL) {
        return IM_OK;
    }
    if (device->codec->state == AUDIO_CODEC_STATE_RESET) {
        ret = audio_codec_init(device->codec);
        if (ret != IM_OK) {
            return ret;
        }
        *initialized = true;
    } else if (device->codec->state != AUDIO_CODEC_STATE_READY) {
        return IM_ERR_NOT_READY;
    }
    return IM_OK;
}
#endif

static error_code_t audio_device_init(audio_device_t *device)
{
    error_code_t ret;
#if defined(CONFIG_DEVICE_AUDIO_CODEC)
    bool codec_initialized = false;
    bool controller_initialized = false;
    /* With the codec as clock master its BCLK/LRCK must already run before the
     * AIC (clock slave) reset is released, so the codec is initialized first.
     * Codecs whose register/clock domain comes from the SoC audio clock are the
     * exception: they can only be brought up after the controller enabled that
     * clock domain, so they keep the controller-first order. */
    bool codec_first =
        (device->dai_bus != NULL) &&
        (device->dai_bus->bit_clock_role == IM_AUDIO_DAI_CLOCK_CODEC_MASTER) &&
        !device->dai_bus->codec_clock_from_soc;
#endif

    if (device->state != AUDIO_DEVICE_STATE_RESET) {
        return IM_ERR_BUSY;
    }

#if defined(CONFIG_DEVICE_AUDIO_CODEC)
    if (codec_first) {
        ret = audio_device_codec_init(device, &codec_initialized);
        if (ret != IM_OK) {
            return ret;
        }
    }
#endif

    /* A controller may be shared by several devices; initialize it only once
     * and skip the already-READY case. */
    if (device->controller->state == IM_AUDIO_CONTROLLER_STATE_RESET) {
        ret = im_audio_controller_init(device->controller);
        if (ret != IM_OK) {
#if defined(CONFIG_DEVICE_AUDIO_CODEC)
            if (codec_initialized &&
                (audio_codec_deinit(device->codec) != IM_OK)) {
                device->state = AUDIO_DEVICE_STATE_ERROR;
            }
#endif
            return ret;
        }
#if defined(CONFIG_DEVICE_AUDIO_CODEC)
        controller_initialized = true;
#endif
    } else if (device->controller->state != IM_AUDIO_CONTROLLER_STATE_READY) {
#if defined(CONFIG_DEVICE_AUDIO_CODEC)
        if (codec_initialized) {
            (void)audio_codec_deinit(device->codec);
        }
#endif
        return IM_ERR_NOT_READY;
    }

#if defined(CONFIG_DEVICE_AUDIO_CODEC)
    if (!codec_first) {
        ret = audio_device_codec_init(device, &codec_initialized);
        if (ret != IM_OK) {
            if (controller_initialized &&
                (im_audio_controller_deinit(device->controller) != IM_OK)) {
                    device->state = AUDIO_DEVICE_STATE_ERROR;
            }
            return ret;
        }
    }
#endif

    device->configured = false;
    device->active = false;
    device->state = AUDIO_DEVICE_STATE_READY;
    return IM_OK;
}

static error_code_t audio_device_stream_configure(audio_device_t *device,
                                                  const im_audio_stream_format_t *format)
{
    error_code_t ret;

    if (device->active) {
        return IM_ERR_BUSY;
    }

    device->configured = false;
    ret = im_audio_controller_stream_configure(device->controller,
                                               device->direction,
                                               format);
    if (ret != IM_OK) {
        if (im_audio_controller_stream_unconfigure(device->controller,
                                                   device->direction) != IM_OK) {
            device->state = AUDIO_DEVICE_STATE_ERROR;
        }
        return ret;
    }
    device->configured = true;
    return IM_OK;
}

#if defined(CONFIG_DEVICE_AUDIO_CODEC)
static error_code_t audio_device_codec_stream_convert(audio_direction_t direction,
                                                      audio_codec_stream_t *stream_out)
{
    switch (direction) {
    case AUDIO_DIRECTION_PLAYBACK:
        *stream_out = AUDIO_CODEC_STREAM_PLAYBACK;
        return IM_OK;
    case AUDIO_DIRECTION_CAPTURE:
        *stream_out = AUDIO_CODEC_STREAM_CAPTURE;
        return IM_OK;
    default:
        return IM_ERR_UNSUPPORTED;
    }
}

static error_code_t audio_device_codec_format_convert(im_audio_dai_format_t format,
                                                      audio_codec_dai_format_t *format_out)
{
    switch (format) {
    case IM_AUDIO_DAI_FORMAT_I2S:
        *format_out = AUDIO_CODEC_DAI_FORMAT_I2S;
        return IM_OK;
    case IM_AUDIO_DAI_FORMAT_LEFT_JUSTIFIED:
        *format_out = AUDIO_CODEC_DAI_FORMAT_LEFT_JUSTIFIED;
        return IM_OK;
    case IM_AUDIO_DAI_FORMAT_RIGHT_JUSTIFIED:
        *format_out = AUDIO_CODEC_DAI_FORMAT_RIGHT_JUSTIFIED;
        return IM_OK;
    case IM_AUDIO_DAI_FORMAT_PCM_A:
        *format_out = AUDIO_CODEC_DAI_FORMAT_PCM_A;
        return IM_OK;
    case IM_AUDIO_DAI_FORMAT_PCM_B:
        *format_out = AUDIO_CODEC_DAI_FORMAT_PCM_B;
        return IM_OK;
    default:
        return IM_ERR_UNSUPPORTED;
    }
}

static error_code_t audio_device_codec_clock_role_convert(im_audio_dai_clock_role_t role,
                                                          audio_codec_clock_role_t *role_out)
{
    switch (role) {
    case IM_AUDIO_DAI_CLOCK_CODEC_SLAVE:
        *role_out = AUDIO_CODEC_CLOCK_SLAVE;
        return IM_OK;
    case IM_AUDIO_DAI_CLOCK_CODEC_MASTER:
        *role_out = AUDIO_CODEC_CLOCK_MASTER;
        return IM_OK;
    default:
        return IM_ERR_UNSUPPORTED;
    }
}

static error_code_t audio_device_codec_polarity_convert(im_audio_dai_clock_polarity_t polarity,
                                                        audio_codec_clock_polarity_t *polarity_out)
{
    switch (polarity) {
    case IM_AUDIO_DAI_CLOCK_POLARITY_NORMAL:
        *polarity_out = AUDIO_CODEC_CLOCK_POLARITY_NORMAL;
        return IM_OK;
    case IM_AUDIO_DAI_CLOCK_POLARITY_INVERTED:
        *polarity_out = AUDIO_CODEC_CLOCK_POLARITY_INVERTED;
        return IM_OK;
    default:
        return IM_ERR_UNSUPPORTED;
    }
}

static error_code_t audio_device_codec_channel_order_convert(im_audio_dai_channel_order_t order,
                                                             audio_codec_channel_order_t *order_out)
{
    switch (order) {
    case IM_AUDIO_DAI_CHANNEL_ORDER_LEFT_FIRST:
        *order_out = AUDIO_CODEC_CHANNEL_LEFT_FIRST;
        return IM_OK;
    case IM_AUDIO_DAI_CHANNEL_ORDER_RIGHT_FIRST:
        *order_out = AUDIO_CODEC_CHANNEL_RIGHT_FIRST;
        return IM_OK;
    default:
        return IM_ERR_UNSUPPORTED;
    }
}

static error_code_t audio_device_codec_dai_config_build(const im_audio_dai_config_t *config,
                                                        audio_codec_dai_config_t *codec_config_out)
{
    error_code_t ret;

    ret = audio_device_codec_format_convert(config->bus.format,
                                            &codec_config_out->format);
    if (ret != IM_OK) {
        return ret;
    }
    ret = audio_device_codec_clock_role_convert(
        config->bus.bit_clock_role,
        &codec_config_out->bit_clock_role);
    if (ret != IM_OK) {
        return ret;
    }
    ret = audio_device_codec_clock_role_convert(
        config->bus.frame_clock_role,
        &codec_config_out->frame_clock_role);
    if (ret != IM_OK) {
        return ret;
    }
    ret = audio_device_codec_polarity_convert(
        config->bus.bit_clock_polarity,
        &codec_config_out->bit_clock_polarity);
    if (ret != IM_OK) {
        return ret;
    }
    ret = audio_device_codec_polarity_convert(
        config->bus.frame_clock_polarity,
        &codec_config_out->frame_clock_polarity);
    if (ret != IM_OK) {
        return ret;
    }
    ret = audio_device_codec_channel_order_convert(
        config->bus.channel_order,
        &codec_config_out->channel_order);
    if (ret != IM_OK) {
        return ret;
    }

    codec_config_out->sample_rate_hz =
        (uint32_t)config->stream_format.sample_rate;
    codec_config_out->sample_width_bits =
        (uint8_t)config->stream_format.sample_width;
    codec_config_out->channels = config->stream_format.channels;
    return IM_OK;
}

static error_code_t audio_device_dai_configure(audio_device_t *device,
                                               const im_audio_dai_config_t *config)
{
    audio_codec_dai_config_t codec_config = {0};
    audio_codec_stream_t codec_stream = AUDIO_CODEC_STREAM_CAPTURE;
    error_code_t ret;

    if (device->active) {
        return IM_ERR_BUSY;
    }

    if (device->codec != NULL) {
        ret = audio_device_codec_stream_convert(device->direction,
                                                &codec_stream);
        if (ret != IM_OK) {
            return ret;
        }
        ret = audio_device_codec_dai_config_build(config, &codec_config);
        if (ret != IM_OK) {
            return ret;
        }
    }

    device->configured = false;
    ret = im_audio_controller_dai_configure(device->controller,
                                            device->direction,
                                            config);
    if (ret != IM_OK) {
        if (im_audio_controller_stream_unconfigure(device->controller,
                                                   device->direction) != IM_OK) {
            device->state = AUDIO_DEVICE_STATE_ERROR;
        }
        return ret;
    }
    if (device->codec != NULL) {
        ret = audio_codec_configure_dai(device->codec,
                                        codec_stream,
                                        &codec_config);
        if (ret != IM_OK) {
            if (im_audio_controller_stream_unconfigure(device->controller,
                                                       device->direction) != IM_OK) {
                device->state = AUDIO_DEVICE_STATE_ERROR;
            }
            return ret;
        }
    }
    device->configured = true;
    return IM_OK;
}
#endif /* CONFIG_DEVICE_AUDIO_CODEC */

static error_code_t audio_device_configure(audio_device_t *device,
                                           const im_audio_stream_format_t *format)
{
    if (device->direction == AUDIO_DIRECTION_LOOP) {
        audio_stream_t *playback = audio_controller_stream_get(
            device->controller,
            AUDIO_DIRECTION_PLAYBACK);

        /* LOOP borrows the playback path on the same controller and must
         * match its configured format. */
        if ((playback == NULL) || !playback->device->configured ||
            !audio_stream_format_is_equal(&playback->basic.config.format,
                                          format)) {
            return IM_ERR_NOT_READY;
        }
        return IM_OK;
    }
    if (device->dai_bus != NULL) {
#if defined(CONFIG_DEVICE_AUDIO_CODEC)
        im_audio_dai_config_t dai_config = {
            .stream_format = *format,
            .bus = *device->dai_bus,
        };

        return audio_device_dai_configure(device, &dai_config);
#else
        return IM_ERR_UNSUPPORTED;
#endif
    }
    return audio_device_stream_configure(device, format);
}

static error_code_t audio_device_unconfigure(audio_device_t *device)
{
    if (device->direction == AUDIO_DIRECTION_LOOP) {
        return IM_OK;
    }
    if (device->state != AUDIO_DEVICE_STATE_READY) {
        return IM_ERR_NOT_READY;
    }
    if (device->active) {
        return IM_ERR_BUSY;
    }
    return im_audio_controller_stream_unconfigure(device->controller,
                                                  device->direction);
}

static error_code_t audio_device_start_precheck(const audio_device_t *device)
{
    const im_audio_controller_capabilities_t *capabilities;

    if (device->state != AUDIO_DEVICE_STATE_READY) {
        return IM_ERR_NOT_READY;
    }
    if (device->controller->state != IM_AUDIO_CONTROLLER_STATE_READY) {
        return IM_ERR_NOT_READY;
    }
    if (device->active) {
        return IM_ERR_BUSY;
    }

    capabilities = device->controller->capabilities;
    if (capabilities == NULL) {
        return IM_ERR_INVALID_PARAM;
    }
    if ((capabilities->stream_mask & (uint32_t)device->direction) == 0U) {
        return IM_ERR_UNSUPPORTED;
    }
    if ((capabilities->transfer_mode_mask &
         (uint32_t)device->transport->transfer_mode) == 0U) {
        return IM_ERR_UNSUPPORTED;
    }
    if ((device->direction != AUDIO_DIRECTION_LOOP) && !device->configured) {
        return IM_ERR_NOT_READY;
    }
    return IM_OK;
}

static error_code_t audio_device_start(audio_device_t *device)
{
    error_code_t ret;

    ret = audio_device_start_precheck(device);
    if (ret != IM_OK) {
        return ret;
    }

#if defined(CONFIG_DEVICE_AUDIO_CODEC)
    if (device->codec != NULL) {
        audio_codec_stream_t codec_stream;

        ret = audio_device_codec_stream_convert(device->direction,
                                                &codec_stream);
        if (ret != IM_OK) {
            return ret;
        }
        if (device->direction == AUDIO_DIRECTION_CAPTURE) {
            /* Capture: codec first, then the controller data path. */
            ret = audio_codec_enable(device->codec, codec_stream);
            if (ret != IM_OK) {
                return ret;
            }
            ret = im_audio_controller_stream_start(
                device->controller,
                device->direction,
                device->transport->transfer_mode);
            if (ret != IM_OK) {
                if (audio_codec_disable(device->codec, codec_stream) != IM_OK) {
                    device->active = true;
                    device->state = AUDIO_DEVICE_STATE_ERROR;
                }
                return ret;
            }
        } else {
            /* Playback: controller first, then the codec path. */
            ret = im_audio_controller_stream_start(
                device->controller,
                device->direction,
                device->transport->transfer_mode);
            if (ret != IM_OK) {
                return ret;
            }
            ret = audio_codec_enable(device->codec, codec_stream);
            if (ret != IM_OK) {
                if (im_audio_controller_stream_stop(device->controller,
                                                    device->direction) != IM_OK) {
                    device->active = true;
                    device->state = AUDIO_DEVICE_STATE_ERROR;
                }
                return ret;
            }
        }
    } else
#endif
    {
        ret = im_audio_controller_stream_start(device->controller,
                                               device->direction,
                                               device->transport->transfer_mode);
        if (ret != IM_OK) {
            return ret;
        }
    }

    device->active = true;
    return IM_OK;
}

static error_code_t audio_device_stop(audio_device_t *device)
{
    error_code_t first_error = IM_OK;

    if (device->state == AUDIO_DEVICE_STATE_RESET) {
        return IM_ERR_NOT_READY;
    }
    if (!device->active) {
        return IM_OK;
    }

#if defined(CONFIG_DEVICE_AUDIO_CODEC)
    if (device->codec != NULL) {
        audio_codec_stream_t codec_stream;
        error_code_t ret;

        ret = audio_device_codec_stream_convert(device->direction,
                                                &codec_stream);
        if (ret != IM_OK) {
            return ret;
        }
        if (device->direction == AUDIO_DIRECTION_PLAYBACK) {
            ret = audio_codec_disable(device->codec, codec_stream);
            if (ret != IM_OK) {
                first_error = ret;
            }
            ret = im_audio_controller_stream_stop(device->controller,
                                                  device->direction);
            if ((ret != IM_OK) && (first_error == IM_OK)) {
                first_error = ret;
            }
        } else {
            ret = im_audio_controller_stream_stop(device->controller,
                                                  device->direction);
            if (ret != IM_OK) {
                first_error = ret;
            }
            ret = audio_codec_disable(device->codec, codec_stream);
            if ((ret != IM_OK) && (first_error == IM_OK)) {
                first_error = ret;
            }
        }
    } else
#endif
    {
        first_error = im_audio_controller_stream_stop(device->controller,
                                                      device->direction);
    }

    if (first_error != IM_OK) {
        device->state = AUDIO_DEVICE_STATE_ERROR;
        return first_error;
    }
    device->active = false;
    return IM_OK;
}

static error_code_t audio_stream_stop_internal(audio_stream_t *stream)
{
    error_code_t ret;

    if ((stream->basic.state == IM_AUDIO_STREAM_STATE_CONFIGURED) ||
        (stream->basic.state == IM_AUDIO_STREAM_STATE_PREPARED)) {
        stream->state = (stream->basic.state == IM_AUDIO_STREAM_STATE_PREPARED) ?
                        AUDIO_STREAM_STATE_PREPARED :
                        AUDIO_STREAM_STATE_CONFIGURED;
        return IM_OK;
    }
    if ((stream->basic.state != IM_AUDIO_STREAM_STATE_RUNNING) &&
        (stream->basic.state != IM_AUDIO_STREAM_STATE_XRUN) &&
        (stream->basic.state != IM_AUDIO_STREAM_STATE_ERROR)) {
        return IM_ERR_NOT_READY;
    }

    ret = audio_device_stop(stream->device);
    if (ret != IM_OK) {
        stream->state = AUDIO_STREAM_STATE_ERROR;
        return ret;
    }
    ret = im_audio_stream_stop(&stream->basic);
    if (ret != IM_OK) {
        stream->state = AUDIO_STREAM_STATE_ERROR;
        return ret;
    }
    ret = im_audio_controller_stream_post_stop(stream->device->controller,
                                               stream->direction);
    if (ret != IM_OK) {
        stream->state = AUDIO_STREAM_STATE_ERROR;
        return ret;
    }
    stream->state = AUDIO_STREAM_STATE_PREPARED;
    return IM_OK;
}

static error_code_t audio_stream_resources_release(audio_stream_t *stream)
{
    audio_device_t *device = stream->device;
    error_code_t first_error = IM_OK;
    error_code_t ret;

    ret = audio_stream_stop_internal(stream);
    if ((ret != IM_OK) && (ret != IM_ERR_NOT_READY)) {
        first_error = ret;
    }

    if (stream->basic.state == IM_AUDIO_STREAM_STATE_PREPARED) {
        ret = im_audio_stream_unprepare(&stream->basic);
        if ((ret != IM_OK) && (first_error == IM_OK)) {
            first_error = ret;
        }
    }

    if ((stream->basic.state == IM_AUDIO_STREAM_STATE_CONFIGURED) &&
        stream->transport_attached) {
        ret = device->transport->ops->detach(device->transport->context);
        if ((ret == IM_OK) && (stream->basic.transport_ops == NULL)) {
            stream->transport_attached = false;
        } else if (first_error == IM_OK) {
            first_error = (ret != IM_OK) ? ret : IM_ERR_INVALID_PARAM;
        }
    }

    if ((stream->basic.state == IM_AUDIO_STREAM_STATE_CONFIGURED) &&
        !stream->transport_attached &&
        (stream->basic.buffer.data != NULL)) {
        ret = im_audio_stream_buffer_detach(&stream->basic);
        if ((ret != IM_OK) && (first_error == IM_OK)) {
            first_error = ret;
        }
    }

    if ((stream->basic.state == IM_AUDIO_STREAM_STATE_CONFIGURED) &&
        (stream->basic.buffer.data == NULL) &&
        !stream->transport_attached &&
        (stream->basic.transport_ops == NULL)) {
        ret = im_audio_stream_unconfigure(&stream->basic);
        if ((ret != IM_OK) && (first_error == IM_OK)) {
            first_error = ret;
        }
    }

    if ((stream->basic.state == IM_AUDIO_STREAM_STATE_RESET) &&
        device->configured) {
        if (device->state == AUDIO_DEVICE_STATE_READY) {
            ret = audio_device_unconfigure(device);
            if (ret == IM_OK) {
                device->configured = false;
            } else if (first_error == IM_OK) {
                first_error = ret;
            }
        } else if ((device->state == AUDIO_DEVICE_STATE_ERROR) &&
                   !device->active) {
            /* audio_deinit() is the recovery boundary for stale configuration. */
            device->configured = false;
        }
    }

    if (first_error != IM_OK) {
        stream->state = AUDIO_STREAM_STATE_ERROR;
    }
    return first_error;
}

static void audio_stream_position_convert(const audio_stream_t *stream,
                                          const im_audio_stream_position_t *position,
                                          audio_timestamp_t *timestamp_out)
{
    timestamp_out->monotonic_us = position->timestamp_us;
    timestamp_out->frame_index = position->frame_position;
    timestamp_out->sample_rate = stream->basic.config.format.sample_rate;
    timestamp_out->period_frames = stream->basic.config.period_frames;
    timestamp_out->sequence = position->sequence;
    timestamp_out->clock_domain_id = stream->basic.config.clock_domain_id;
    timestamp_out->flags = position->flags;
}

void audio_stream_pool_reset(void)
{
    uint32_t index;

    for (index = 0U; index < CONFIG_MIDDLEWARE_AUDIO_CORE_MAX_STREAMS;
         index++) {
        audio_stream_t default_stream = {0};

        s_audio_streams[index] = default_stream;
    }
}

uint32_t audio_stream_open_count_get(void)
{
    uint32_t count = 0U;
    uint32_t index;

    for (index = 0U; index < CONFIG_MIDDLEWARE_AUDIO_CORE_MAX_STREAMS;
         index++) {
        if ((s_audio_streams[index].device != NULL) &&
            (s_audio_streams[index].state != AUDIO_STREAM_STATE_CLOSED)) {
            count++;
        }
    }
    return count;
}

error_code_t audio_stream_open(audio_device_t *device,
                               const audio_stream_open_config_t *config,
                               audio_stream_t **stream_out)
{
    im_audio_stream_config_t basic_config;
    audio_stream_t *stream;
    error_code_t cleanup_ret;
    error_code_t ret;

    IM_PARAM_CHECK(device != NULL);
    IM_PARAM_CHECK(config != NULL);
    IM_PARAM_CHECK(stream_out != NULL);

    *stream_out = NULL;
    if (!audio_is_initialized()) {
        return IM_ERR_NOT_READY;
    }
    if (!audio_device_is_valid(device)) {
        return IM_ERR_INVALID_PARAM;
    }
    if (audio_device_stream_get(device) != NULL) {
        return IM_ERR_BUSY;
    }

    if (device->state == AUDIO_DEVICE_STATE_RESET) {
        ret = audio_device_init(device);
        if (ret != IM_OK) {
            return ret;
        }
    } else if (device->state != AUDIO_DEVICE_STATE_READY) {
        return IM_ERR_NOT_READY;
    }

    stream = audio_stream_slot_get();
    if (stream == NULL) {
        return IM_ERR_NO_MEMORY;
    }

    stream->device = device;
    stream->direction = device->direction;
    stream->state = AUDIO_STREAM_STATE_OPEN;
    stream->waiting_thread = NULL;
    stream->pending_events = 0U;
    stream->transport_attached = false;

    ret = im_audio_stream_attach(&stream->basic, device, stream->direction);
    if (ret != IM_OK) {
        goto rollback;
    }

    basic_config.format = config->stream.format;
    basic_config.period_frames = config->stream.period_frames;
    basic_config.period_count = config->stream.period_count;
    basic_config.min_start_frames = config->stream.min_start_frames;
    basic_config.transfer_mode = device->transport->transfer_mode;
    basic_config.clock_domain_id = device->clock_domain_id;
    ret = im_audio_stream_configure(&stream->basic, &basic_config);
    if (ret != IM_OK) {
        goto rollback;
    }
    ret = im_audio_stream_notify_attach(&stream->basic,
                                        audio_stream_notify,
                                        stream);
    if (ret != IM_OK) {
        goto rollback;
    }
    ret = im_audio_stream_buffer_attach(&stream->basic, &config->buffer);
    if (ret != IM_OK) {
        goto rollback;
    }
    ret = audio_device_configure(device, &config->stream.format);
    if (ret != IM_OK) {
        goto rollback;
    }

    ret = device->transport->ops->attach(device->transport->context,
                                         &stream->basic);
    if (ret != IM_OK) {
        stream->transport_attached = (stream->basic.transport_ops != NULL);
        goto rollback;
    }
    stream->transport_attached = true;
    if (stream->basic.transport_ops == NULL) {
        ret = IM_ERR_INVALID_PARAM;
        goto rollback;
    }
    ret = im_audio_stream_prepare(&stream->basic);
    if (ret != IM_OK) {
        goto rollback;
    }

    stream->state = AUDIO_STREAM_STATE_PREPARED;
    *stream_out = stream;
    return IM_OK;

rollback:
    cleanup_ret = audio_stream_resources_release(stream);
    if (cleanup_ret == IM_OK) {
        audio_stream_t default_stream = {0};

        *stream = default_stream;
    } else {
        /* Caller retries cleanup through audio_stream_close(). */
        *stream_out = stream;
        ret = cleanup_ret;
    }
    return ret;
}

error_code_t audio_stream_close(audio_stream_t *stream)
{
    audio_stream_t default_stream = {0};
    error_code_t ret;

    IM_PARAM_CHECK(audio_stream_is_open(stream));

    if ((stream->direction == AUDIO_DIRECTION_PLAYBACK) &&
        (audio_controller_stream_get(stream->device->controller,
                                     AUDIO_DIRECTION_LOOP) != NULL)) {
        return IM_ERR_BUSY;
    }

    ret = audio_stream_resources_release(stream);
    if (ret != IM_OK) {
        return ret;
    }

    *stream = default_stream;
    return IM_OK;
}

error_code_t audio_stream_start(audio_stream_t *stream)
{
    bool loop_before_playback = false;
    error_code_t ret;

    IM_PARAM_CHECK(audio_stream_is_open(stream));

    if (audio_stream_state_sync(stream) != AUDIO_STREAM_STATE_PREPARED) {
        return IM_ERR_NOT_READY;
    }
    if (stream->direction == AUDIO_DIRECTION_LOOP) {
        audio_stream_t *playback = audio_controller_stream_get(
            stream->device->controller,
            AUDIO_DIRECTION_PLAYBACK);
        audio_stream_state_t playback_state;

        if (playback == NULL) {
            return IM_ERR_NOT_READY;
        }
        playback_state = audio_stream_state_sync(playback);
        if ((playback_state != AUDIO_STREAM_STATE_PREPARED) &&
            (playback_state != AUDIO_STREAM_STATE_RUNNING)) {
            return IM_ERR_NOT_READY;
        }
        loop_before_playback =
            (playback_state == AUDIO_STREAM_STATE_PREPARED);
    }

    audio_stream_pending_events_clear(stream);
    if ((stream->direction == AUDIO_DIRECTION_LOOP) &&
        loop_before_playback) {
        error_code_t stop_ret;

        /*
         * When LOOP starts before playback, open the controller request first
         * so the FIFO has a consumer before playback produces reference data.
         */
        ret = audio_device_start(stream->device);
        if (ret != IM_OK) {
            return ret;
        }
        ret = im_audio_stream_start(&stream->basic);
        if (ret != IM_OK) {
            stop_ret = audio_device_stop(stream->device);
            stream->state = (stop_ret == IM_OK) ?
                            AUDIO_STREAM_STATE_PREPARED :
                            AUDIO_STREAM_STATE_ERROR;
            return ret;
        }
    } else {
        ret = im_audio_stream_start(&stream->basic);
        if (ret != IM_OK) {
            stream->state = (stream->basic.state == IM_AUDIO_STREAM_STATE_ERROR) ?
                            AUDIO_STREAM_STATE_ERROR :
                            AUDIO_STREAM_STATE_PREPARED;
            return ret;
        }

        /* The transport is armed before the controller so the first DMA request
         * cannot race the FIFO service path. */
        ret = audio_device_start(stream->device);
        if (ret != IM_OK) {
            if (im_audio_stream_stop(&stream->basic) != IM_OK) {
                stream->state = AUDIO_STREAM_STATE_ERROR;
            } else {
                stream->state = AUDIO_STREAM_STATE_PREPARED;
            }
            return ret;
        }
    }

    stream->state = AUDIO_STREAM_STATE_RUNNING;
    return IM_OK;
}

error_code_t audio_stream_stop(audio_stream_t *stream,
                               audio_stop_mode_t mode)
{
    error_code_t ret;

    IM_PARAM_CHECK(audio_stream_is_open(stream));
    IM_PARAM_CHECK(mode == AUDIO_STOP_MODE_DROP);

    if (stream->direction == AUDIO_DIRECTION_PLAYBACK) {
        audio_stream_t *loop = audio_controller_stream_get(stream->device->controller,
                                                           AUDIO_DIRECTION_LOOP);

        if (loop != NULL) {
            ret = audio_stream_stop_internal(loop);
            if (ret != IM_OK) {
                return ret;
            }
            audio_stream_pending_events_clear(loop);
        }
    }
    ret = audio_stream_stop_internal(stream);
    if (ret == IM_OK) {
        audio_stream_pending_events_clear(stream);
    }
    return ret;
}

error_code_t audio_stream_read(audio_stream_t *stream,
                               void *dst,
                               uint32_t max_frames,
                               uint32_t *frames_out,
                               audio_timestamp_t *timestamp_out)
{
    im_audio_stream_position_t position;
    error_code_t ret;

    IM_PARAM_CHECK(audio_stream_is_open(stream));

    if ((stream->direction != AUDIO_DIRECTION_CAPTURE) &&
        (stream->direction != AUDIO_DIRECTION_LOOP)) {
        return IM_ERR_UNSUPPORTED;
    }
    ret = im_audio_stream_read(&stream->basic,
                               dst,
                               max_frames,
                               frames_out,
                               (timestamp_out != NULL) ? &position : NULL);
    if ((ret == IM_OK) && (timestamp_out != NULL)) {
        audio_stream_position_convert(stream, &position, timestamp_out);
    }
    (void)audio_stream_state_sync(stream);
    return ret;
}

error_code_t audio_stream_read_acquire(audio_stream_t *stream,
                                       uint32_t max_frames,
                                       audio_stream_read_view_t *view_out)
{
    im_audio_stream_frame_view_t basic_view;
    error_code_t ret;

    IM_PARAM_CHECK(audio_stream_is_open(stream));
    IM_PARAM_CHECK(view_out != NULL);

    if ((stream->direction != AUDIO_DIRECTION_CAPTURE) &&
        (stream->direction != AUDIO_DIRECTION_LOOP)) {
        return IM_ERR_UNSUPPORTED;
    }

    ret = im_audio_stream_read_acquire(&stream->basic,
                                       max_frames,
                                       &basic_view);
    if (ret == IM_OK) {
        view_out->data = basic_view.data;
        view_out->frame_count = basic_view.frame_count;
        view_out->byte_count = basic_view.byte_count;
        audio_stream_position_convert(stream,
                                      &basic_view.position,
                                      &view_out->timestamp);
    }
    (void)audio_stream_state_sync(stream);
    return ret;
}

error_code_t audio_stream_read_release(audio_stream_t *stream)
{
    error_code_t ret;

    IM_PARAM_CHECK(audio_stream_is_open(stream));

    if ((stream->direction != AUDIO_DIRECTION_CAPTURE) &&
        (stream->direction != AUDIO_DIRECTION_LOOP)) {
        return IM_ERR_UNSUPPORTED;
    }

    ret = im_audio_stream_read_release(&stream->basic);
    (void)audio_stream_state_sync(stream);
    return ret;
}

error_code_t audio_stream_write(audio_stream_t *stream,
                                const void *src,
                                uint32_t max_frames,
                                uint32_t *frames_out)
{
    error_code_t ret;

    IM_PARAM_CHECK(audio_stream_is_open(stream));

    if (stream->direction != AUDIO_DIRECTION_PLAYBACK) {
        return IM_ERR_UNSUPPORTED;
    }
    ret = im_audio_stream_write(&stream->basic,
                                src,
                                max_frames,
                                frames_out);
    (void)audio_stream_state_sync(stream);
    return ret;
}

error_code_t audio_stream_write_acquire(audio_stream_t *stream,
                                        uint32_t max_frames,
                                        audio_stream_write_view_t *view_out)
{
    im_audio_stream_frame_view_t basic_view;
    error_code_t ret;

    IM_PARAM_CHECK(audio_stream_is_open(stream));
    IM_PARAM_CHECK(view_out != NULL);

    if (stream->direction != AUDIO_DIRECTION_PLAYBACK) {
        return IM_ERR_UNSUPPORTED;
    }

    ret = im_audio_stream_write_acquire(&stream->basic,
                                        max_frames,
                                        &basic_view);
    if (ret == IM_OK) {
        view_out->data = basic_view.data;
        view_out->frame_count = basic_view.frame_count;
        view_out->byte_count = basic_view.byte_count;
        audio_stream_position_convert(stream,
                                      &basic_view.position,
                                      &view_out->timestamp);
    }
    (void)audio_stream_state_sync(stream);
    return ret;
}

error_code_t audio_stream_write_commit(audio_stream_t *stream)
{
    error_code_t ret;

    IM_PARAM_CHECK(audio_stream_is_open(stream));

    if (stream->direction != AUDIO_DIRECTION_PLAYBACK) {
        return IM_ERR_UNSUPPORTED;
    }

    ret = im_audio_stream_write_commit(&stream->basic);
    (void)audio_stream_state_sync(stream);
    return ret;
}

error_code_t audio_stream_state_get(const audio_stream_t *stream,
                                    audio_stream_state_t *state_out)
{
    IM_PARAM_CHECK(audio_stream_is_open(stream));
    IM_PARAM_CHECK(state_out != NULL);

    (void)audio_stream_state_sync((audio_stream_t *)stream);
    *state_out = stream->state;
    return IM_OK;
}

error_code_t audio_stream_position_get(const audio_stream_t *stream,
                                       audio_timestamp_t *timestamp_out)
{
    im_audio_stream_position_t position;
    irq_flags_t irq_state;

    IM_PARAM_CHECK(audio_stream_is_open(stream));
    IM_PARAM_CHECK(timestamp_out != NULL);

    local_irq_save(irq_state);
    position = stream->basic.position;
    local_irq_restore(irq_state);

    audio_stream_position_convert(stream, &position, timestamp_out);
    return IM_OK;
}

static error_code_t audio_stream_codec_get(const audio_stream_t *stream,
                                           audio_codec_device_t **codec_out)
{
    audio_codec_device_t *codec;

    if ((stream->direction != AUDIO_DIRECTION_PLAYBACK) &&
        (stream->direction != AUDIO_DIRECTION_CAPTURE)) {
        return IM_ERR_UNSUPPORTED;
    }
    codec = stream->device->codec;
    if (codec == NULL) {
        return IM_ERR_UNSUPPORTED;
    }
    *codec_out = codec;
    return IM_OK;
}

error_code_t audio_stream_gain_capability_get(const audio_stream_t *stream,
                                              im_audio_gain_domain_t domain,
                                              im_audio_gain_capability_t *capability_out)
{
    audio_codec_device_t *codec;
    error_code_t ret;

    IM_PARAM_CHECK(audio_stream_is_open(stream));
    IM_PARAM_CHECK(capability_out != NULL);

    if (stream->device->controller->ops->gain_capability_get != NULL) {
        return stream->device->controller->ops->gain_capability_get(
            stream->device->controller, stream->direction, domain,
            capability_out);
    }

#if defined(CONFIG_DEVICE_AUDIO_CODEC)
    ret = audio_stream_codec_get(stream, &codec);
    if (ret != IM_OK) {
        return ret;
    }
    return audio_codec_gain_capability_get(codec,
                                           (stream->direction == AUDIO_DIRECTION_PLAYBACK) ?
                                           AUDIO_CODEC_STREAM_PLAYBACK :
                                           AUDIO_CODEC_STREAM_CAPTURE,
                                           domain,
                                           capability_out);
#else
    (void)domain;
    return IM_ERR_UNSUPPORTED;
#endif
}

error_code_t audio_stream_gain_set(audio_stream_t *stream,
                                   im_audio_gain_domain_t domain,
                                   im_audio_gain_unit_t unit,
                                   int32_t gain_value)
{
    audio_codec_device_t *codec;
    error_code_t ret;

    IM_PARAM_CHECK(audio_stream_is_open(stream));

    if (stream->device->controller->ops->gain_set != NULL) {
        return stream->device->controller->ops->gain_set(
            stream->device->controller, stream->direction, domain, unit,
            gain_value);
    }

#if defined(CONFIG_DEVICE_AUDIO_CODEC)
    ret = audio_stream_codec_get(stream, &codec);
    if (ret != IM_OK) {
        return ret;
    }
    return audio_codec_set_gain(codec,
                                (stream->direction == AUDIO_DIRECTION_PLAYBACK) ?
                                AUDIO_CODEC_STREAM_PLAYBACK :
                                AUDIO_CODEC_STREAM_CAPTURE,
                                domain,
                                unit,
                                gain_value);
#else
    (void)domain;
    (void)unit;
    (void)gain_value;
    return IM_ERR_UNSUPPORTED;
#endif
}

error_code_t audio_stream_mute_set(audio_stream_t *stream,
                                   bool mute)
{
    audio_codec_device_t *codec;
    error_code_t ret;

    IM_PARAM_CHECK(audio_stream_is_open(stream));

#if defined(CONFIG_DEVICE_AUDIO_CODEC)
    ret = audio_stream_codec_get(stream, &codec);
    if (ret != IM_OK) {
        return ret;
    }
    return audio_codec_set_mute(codec,
                                (stream->direction == AUDIO_DIRECTION_PLAYBACK) ?
                                AUDIO_CODEC_STREAM_PLAYBACK :
                                AUDIO_CODEC_STREAM_CAPTURE,
                                mute);
#else
    (void)mute;
    return IM_ERR_UNSUPPORTED;
#endif
}

error_code_t audio_stream_delay_get(const audio_stream_t *stream,
                                    audio_delay_info_t *delay_out)
{
    uint64_t hw_frame_position;
    uint64_t sw_frame_position;
    uint64_t queued_frames;
    irq_flags_t irq_state;
    uint32_t sample_rate;

    IM_PARAM_CHECK(audio_stream_is_open(stream));
    IM_PARAM_CHECK(delay_out != NULL);

    if (stream->direction != AUDIO_DIRECTION_PLAYBACK) {
        return IM_ERR_UNSUPPORTED;
    }
    if ((stream->basic.state != IM_AUDIO_STREAM_STATE_PREPARED) &&
        (stream->basic.state != IM_AUDIO_STREAM_STATE_RUNNING)) {
        return IM_ERR_NOT_READY;
    }

    local_irq_save(irq_state);
    hw_frame_position = stream->basic.hw_frame_position;
    sw_frame_position = stream->basic.sw_frame_position;
    local_irq_restore(irq_state);

    queued_frames = (sw_frame_position >= hw_frame_position) ?
                    (sw_frame_position - hw_frame_position) : 0U;
    if (queued_frames > UINT32_MAX) {
        queued_frames = UINT32_MAX;
    }

    delay_out->queued_frames = (uint32_t)queued_frames;
    delay_out->backlog_frames = delay_out->queued_frames;
    delay_out->buffer_level_frames = delay_out->queued_frames;

    sample_rate = (uint32_t)stream->basic.config.format.sample_rate;
    delay_out->delay_us = (sample_rate != 0U) ?
                          (uint32_t)((queued_frames * 1000000U) /
                                     (uint64_t)sample_rate) :
                          0U;
    delay_out->flags = 0U;
    return IM_OK;
}

error_code_t audio_stream_wait(audio_stream_t *stream,
                               uint32_t event_mask,
                               uint32_t timeout_ms,
                               uint32_t *events_out)
{
    thread_ptr_t current_thread = NULL;
    uint64_t deadline_us = 0U;
    uint32_t events;
    irq_flags_t irq_state;
    int wait_ret;

    IM_PARAM_CHECK(audio_stream_is_open(stream));
    IM_PARAM_CHECK((event_mask != 0U) &&
                   ((event_mask & ~AUDIO_EVENT_MASK_ALL) == 0U));
    IM_PARAM_CHECK(events_out != NULL);
    *events_out = 0U;

    events = audio_stream_pending_events_take(stream, event_mask);
    if (events != 0U) {
        *events_out = events;
        return IM_OK;
    }
    if (timeout_ms == 0U) {
        return IM_ERR_TIMEOUT;
    }

#if defined(CONFIG_OS_BACKEND_FREERTOS)
    current_thread = os_thread_get_current();
    if (current_thread == NULL) {
        return IM_ERR_NOT_READY;
    }
#elif defined(CONFIG_OS_BACKEND_BAREMETAL)
    if (timeout_ms == AUDIO_WAIT_FOREVER_MS) {
        return IM_ERR_UNSUPPORTED;
    }
#else
    return IM_ERR_UNSUPPORTED;
#endif

    if (timeout_ms != AUDIO_WAIT_FOREVER_MS) {
        deadline_us = sys_time_get_us() + ((uint64_t)timeout_ms * 1000ULL);
    }

    for (;;) {
        local_irq_save(irq_state);
        events = stream->pending_events & event_mask;
        if (events != 0U) {
            stream->pending_events &= ~events;
            local_irq_restore(irq_state);
            *events_out = events;
            return IM_OK;
        }
        if ((stream->waiting_thread != NULL) &&
            (stream->waiting_thread != current_thread)) {
            local_irq_restore(irq_state);
            return IM_ERR_BUSY;
        }
        stream->waiting_thread = current_thread;
        local_irq_restore(irq_state);

        if (timeout_ms == AUDIO_WAIT_FOREVER_MS) {
            os_thread_wait();
            wait_ret = 0;
        } else {
            wait_ret = os_thread_wait_until(deadline_us);
        }

        local_irq_save(irq_state);
        if (stream->waiting_thread == current_thread) {
            stream->waiting_thread = NULL;
        }
        events = stream->pending_events & event_mask;
        stream->pending_events &= ~events;
        local_irq_restore(irq_state);
        if (events != 0U) {
            *events_out = events;
            return IM_OK;
        }
        if (wait_ret != 0) {
            return IM_ERR_TIMEOUT;
        }
    }
}

#if defined(CONFIG_MIDDLEWARE_AUDIO_BOARD)
static bool audio_device_codec_is_shared(const audio_device_t *device,
                                         uint32_t device_index)
{
    const board_audio_config_t *config = board_audio_config_get();
    uint32_t index;

    for (index = 0U; index < config->device_count; index++) {
        const audio_device_t *candidate = &config->devices[index];

        if ((index != device_index) &&
            (candidate->state != AUDIO_DEVICE_STATE_RESET) &&
            (candidate->codec == device->codec)) {
            return true;
        }
    }
    return false;
}

error_code_t audio_devices_deinit(void)
{
    const board_audio_config_t *config = board_audio_config_get();
    uint32_t index;
    uint32_t other;
    error_code_t first_error = IM_OK;
    error_code_t ret;

    if (config->devices == NULL) {
        return IM_ERR_INVALID_PARAM;
    }

    /* Release each unique codec exactly once, through its last referencing
     * device. Any failure is terminal for this deinit pass so the controller
     * remains valid for a retry. */
    for (index = 0U; index < config->device_count; index++) {
        audio_device_t *device = &config->devices[index];

        if ((device->state == AUDIO_DEVICE_STATE_RESET) ||
            (device->codec == NULL)) {
            continue;
        }
        if (device->active) {
            return IM_ERR_BUSY;
        }
        if (audio_device_codec_is_shared(device, index)) {
            continue;
        }

#if defined(CONFIG_DEVICE_AUDIO_CODEC)
        ret = audio_codec_deinit(device->codec);
        if (ret != IM_OK) {
            device->state = AUDIO_DEVICE_STATE_ERROR;
            if (first_error == IM_OK) {
                first_error = ret;
            }
        }
#else
        (void)ret;
#endif
    }
    if (first_error != IM_OK) {
        return first_error;
    }

    /* Release each unique controller once, then reset every device that
     * references it. The first non-RESET device for a controller performs
     * the release and resets all sharing devices. */
    for (index = 0U; index < config->device_count; index++) {
        audio_device_t *device = &config->devices[index];
        bool controller_released = false;

        if (device->state == AUDIO_DEVICE_STATE_RESET) {
            continue;
        }
        for (other = 0U; other < index; other++) {
            const audio_device_t *candidate = &config->devices[other];

            if ((candidate->state != AUDIO_DEVICE_STATE_RESET) &&
                (candidate->controller == device->controller)) {
                controller_released = true;
                break;
            }
        }
        if (controller_released) {
            continue;
        }

        ret = im_audio_controller_deinit(device->controller);
        if (ret != IM_OK) {
            device->state = AUDIO_DEVICE_STATE_ERROR;
            return ret;
        }
        for (other = 0U; other < config->device_count; other++) {
            audio_device_t *candidate = &config->devices[other];

            if (candidate->controller == device->controller) {
                candidate->configured = false;
                candidate->active = false;
                candidate->state = AUDIO_DEVICE_STATE_RESET;
            }
        }
    }
    return IM_OK;
}
#endif /* CONFIG_MIDDLEWARE_AUDIO_BOARD */
