#include <os.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <usb/gadget_uac.h>
#include <usb/usb.h>

#include "im_af_cap.h"
#include "im_af_examples.h"
#include "im_af_player.h"
#include "uac_volume.h"
#include "im_log.h"

#define UAC_EXAMPLE_RATE_HZ 16000u
/* The 3A tuning file ships in the resource fs, so no SD card is required. */
#define UAC_EXAMPLE_3A_INI_PATH "/fs/audio/config/voxa.ini"
#define UAC_EXAMPLE_CHANNELS 1u
#define UAC_EXAMPLE_FRAME_BYTES 2u
#define UAC_EXAMPLE_CHUNK_MS 10u
#define UAC_EXAMPLE_CHUNK_BYTES \
    ((UAC_EXAMPLE_RATE_HZ / 1000u) * UAC_EXAMPLE_CHUNK_MS * \
     UAC_EXAMPLE_FRAME_BYTES)
#define UAC_EXAMPLE_BUFFER_MS 100u
#define UAC_EXAMPLE_CAPTURE_RING_BYTES \
    ((UAC_EXAMPLE_RATE_HZ / 1000u) * UAC_EXAMPLE_BUFFER_MS * \
     UAC_EXAMPLE_FRAME_BYTES)
#define UAC_EXAMPLE_WORKER_STACK_BYTES 16384u
#define UAC_EXAMPLE_VOLUME_MIN_Q8_8 (-60 * 256)
#define UAC_EXAMPLE_VOLUME_MAX_Q8_8 0
#define UAC_EXAMPLE_VOLUME_RES_Q8_8 256
#define UAC_EXAMPLE_CAP_VOLUME 76u
#define UAC_EXAMPLE_CAP_VOLUME_Q8_8 \
    (UAC_EXAMPLE_VOLUME_MIN_Q8_8 + \
     ((UAC_EXAMPLE_VOLUME_MAX_Q8_8 - UAC_EXAMPLE_VOLUME_MIN_Q8_8) * \
      (int)UAC_EXAMPLE_CAP_VOLUME) / 100)

typedef struct {
    thread_waiter_t wakeup;
    volatile int stop;
    volatile int playback_active;
    uint32_t playback_stop_sequence;
    volatile int capture_active;
    uint32_t capture_reset_pending;
    volatile uint32_t playback_rate;
    volatile uint32_t playback_bytes;
    volatile uint32_t capture_bytes;
    volatile uint32_t capture_write_errors;
    uint32_t playback_gain_q24;
    int16_t playback_volume_q8_8;
    int16_t capture_volume_q8_8;
    uint8_t playback_mute;
    uint8_t capture_mute;
    struct mutex capture_lock;
    uint8_t capture_ring[UAC_EXAMPLE_CAPTURE_RING_BYTES];
    uint32_t capture_head;
    uint32_t capture_tail;
    uint32_t capture_count;
} im_af_example_uac_context_t;

static im_af_example_uac_context_t g_uac_example;
static uint32_t g_uac_rates[] = {
    UAC_EXAMPLE_RATE_HZ,
};

static void im_af_example_uac_wakeup(void)
{
    os_thread_waiter_wakeup(&g_uac_example.wakeup);
}

static int im_af_example_uac_capture_volume_to_percent(int16_t volume_q8_8)
{
    int32_t volume = volume_q8_8;

    if (volume <= UAC_EXAMPLE_VOLUME_MIN_Q8_8) {
        return 0;
    }
    if (volume >= UAC_EXAMPLE_VOLUME_MAX_Q8_8) {
        return 100;
    }
    return (int)(((volume - UAC_EXAMPLE_VOLUME_MIN_Q8_8) * 100) /
                 (UAC_EXAMPLE_VOLUME_MAX_Q8_8 -
                  UAC_EXAMPLE_VOLUME_MIN_Q8_8));
}

