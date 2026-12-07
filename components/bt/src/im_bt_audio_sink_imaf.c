/**
 * @file im_bt_audio_sink_imaf.c
 * @brief Bluetooth audio sink playback port on top of the IMAF Player.
 *
 * The port accepts interleaved PCM from the Bluetooth host task, applies the
 * AVRCP absolute volume and feeds an IMAF Player stream. The Player owns the
 * input queue, format conversion, prefill and underrun policy, so this file
 * only translates the Bluetooth stream lifecycle into player lifetime:
 *
 *   A2DP stream start  -> im_af_player_open_stream()
 *   media packet       -> im_af_player_write()
 *   suspend/stop       -> stop + wait for auto-close; the next packet reopens
 *
 * The Player is process-wide and its output format belongs to the board, so
 * the application/board must initialise it before the port is opened. This
 * file never configures the hardware output; it only creates one stream per
 * A2DP session for the source format the phone negotiated.
 */

#include "im_bt_audio_sink.h"

#include <string.h>

#include "im_af_player.h"
#include "im_check.h"
#include "im_config.h"
#include "im_log.h"
#include "im_time.h"
#include "os/os.h"

#define IM_BT_SINK_START_THRESHOLD_MS 80u
#define IM_BT_SINK_RESUME_THRESHOLD_MS 40u
#define IM_BT_SINK_RELEASE_TIMEOUT_MS 2000u
#define IM_BT_SINK_RELEASE_POLL_MS 10u
#define IM_BT_SINK_MAX_SAMPLES (IM_BT_AUDIO_SINK_MAX_FRAMES * IM_BT_AUDIO_SINK_MAX_CHANNELS)

typedef struct {
    im_af_player_handle_t handle;
    uint32_t sample_rate_hz;
    uint8_t channels;
    bool open;
    uint8_t volume_0_127;
} bt_audio_sink_t;

static bt_audio_sink_t s_sink = {
    .handle = IM_AF_PLAYER_INVALID_HANDLE,
    .volume_0_127 = 127u,
};

static int16_t s_scaled[IM_BT_SINK_MAX_SAMPLES];

static error_code_t bt_audio_sink_stop(void);

static error_code_t bt_audio_sink_map_error(int af_ret)
{
    switch (af_ret) {
    case IM_AF_OK:
        return IM_OK;
    case IM_AF_ERR_INVALID_PARAM:
        return IM_ERR_INVALID_PARAM;
    case IM_AF_ERR_NO_RESOURCE:
        return IM_ERR_NO_MEMORY;
    case IM_AF_ERR_NOT_FOUND:
        return IM_ERR_NOT_FOUND;
    case IM_AF_ERR_NOT_READY:
        return IM_ERR_NOT_READY;
    case IM_AF_ERR_TIMEOUT:
        return IM_ERR_TIMEOUT;
    case IM_AF_ERR_BUSY:
    case IM_AF_ERR_OVERFLOW:
        return IM_ERR_BUSY;
    case IM_AF_ERR_UNSUPPORTED:
    case IM_AF_ERR_FORMAT:
        return IM_ERR_UNSUPPORTED;
    case IM_AF_ERR_BAD_STATE:
        return IM_ERR_INVALID_STATE;
    case IM_AF_ERR_UNDERFLOW:
        return IM_ERR_NOT_READY;
    default:
        return IM_ERR_IO;
    }
}

