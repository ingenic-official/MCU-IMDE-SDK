/**
 * @file im_bt_audio_sink.c
 * @brief Dispatcher for the Bluetooth audio playback port.
 *
 * This file contains no audio code: it forwards to the implementation
 * registered by the capability layer (components/bt). The Bluetooth driver
 * only ever links against this dispatcher, so the device layer never depends
 * on the component that owns the actual playback backend.
 */

#include "im_bt_audio_sink.h"

#include <stddef.h>

#include "im_check.h"

static const im_bt_audio_sink_ops_t *s_ops;

error_code_t im_bt_audio_sink_register_ops(const im_bt_audio_sink_ops_t *ops)
{
    IM_PARAM_CHECK(ops != NULL);
    s_ops = ops;
    return IM_OK;
}

error_code_t im_bt_audio_sink_open(uint32_t sample_rate_hz, uint8_t channels)
{
    IM_PARAM_CHECK(sample_rate_hz != 0U);
    IM_PARAM_CHECK(channels != 0U && channels <= IM_BT_AUDIO_SINK_MAX_CHANNELS);
    if (s_ops == NULL) {
        return IM_ERR_NOT_READY;
    }
    if (s_ops->open == NULL) {
        return IM_ERR_UNSUPPORTED;
    }
    return s_ops->open(sample_rate_hz, channels);
}

error_code_t im_bt_audio_sink_write(const int16_t *pcm, uint32_t frames, uint32_t timeout_ms)
{
    IM_PARAM_CHECK(pcm != NULL);
    IM_PARAM_CHECK(frames != 0U && frames <= IM_BT_AUDIO_SINK_MAX_FRAMES);
    if (s_ops == NULL) {
        return IM_ERR_NOT_READY;
    }
    if (s_ops->write == NULL) {
        return IM_ERR_UNSUPPORTED;
    }
    return s_ops->write(pcm, frames, timeout_ms);
}

error_code_t im_bt_audio_sink_stop(void)
{
    if (s_ops == NULL) {
        return IM_ERR_NOT_READY;
    }
    if (s_ops->stop == NULL) {
        return IM_ERR_UNSUPPORTED;
    }
    return s_ops->stop();
}

error_code_t im_bt_audio_sink_close(void)
{
    if (s_ops == NULL) {
        return IM_ERR_NOT_READY;
    }
    if (s_ops->close == NULL) {
        return IM_ERR_UNSUPPORTED;
    }
    return s_ops->close();
}

error_code_t im_bt_audio_sink_set_volume(uint8_t volume_0_127)
{
    if (s_ops == NULL) {
        return IM_ERR_NOT_READY;
    }
    if (s_ops->volume_set == NULL) {
        return IM_ERR_UNSUPPORTED;
    }
    return s_ops->volume_set(volume_0_127);
}

error_code_t im_bt_audio_sink_get_state(im_bt_audio_sink_state_t *state_out)
{
    IM_PARAM_CHECK(state_out != NULL);
    if (s_ops == NULL) {
        return IM_ERR_NOT_READY;
    }
    if (s_ops->state_get == NULL) {
        return IM_ERR_UNSUPPORTED;
    }
    *state_out = s_ops->state_get();
    return IM_OK;
}