static int im_af_example_uac_apply_volume(bool capture,
                                           int16_t volume_q8_8)
{
    int ret;

    if (!capture && volume_q8_8 != INT16_MIN &&
        (volume_q8_8 < UAC_EXAMPLE_VOLUME_MIN_Q8_8 ||
         volume_q8_8 > UAC_EXAMPLE_VOLUME_MAX_Q8_8)) {
        return IM_AF_ERR_INVALID_PARAM;
    }
    if (capture) {
        int volume = im_af_example_uac_capture_volume_to_percent(volume_q8_8);

        ret = im_af_cap_set_volume((uint32_t)volume);
    } else {
        uint32_t gain_q24;

        ret = uac_volume_db_to_gain_q24(volume_q8_8, &gain_q24);
        if (ret == IM_AF_OK) {
            __atomic_store_n(&g_uac_example.playback_gain_q24, gain_q24,
                             __ATOMIC_RELAXED);
        }
    }
    if (ret == IM_AF_OK) {
        if (capture) {
            g_uac_example.capture_volume_q8_8 = volume_q8_8;
        } else {
            g_uac_example.playback_volume_q8_8 = volume_q8_8;
        }
    }
    return ret;
}

static int im_af_example_uac_set_mute(bool capture, uint8_t mute)
{
    int ret = capture ? im_af_cap_set_mute(mute != 0u) :
                        im_af_player_set_mute(mute != 0u);

    if (ret == IM_AF_OK) {
        if (capture) {
            g_uac_example.capture_mute = mute;
        } else {
            g_uac_example.playback_mute = mute;
        }
    }
    return ret;
}

static int im_af_example_uac_feature_mute(bool capture, uint8_t request,
                                           void *buffer, uint16_t length)
{
    uint8_t *data = (uint8_t *)buffer;
    uint8_t mute;
    int ret;

    if (data == NULL || length < sizeof(mute)) {
        return -EOPNOTSUPP;
    }

    switch (request) {
    case UAC_SET_CUR:
        mute = data[0] != 0u ? 1u : 0u;
        ret = im_af_example_uac_set_mute(capture, mute);
        if (ret != IM_AF_OK) {
            IM_LOGE("im_af uac example: %s mute failed ret=%d",
                    capture ? "capture" : "playback", ret);
            return -EIO;
        }
        return (int)sizeof(mute);
    case UAC_GET_CUR:
        data[0] = capture ? g_uac_example.capture_mute :
                            g_uac_example.playback_mute;
        return (int)sizeof(mute);
    default:
        return -EOPNOTSUPP;
    }
}

static int im_af_example_uac_feature_volume(bool capture, uint8_t request,
                                             void *buffer, uint16_t length)
{
    uint8_t *data = (uint8_t *)buffer;
    uint16_t raw;
    int16_t volume_q8_8;
    int ret;

    if (data == NULL || length < sizeof(raw)) {
        return -EOPNOTSUPP;
    }

    switch (request) {
    case UAC_SET_CUR:
        raw = (uint16_t)data[0] | ((uint16_t)data[1] << 8);
        volume_q8_8 = (int16_t)raw;
        ret = im_af_example_uac_apply_volume(capture, volume_q8_8);
        if (ret != IM_AF_OK) {
            IM_LOGE("im_af uac example: %s volume failed ret=%d",
                    capture ? "capture" : "playback", ret);
            return -EIO;
        }
        return (int)sizeof(raw);
    case UAC_GET_CUR:
        raw = (uint16_t)(capture ? g_uac_example.capture_volume_q8_8 :
                                  g_uac_example.playback_volume_q8_8);
        break;
    case UAC_GET_MIN:
        raw = (uint16_t)UAC_EXAMPLE_VOLUME_MIN_Q8_8;
        break;
    case UAC_GET_MAX:
        raw = (uint16_t)UAC_EXAMPLE_VOLUME_MAX_Q8_8;
        break;
    case UAC_GET_RES:
        raw = (uint16_t)UAC_EXAMPLE_VOLUME_RES_Q8_8;
        break;
    default:
        return -EOPNOTSUPP;
    }

    data[0] = (uint8_t)raw;
    data[1] = (uint8_t)(raw >> 8);
    return (int)sizeof(raw);
}

static int im_af_example_uac_feature(bool capture, uint8_t type,
                                      uint8_t request, void *buffer,
                                      uint16_t length)
{
    switch (type) {
    case UAC_FU_MUTE:
        return im_af_example_uac_feature_mute(capture, request, buffer,
                                               length);
    case UAC_FU_VOLUME:
        return im_af_example_uac_feature_volume(capture, request, buffer,
                                                 length);
    default:
        return -EOPNOTSUPP;
    }
}