static error_code_t bt_audio_sink_open_stream(void)
{
    im_af_player_task_cfg_t task_cfg;
    im_af_player_stream_cfg_t stream_cfg;
    im_af_player_handle_t handle = IM_AF_PLAYER_INVALID_HANDLE;
    int ret;

    ret = im_af_player_task_cfg_set_default(&task_cfg);
    if (ret != IM_AF_OK) {
        return bt_audio_sink_map_error(ret);
    }
    task_cfg.name = "bt_a2dp_sink";
    task_cfg.pri = IM_AF_PLAYER_PRI_HIGH;
    task_cfg.auto_start = true;
    /* The Player output worker is detached. Let it release its backend and
     * stream after stop instead of forcing close from the Bluetooth host. */
    task_cfg.auto_close = true;

    ret = im_af_player_stream_cfg_set_default(&stream_cfg);
    if (ret != IM_AF_OK) {
        return bt_audio_sink_map_error(ret);
    }
    stream_cfg.pcm_input_format.sample_rate_hz = s_sink.sample_rate_hz;
    stream_cfg.pcm_input_format.channels = s_sink.channels;
    stream_cfg.pcm_input_format.bits_per_sample = 16u;
    stream_cfg.pcm_input_format.sample_format = IM_AF_SAMPLE_S16LE;
    stream_cfg.start_threshold_ms = IM_BT_SINK_START_THRESHOLD_MS;
    stream_cfg.resume_threshold_ms = IM_BT_SINK_RESUME_THRESHOLD_MS;
    stream_cfg.overflow_policy = IM_AF_PLAYER_OVERFLOW_DROP_NEW;
    stream_cfg.underflow_policy = IM_AF_PLAYER_UNDERFLOW_SILENCE;

    ret = im_af_player_open_stream(&stream_cfg, &task_cfg, &handle);
    if (ret != IM_AF_OK) {
        IM_LOGE("bt audio: open stream failed ret=%d", ret);
        return bt_audio_sink_map_error(ret);
    }

    s_sink.handle = handle;
    return IM_OK;
}

static error_code_t bt_audio_sink_open(uint32_t sample_rate_hz, uint8_t channels)
{
    error_code_t ret;

    IM_PARAM_CHECK(sample_rate_hz != 0U);
    IM_PARAM_CHECK(channels != 0U && channels <= IM_BT_AUDIO_SINK_MAX_CHANNELS);

    if (!im_af_player_is_initialized()) {
        IM_LOGE("bt audio: player is not initialized by the board");
        return IM_ERR_NOT_READY;
    }

    /* A codec reconfiguration may reopen the stream; release the old one. */
    if (s_sink.handle != IM_AF_PLAYER_INVALID_HANDLE) {
        ret = bt_audio_sink_stop();
        if (ret != IM_OK) {
            return ret;
        }
    }

    s_sink.sample_rate_hz = sample_rate_hz;
    s_sink.channels = channels;

    /* Open immediately so resource failures are reported here rather than on
     * the first media packet. The Player buffers until its start threshold. */
    ret = bt_audio_sink_open_stream();
    if (ret != IM_OK) {
        s_sink.sample_rate_hz = 0u;
        s_sink.channels = 0u;
        return ret;
    }

    s_sink.open = true;
    return IM_OK;
}

static error_code_t bt_audio_sink_write(const int16_t *pcm, uint32_t frames, uint32_t timeout_ms)
{
    uint32_t samples;
    uint32_t i;
    uint32_t bytes;
    int ret;

    IM_PARAM_CHECK(pcm != NULL);
    IM_PARAM_CHECK(frames != 0U && frames <= IM_BT_AUDIO_SINK_MAX_FRAMES);
    if (!s_sink.open) {
        return IM_ERR_NOT_READY;
    }

    /* stop() kept the configuration; the first packet after it restarts. */
    if (s_sink.handle == IM_AF_PLAYER_INVALID_HANDLE) {
        ret = bt_audio_sink_open_stream();
        if (ret != IM_OK) {
            return ret;
        }
    }

    samples = frames * s_sink.channels;

    /* Apply the peer's AVRCP absolute volume plus the configured boost before
     * handing the block to the shared Player, so other inputs keep their own
     * level. Saturation bounds clipping instead of wrapping. */
    {
        int32_t gain_percent =
            ((int32_t)s_sink.volume_0_127 * CONFIG_BT_SERVICE_AUDIO_SINK_VOLUME_BOOST) / 127;

        if (gain_percent == 100) {
            memcpy(s_scaled, pcm, samples * sizeof(s_scaled[0]));
        } else {
            for (i = 0u; i < samples; i++) {
                int32_t value = ((int32_t)pcm[i] * gain_percent) / 100;

                if (value > INT16_MAX) {
                    value = INT16_MAX;
                } else if (value < INT16_MIN) {
                    value = INT16_MIN;
                }
                s_scaled[i] = (int16_t)value;
            }
        }
    }

    bytes = samples * (uint32_t)sizeof(s_scaled[0]);
    ret = im_af_player_write(s_sink.handle, s_scaled, bytes, timeout_ms);
    if (ret < 0) {
        if (ret == IM_AF_ERR_NOT_FOUND) {
            s_sink.handle = IM_AF_PLAYER_INVALID_HANDLE;
        }
        return bt_audio_sink_map_error(ret);
    }
    if ((uint32_t)ret != bytes) {
        return IM_ERR_IO;
    }
    return IM_OK;
}

