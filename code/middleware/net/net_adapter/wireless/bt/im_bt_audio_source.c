/**
 * @file im_bt_audio_source.c
 * @brief Bounded PCM queue; neither Host nor UI performs file I/O here.
 */
#include "im_bt_audio_source.h"

#include "im_check.h"
#include "os/os.h"
#include <string.h>

static DEFINE_MUTEX(s_state_lock);
static int16_t s_pcm[IM_BT_AUDIO_SOURCE_CAPACITY_FRAMES * IM_BT_AUDIO_SOURCE_CHANNELS];
static uint32_t s_read;
static uint32_t s_write;
static im_bt_audio_source_status_t s_status;

void im_bt_audio_source_reset(bool clear_format)
{
    os_mutex_lock(&s_state_lock);
    ++s_status.generation;
    s_status.active = false;
    s_status.eos = false;
    s_status.buffered_frames = 0U;
    s_read = s_write = 0U;
    if (clear_format) {
        s_status.sample_rate_hz = 0U;
    }
    os_mutex_unlock(&s_state_lock);
}

void im_bt_audio_source_configure(uint32_t sample_rate_hz)
{
    im_bt_audio_source_reset(true);
    os_mutex_lock(&s_state_lock);
    s_status.sample_rate_hz = sample_rate_hz;
    os_mutex_unlock(&s_state_lock);
}

error_code_t im_bt_audio_source_begin(uint32_t *generation_out)
{
    IM_PARAM_CHECK(generation_out != NULL);
    os_mutex_lock(&s_state_lock);
    if (s_status.sample_rate_hz == 0U) {
        os_mutex_unlock(&s_state_lock);
        return IM_ERR_NOT_READY;
    }
    ++s_status.generation;
    s_status.active = true;
    s_status.eos = false;
    s_status.buffered_frames = 0U;
    s_read = s_write = 0U;
    *generation_out = s_status.generation;
    os_mutex_unlock(&s_state_lock);
    return IM_OK;
}

error_code_t im_bt_audio_source_write(uint32_t generation, const int16_t *pcm, uint32_t frames)
{
    IM_PARAM_CHECK(pcm != NULL);
    IM_PARAM_CHECK(frames != 0U && frames <= 1024U);
    os_mutex_lock(&s_state_lock);
    if (!s_status.active || s_status.eos || generation != s_status.generation) {
        os_mutex_unlock(&s_state_lock);
        return IM_ERR_NOT_READY;
    }
    if (frames > IM_BT_AUDIO_SOURCE_CAPACITY_FRAMES - s_status.buffered_frames) {
        os_mutex_unlock(&s_state_lock);
        return IM_ERR_BUSY;
    }
    uint32_t first = IM_BT_AUDIO_SOURCE_CAPACITY_FRAMES - s_write;
    if (first > frames) {
        first = frames;
    }
    memcpy(&s_pcm[s_write * 2U], pcm, first * 4U);
    memcpy(s_pcm, pcm + first * 2U, (frames - first) * 4U);
    s_write = (s_write + frames) % IM_BT_AUDIO_SOURCE_CAPACITY_FRAMES;
    s_status.buffered_frames += frames;
    os_mutex_unlock(&s_state_lock);
    return IM_OK;
}

error_code_t im_bt_audio_source_eos(uint32_t generation)
{
    os_mutex_lock(&s_state_lock);
    if (!s_status.active || generation != s_status.generation) {
        os_mutex_unlock(&s_state_lock);
        return IM_ERR_NOT_READY;
    }
    s_status.eos = true;
    os_mutex_unlock(&s_state_lock);
    return IM_OK;
}

error_code_t im_bt_audio_source_status_get(im_bt_audio_source_status_t *status_out)
{
    IM_PARAM_CHECK(status_out != NULL);
    os_mutex_lock(&s_state_lock);
    *status_out = s_status;
    os_mutex_unlock(&s_state_lock);
    return IM_OK;
}

error_code_t im_bt_audio_source_read(int16_t *pcm_out, uint32_t frames)
{
    IM_PARAM_CHECK(pcm_out != NULL);
    IM_PARAM_CHECK(frames != 0U && frames <= 128U);
    os_mutex_lock(&s_state_lock);
    if (!s_status.active || s_status.buffered_frames == 0U ||
        (s_status.buffered_frames < frames && !s_status.eos)) {
        os_mutex_unlock(&s_state_lock);
        return IM_ERR_NOT_READY;
    }
    uint32_t count = s_status.buffered_frames < frames ? s_status.buffered_frames : frames;
    uint32_t first = IM_BT_AUDIO_SOURCE_CAPACITY_FRAMES - s_read;
    if (first > count) {
        first = count;
    }
    memcpy(pcm_out, &s_pcm[s_read * 2U], first * 4U);
    memcpy(pcm_out + first * 2U, s_pcm, (count - first) * 4U);
    memset(pcm_out + count * 2U, 0, (frames - count) * 4U);
    s_read = (s_read + count) % IM_BT_AUDIO_SOURCE_CAPACITY_FRAMES;
    s_status.buffered_frames -= count;
    os_mutex_unlock(&s_state_lock);
    return IM_OK;
}