static int im_af_example_uac_playback_feature(uint8_t type, uint8_t request,
                                               void *buffer, uint16_t length)
{
    return im_af_example_uac_feature(false, type, request, buffer, length);
}

static int im_af_example_uac_capture_feature(uint8_t type, uint8_t request,
                                              void *buffer, uint16_t length)
{
    return im_af_example_uac_feature(true, type, request, buffer, length);
}

static int im_af_example_uac_start_playback(uint32_t rate)
{
    g_uac_example.playback_rate = rate;
    g_uac_example.playback_active = 1;
    im_af_example_uac_wakeup();
    IM_LOGI("im_af uac example: USB playback start, rate=%lu",
            (unsigned long)rate);
    return 0;
}

static void im_af_example_uac_stop_playback(void)
{
    g_uac_example.playback_active = 0;
    (void)__atomic_add_fetch(&g_uac_example.playback_stop_sequence, 1u,
                             __ATOMIC_RELEASE);
    im_af_example_uac_wakeup();
    IM_LOGI("im_af uac example: USB playback stop, bytes=%lu",
            (unsigned long)g_uac_example.playback_bytes);
}

static int im_af_example_uac_start_capture(uint32_t rate)
{
    /* Defer the ring reset to the worker: this callback may run in USB
     * interrupt context and must not wait on capture_lock. */
    __atomic_store_n(&g_uac_example.capture_reset_pending, 1u,
                     __ATOMIC_RELEASE);
    g_uac_example.capture_active = 1;
    im_af_example_uac_wakeup();
    IM_LOGI("im_af uac example: USB capture start, rate=%lu",
            (unsigned long)rate);
    return 0;
}

static void im_af_example_uac_stop_capture(void)
{
    g_uac_example.capture_active = 0;
    im_af_example_uac_wakeup();
    IM_LOGI("im_af uac example: USB capture stop, bytes=%lu, errors=%lu",
            (unsigned long)g_uac_example.capture_bytes,
            (unsigned long)g_uac_example.capture_write_errors);
}

static void im_af_example_uac_connect(int connect)
{
    IM_LOGI("im_af uac example: USB %s",
            connect ? "connected" : "disconnected");
}

static void im_af_example_uac_capture_cb(im_af_cap_output_t output_mask,
                                          const im_af_frame_t *frame,
                                          void *user_data)
{
    im_af_example_uac_context_t *context =
        (im_af_example_uac_context_t *)user_data;
    const uint8_t *data;
    uint32_t bytes;
    uint32_t first;

    if (output_mask != IM_AF_CAP_OUTPUT_PROCESSED || frame == NULL ||
        frame->data == NULL || frame->bytes == 0u ||
        context == NULL) {
        return;
    }
    bytes = frame->bytes - frame->bytes % UAC_EXAMPLE_FRAME_BYTES;
    data = (const uint8_t *)frame->data;
    if (bytes > UAC_EXAMPLE_CAPTURE_RING_BYTES) {
        data += bytes - UAC_EXAMPLE_CAPTURE_RING_BYTES;
        bytes = UAC_EXAMPLE_CAPTURE_RING_BYTES;
    }
    os_mutex_lock(&context->capture_lock);
    if (bytes > UAC_EXAMPLE_CAPTURE_RING_BYTES - context->capture_count) {
        uint32_t discard = bytes - (UAC_EXAMPLE_CAPTURE_RING_BYTES -
                                    context->capture_count);
        context->capture_tail = (context->capture_tail + discard) %
                                UAC_EXAMPLE_CAPTURE_RING_BYTES;
        context->capture_count -= discard;
    }
    first = UAC_EXAMPLE_CAPTURE_RING_BYTES - context->capture_head;
    if (first > bytes) {
        first = bytes;
    }
    memcpy(context->capture_ring + context->capture_head, data, first);
    memcpy(context->capture_ring, data + first, bytes - first);
    context->capture_head = (context->capture_head + bytes) %
                            UAC_EXAMPLE_CAPTURE_RING_BYTES;
    context->capture_count += bytes;
    os_mutex_unlock(&context->capture_lock);
    if (context->capture_active) {
        im_af_example_uac_wakeup();
    }
}