static error_code_t bt_audio_sink_wait_released(im_af_player_handle_t handle)
{
    uint32_t started_ms = sys_time_get_ms();

    while (1) {
        im_af_player_task_state_t state;
        int ret = im_af_player_get_state(handle, &state);

        if (ret == IM_AF_ERR_NOT_FOUND) {
            return IM_OK;
        }
        if (ret != IM_AF_OK) {
            IM_LOGE("bt audio: player state query failed ret=%d", ret);
            return bt_audio_sink_map_error(ret);
        }
        if ((uint32_t)(sys_time_get_ms() - started_ms) >= IM_BT_SINK_RELEASE_TIMEOUT_MS) {
            IM_LOGW("bt audio: player release timed out handle=%lu",
                    (unsigned long)handle);
            return IM_ERR_TIMEOUT;
        }
        os_msleep(IM_BT_SINK_RELEASE_POLL_MS);
    }
}

static error_code_t bt_audio_sink_stop(void)
{
    error_code_t ret;
    im_af_player_handle_t handle = s_sink.handle;
    int af_ret;

    if (handle == IM_AF_PLAYER_INVALID_HANDLE) {
        return IM_OK;
    }

    /* The output worker must release the backend itself. Keep the handle
     * until get_state() confirms that auto-close has removed the task. */
    af_ret = im_af_player_stop(handle);
    if (af_ret == IM_AF_ERR_NOT_FOUND) {
        s_sink.handle = IM_AF_PLAYER_INVALID_HANDLE;
        return IM_OK;
    }
    if (af_ret != IM_AF_OK) {
        return bt_audio_sink_map_error(af_ret);
    }

    ret = bt_audio_sink_wait_released(handle);
    if (ret != IM_OK) {
        return ret;
    }
    s_sink.handle = IM_AF_PLAYER_INVALID_HANDLE;
    return IM_OK;
}

static error_code_t bt_audio_sink_close(void)
{
    error_code_t ret = bt_audio_sink_stop();

    if (ret != IM_OK) {
        return ret;
    }
    s_sink.open = false;
    s_sink.sample_rate_hz = 0u;
    s_sink.channels = 0u;
    return ret;
}

static error_code_t bt_audio_sink_set_volume(uint8_t volume_0_127)
{
    s_sink.volume_0_127 = (volume_0_127 > 127u) ? 127u : volume_0_127;
    return IM_OK;
}

static im_bt_audio_sink_state_t bt_audio_sink_get_state(void)
{
    im_af_player_task_state_t state;

    if (!s_sink.open) {
        return IM_BT_AUDIO_SINK_CLOSED;
    }
    if (s_sink.handle == IM_AF_PLAYER_INVALID_HANDLE) {
        return IM_BT_AUDIO_SINK_OPEN;
    }
    if (im_af_player_get_state(s_sink.handle, &state) != IM_AF_OK) {
        return IM_BT_AUDIO_SINK_ERROR;
    }
    if (state == IM_AF_PLAYER_ERROR) {
        return IM_BT_AUDIO_SINK_ERROR;
    }
    if (state == IM_AF_PLAYER_RUNNING) {
        return IM_BT_AUDIO_SINK_RUNNING;
    }
    return IM_BT_AUDIO_SINK_OPEN;
}

/* Built-in implementation, registered by im_bt_service_prepare(). A different
 * audio backend replaces this table with im_bt_audio_sink_register_ops()
 * without changing the Bluetooth code. */
static const im_bt_audio_sink_ops_t s_imaf_ops = {
    .open = bt_audio_sink_open,
    .write = bt_audio_sink_write,
    .stop = bt_audio_sink_stop,
    .close = bt_audio_sink_close,
    .volume_set = bt_audio_sink_set_volume,
    .state_get = bt_audio_sink_get_state,
};

error_code_t im_bt_audio_sink_imaf_register(void)
{
    return im_bt_audio_sink_register_ops(&s_imaf_ops);
}