static void im_af_example_uac_capture_drain(
    im_af_example_uac_context_t *context)
{
    uint32_t bytes;
    int written;

    os_mutex_lock(&context->capture_lock);
    if (__atomic_exchange_n(&context->capture_reset_pending, 0u,
                            __ATOMIC_ACQ_REL) != 0u) {
        context->capture_tail = context->capture_head;
        context->capture_count = 0u;
    }
    if (!context->capture_active || context->capture_count == 0u) {
        os_mutex_unlock(&context->capture_lock);
        return;
    }
    bytes = UAC_EXAMPLE_CAPTURE_RING_BYTES - context->capture_tail;
    if (bytes > context->capture_count) {
        bytes = context->capture_count;
    }
    if (bytes > UAC_EXAMPLE_CHUNK_BYTES) {
        bytes = UAC_EXAMPLE_CHUNK_BYTES;
    }
    written = gadget_uac_capture_write(context->capture_ring +
                                        context->capture_tail, bytes);
    if (written > 0) {
        uint32_t consumed = (uint32_t)written;
        consumed -= consumed % UAC_EXAMPLE_FRAME_BYTES;
        context->capture_tail = (context->capture_tail + consumed) %
                                UAC_EXAMPLE_CAPTURE_RING_BYTES;
        context->capture_count -= consumed;
        context->capture_bytes += consumed;
    } else if (written < 0) {
        ++context->capture_write_errors;
    }
    os_mutex_unlock(&context->capture_lock);
}

static int im_af_example_uac_audio_init(void)
{
    im_af_player_cfg_t player_cfg;
    im_af_cap_cfg_t cap_cfg;
    int ret;

    ret = im_af_player_cfg_default(&player_cfg);
    if (ret != IM_AF_OK) {
        return ret;
    }
    player_cfg.output_format.sample_rate_hz = UAC_EXAMPLE_RATE_HZ;
    player_cfg.output_format.channels = UAC_EXAMPLE_CHANNELS;
    player_cfg.output_format.bits_per_sample = 16u;
    player_cfg.output_format.sample_format = IM_AF_SAMPLE_S16LE;
    player_cfg.stream_buffer_ms = 500u;
    player_cfg.output_buffer_time_ms = 300u;
    /* Feed the AIC playback path so LOOP carries the playback reference. */
    player_cfg.use_aic_path = true;
    ret = im_af_player_init(&player_cfg);
    if (ret != IM_AF_OK) {
        IM_LOGE("im_af uac example: player init failed ret=%d", ret);
        return ret;
    }
    ret = im_af_player_set_volume(100u);
    if (ret != IM_AF_OK) {
        goto out_player;
    }
    ret = im_af_cap_cfg_default(&cap_cfg);
    if (ret != IM_AF_OK) {
        goto out_player;
    }
    cap_cfg.format.sample_rate_hz = UAC_EXAMPLE_RATE_HZ;
    cap_cfg.format.channels = UAC_EXAMPLE_CHANNELS;
    cap_cfg.format.bits_per_sample = 16u;
    cap_cfg.format.sample_format = IM_AF_SAMPLE_S16LE;
    cap_cfg.loop_enabled = true;
    cap_cfg.cap_output_mask = IM_AF_CAP_OUTPUT_PROCESSED;
    cap_cfg.audio_3a.enabled = true;
    cap_cfg.audio_3a.loop_cap_diff_ms = 20;
    memcpy(cap_cfg.audio_3a.ini_path, UAC_EXAMPLE_3A_INI_PATH,
           sizeof(UAC_EXAMPLE_3A_INI_PATH));
    ret = im_af_cap_init(&cap_cfg);
    if (ret != IM_AF_OK) {
        IM_LOGE("im_af uac example: cap init failed ret=%d", ret);
        goto out_player;
    }

    ret = im_af_cap_set_volume(UAC_EXAMPLE_CAP_VOLUME);
    if (ret != IM_AF_OK) {
        goto out_cap;
    }
    ret = im_af_cap_subscribe(im_af_example_uac_capture_cb, &g_uac_example);
    if (ret != IM_AF_OK) {
        IM_LOGE("im_af uac example: cap subscribe failed ret=%d", ret);
        goto out_cap;
    }

    __atomic_store_n(&g_uac_example.playback_gain_q24,
                     UAC_VOLUME_GAIN_UNITY_Q24, __ATOMIC_RELAXED);
    g_uac_example.playback_volume_q8_8 = UAC_EXAMPLE_VOLUME_MAX_Q8_8;
    g_uac_example.capture_volume_q8_8 = UAC_EXAMPLE_CAP_VOLUME_Q8_8;
    return IM_AF_OK;

out_cap:
    im_af_cap_deinit();
out_player:
    im_af_player_deinit();
    return ret;
}

static void im_af_example_uac_audio_deinit(void)
{
    (void)im_af_cap_unsubscribe(im_af_example_uac_capture_cb,
                                &g_uac_example);
    (void)im_af_cap_deinit();
    (void)im_af_player_deinit();
}

static int im_af_example_uac_open_player(im_af_player_handle_t *handle)
{
    im_af_player_task_cfg_t task_cfg;
    im_af_player_stream_cfg_t stream_cfg;
    uint32_t rate = g_uac_example.playback_rate;
    int ret;

    if (rate == 0u) {
        rate = UAC_EXAMPLE_RATE_HZ;
    }
    if (rate != UAC_EXAMPLE_RATE_HZ) {
        IM_LOGE("im_af uac example: unsupported playback rate=%lu",
                (unsigned long)rate);
        return IM_AF_ERR_FORMAT;
    }

    ret = im_af_player_task_cfg_set_default(&task_cfg);
    if (ret != IM_AF_OK) {
        return ret;
    }
    task_cfg.name = "im_af_uac_playback";
    task_cfg.pri = IM_AF_PLAYER_PRI_URGENT;
    task_cfg.auto_close = true;
    ret = im_af_player_stream_cfg_set_default(&stream_cfg);
    if (ret != IM_AF_OK) {
        return ret;
    }
    stream_cfg.pcm_input_format.sample_rate_hz = rate;
    stream_cfg.pcm_input_format.channels = UAC_EXAMPLE_CHANNELS;
    stream_cfg.pcm_input_format.bits_per_sample = 16u;
    stream_cfg.pcm_input_format.sample_format = IM_AF_SAMPLE_S16LE;
    stream_cfg.start_threshold_ms = 40u;
    stream_cfg.resume_threshold_ms = 80u;
    stream_cfg.overflow_policy = IM_AF_PLAYER_OVERFLOW_DROP_OLD;
    stream_cfg.underflow_policy = IM_AF_PLAYER_UNDERFLOW_SILENCE;
    return im_af_player_open_stream(&stream_cfg, &task_cfg, handle);
}

static void im_af_example_uac_worker(void *user_data)
{
    im_af_example_uac_context_t *context =
        (im_af_example_uac_context_t *)user_data;
    im_af_player_handle_t player = IM_AF_PLAYER_INVALID_HANDLE;
    bool player_open = false;
    bool player_stopping = false;
    bool playback_data_logged = false;
    bool playback_nonzero_logged = false;
    bool playback_read_error_logged = false;
    uint32_t player_stop_sequence = 0u;
    uint8_t buffer[UAC_EXAMPLE_CHUNK_BYTES];
    int cap_ret;

    /* Start continuous capture on the bridge worker's larger stack. */
    cap_ret = im_af_cap_start();
    if (cap_ret != IM_AF_OK) {
        IM_LOGE("im_af uac with 3a: continuous capture start failed ret=%d",
                cap_ret);
    } else {
        IM_LOGI("im_af uac with 3a: continuous capture started");
    }

    while (!context->stop) {
        if (context->capture_active && cap_ret == IM_AF_OK) {
            im_af_example_uac_capture_drain(context);
        }
        if (player_stopping) {
            im_af_player_task_state_t state;
            int ret = im_af_player_get_state(player, &state);

            if (ret == IM_AF_ERR_NOT_FOUND) {
                player = IM_AF_PLAYER_INVALID_HANDLE;
                player_open = false;
                player_stopping = false;
            } else if (ret != IM_AF_OK) {
                IM_LOGE("im_af uac with 3a: player state failed ret=%d", ret);
                os_msleep(20u);
                continue;
            }
        }
        if (context->playback_active && !player_open) {
            uint32_t stop_sequence = __atomic_load_n(
                &context->playback_stop_sequence, __ATOMIC_ACQUIRE);
            int ret = im_af_example_uac_open_player(&player);
            if (ret == IM_AF_OK) {
                player_open = true;
                player_stop_sequence = stop_sequence;
                playback_data_logged = false;
                playback_nonzero_logged = false;
                playback_read_error_logged = false;
                IM_LOGI("im_af uac with 3a: playback stream opened");
            } else {
                IM_LOGE("im_af uac example: player open failed ret=%d", ret);
                os_msleep(100u);
            }
        }
        if (player_open && !player_stopping &&
            (!context->playback_active || player_stop_sequence !=
             __atomic_load_n(&context->playback_stop_sequence,
                             __ATOMIC_ACQUIRE))) {
            int ret = im_af_player_stop(player);

            if (ret == IM_AF_OK) {
                player_stopping = true;
            } else if (ret == IM_AF_ERR_NOT_FOUND) {
                player = IM_AF_PLAYER_INVALID_HANDLE;
                player_open = false;
            } else {
                IM_LOGE("im_af uac with 3a: player stop failed ret=%d", ret);
                os_msleep(20u);
            }
        }

        if (player_open && !player_stopping) {
            int length = gadget_uac_playback_read(
                buffer, sizeof(buffer));

            if (length > 0) {
                uint32_t bytes = (uint32_t)length;
                int ret;

                bytes -= bytes % UAC_EXAMPLE_FRAME_BYTES;
                if (bytes == 0u) {
                    continue;
                }

                if (!playback_nonzero_logged) {
                    uint32_t i;
                    bool nonzero = false;

                    for (i = 0u; i < bytes; ++i) {
                        if (buffer[i] != 0u) {
                            nonzero = true;
                            break;
                        }
                    }
                    if (!playback_data_logged) {
                        IM_LOGI("im_af uac with 3a: first playback data bytes=%lu nonzero=%u",
                                (unsigned long)bytes, nonzero ? 1u : 0u);
                        playback_data_logged = true;
                    }
                    if (nonzero) {
                        IM_LOGI("im_af uac with 3a: nonzero playback data received");
                        playback_nonzero_logged = true;
                    }
                }

                /* Scale only UAC PCM; keep the Player at unity gain. */
                const im_af_pcm_format_t format = {
                    .sample_rate_hz = UAC_EXAMPLE_RATE_HZ,
                    .channels = UAC_EXAMPLE_CHANNELS,
                    .bits_per_sample = 16u,
                    .sample_format = IM_AF_SAMPLE_S16LE,
                };
                uint32_t gain_q24 = __atomic_load_n(
                    &context->playback_gain_q24, __ATOMIC_RELAXED);

                ret = uac_volume_apply_gain_q24(&format, buffer, bytes,
                                                gain_q24, false);
                if (ret != IM_AF_OK) {
                    continue;
                }
                ret = im_af_player_write(player, buffer, bytes, 20u);
                if (ret < 0) {
                    IM_LOGE("im_af uac example: player write failed ret=%d",
                            ret);
                    ret = im_af_player_stop(player);
                    if (ret == IM_AF_OK) {
                        player_stopping = true;
                    } else if (ret == IM_AF_ERR_NOT_FOUND) {
                        player = IM_AF_PLAYER_INVALID_HANDLE;
                        player_open = false;
                    } else {
                        IM_LOGE("im_af uac with 3a: player stop failed ret=%d", ret);
                    }
                    os_msleep(20u);
                    continue;
                }
                context->playback_bytes += (uint32_t)ret;
            } else {
                if (length < 0 && !playback_read_error_logged &&
                    context->playback_active) {
                    IM_LOGE("im_af uac with 3a: playback read failed ret=%d",
                            length);
                    playback_read_error_logged = true;
                }
                os_msleep(1u);
            }
        } else {
            (void)os_thread_waiter_wait_timeout(&context->wakeup,
                context->capture_active ? 5u : 20u);
        }
    }

    if (player_open) {
        int ret = player_stopping ? IM_AF_OK : im_af_player_stop(player);

        while (ret == IM_AF_OK) {
            im_af_player_task_state_t state;

            ret = im_af_player_get_state(player, &state);
            if (ret == IM_AF_OK) {
                os_msleep(10u);
            }
        }
        if (ret != IM_AF_ERR_NOT_FOUND) {
            IM_LOGE("im_af uac with 3a: player shutdown failed ret=%d", ret);
        }
    }
    if (cap_ret == IM_AF_OK) {
        (void)im_af_cap_stop();
    }
}

static struct uac_params g_uac_params = {
    /* playback */
    .p_chmask = UAC_CH_LAYOUT_MONO,
    .p_ssize = UAC_EXAMPLE_FRAME_BYTES,
    .p_srate_num = 1u,
    .p_srates = g_uac_rates,
    .p_srate = UAC_EXAMPLE_RATE_HZ,
    .p_feature = UAC_CONTROL_BIT(UAC_FU_MUTE) |
                 UAC_CONTROL_BIT(UAC_FU_VOLUME),
    .p_feature_callback = im_af_example_uac_playback_feature,
    .start_playback_callback = im_af_example_uac_start_playback,
    .stop_playback_callback = im_af_example_uac_stop_playback,

    /* capture */
    .c_chmask = UAC_CH_LAYOUT_MONO,
    .c_ssize = UAC_EXAMPLE_FRAME_BYTES,
    .c_srate_num = 1u,
    .c_srates = g_uac_rates,
    .c_srate = UAC_EXAMPLE_RATE_HZ,
    .c_feature = UAC_CONTROL_BIT(UAC_FU_MUTE) |
                 UAC_CONTROL_BIT(UAC_FU_VOLUME),
    .c_feature_callback = im_af_example_uac_capture_feature,
    .start_capture_callback = im_af_example_uac_start_capture,
    .stop_capture_callback = im_af_example_uac_stop_capture,

    .buffer_size_ms = UAC_EXAMPLE_BUFFER_MS,
    .connect_cb = im_af_example_uac_connect,
};

static const struct gadget_id g_uac_id = {
    .vendor_id = 0x1d6b,
    .product_id = 0x0101,
};

/* Filesystems are mounted before main; fail before exposing USB on missing INI. */
static int im_af_example_uac_check_ini(void)
{
    FILE *file = fopen(UAC_EXAMPLE_3A_INI_PATH, "rb");
    int first_byte;
    int read_error;

    if (file == NULL) {
        IM_LOGE("im_af uac with 3a: cannot open %s; check /fs mount and "
                "the voxa.ini file in the fs resource image",
                UAC_EXAMPLE_3A_INI_PATH);
        return IM_AF_ERR_IO;
    }
    first_byte = fgetc(file);
    read_error = ferror(file);
    fclose(file);
    if (first_byte == EOF || read_error) {
        IM_LOGE("im_af uac with 3a: ini is empty or unreadable: %s",
                UAC_EXAMPLE_3A_INI_PATH);
        return IM_AF_ERR_IO;
    }
    return IM_AF_OK;
}

int im_af_example_uac_with_3a(void)
{
    thread_ptr_t worker;
    int ret;

    ret = im_af_example_uac_check_ini();
    if (ret != IM_AF_OK) {
        return ret;
    }

    memset(&g_uac_example, 0, sizeof(g_uac_example));
    os_thread_waiter_init(&g_uac_example.wakeup);
    os_mutex_init(&g_uac_example.capture_lock);

    ret = usb_core_init();
    if (ret != 0) {
        IM_LOGE("im_af uac example: USB core init failed ret=%d", ret);
        return IM_AF_ERR_IO;
    }

    ret = im_af_example_uac_audio_init();
    if (ret != IM_AF_OK) {
        return ret;
    }

    worker = os_thread_create("im_af_uac_bridge",
                              UAC_EXAMPLE_WORKER_STACK_BYTES,
                              im_af_example_uac_worker,
                              &g_uac_example);
    if (worker == NULL) {
        im_af_example_uac_audio_deinit();
        return IM_AF_ERR_NO_RESOURCE;
    }

    ret = gadget_uac_init(&g_uac_id, &g_uac_params);
    if (ret != 0) {
        IM_LOGE("im_af uac example: gadget init failed ret=%d", ret);
        g_uac_example.stop = 1;
        im_af_example_uac_wakeup();
        os_thread_join(worker, NULL);
        im_af_example_uac_audio_deinit();
        return IM_AF_ERR_IO;
    }

    IM_LOGI("im_af uac with 3a example: USB ready (%lu Hz mono S16LE)",
            (unsigned long)UAC_EXAMPLE_RATE_HZ);
    return IM_AF_OK;
}
