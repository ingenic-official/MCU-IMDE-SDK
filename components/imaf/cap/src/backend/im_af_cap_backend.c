#include <os.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "im_af_cap_backend.h"
#include "im_af_device.h"
#include "im_log.h"

struct im_af_cap_backend {
    im_af_pcm_format_t format;
    imaf_stream_t *aic_cap_stream;
    imaf_stream_t *aic_loop_stream;
    uint32_t frames_per_period;
    bool aic_cap_started;
    bool aic_loop_started;
    uint32_t volume;
    bool muted;
    bool hw_volume_enabled;
    bool hw_mute_enabled;
};

int im_af_cap_backend_set_volume(im_af_cap_backend_t *backend, uint32_t volume)
{
    imaf_stream_t *stream;
    int ret;

    if (backend == NULL || volume > IM_AF_VOLUME_MAX_PERCENT) {
        return IM_AF_ERR_INVALID_PARAM;
    }
    backend->volume = volume;
    stream = backend->aic_cap_stream;
    if (!backend->aic_cap_started) {
        return IM_AF_OK;
    }
    ret = im_af_device_set_volume(stream, volume > 100u ? 100u : volume);
    if (ret == IM_AF_OK) {
        backend->hw_volume_enabled = volume <= 100u;
    } else if (ret == IM_AF_ERR_UNSUPPORTED || ret == IM_AF_ERR_BAD_STATE) {
        backend->hw_volume_enabled = false;
    }
    return ret;
}

int im_af_cap_backend_set_alcl_gain(im_af_cap_backend_t *backend, uint32_t level)
{
    if (backend == NULL || level > IM_AF_ALCL_GAIN_MAX ||
        backend->aic_cap_stream == NULL) {
        return IM_AF_ERR_UNSUPPORTED;
    }
    return im_af_device_set_alcl_gain(backend->aic_cap_stream, level);
}

bool im_af_cap_backend_hw_volume_enabled(const im_af_cap_backend_t *backend)
{
    return backend != NULL && backend->hw_volume_enabled;
}

bool im_af_cap_backend_hw_mute_enabled(const im_af_cap_backend_t *backend)
{
    return backend != NULL && backend->hw_mute_enabled;
}

int im_af_cap_backend_set_mute(im_af_cap_backend_t *backend, bool mute)
{
    int ret;

    if (backend == NULL) {
        return IM_AF_ERR_INVALID_PARAM;
    }
    ret = im_af_device_set_mute(
        backend->aic_cap_stream,
        mute);
    if (ret == IM_AF_OK) {
        backend->hw_mute_enabled = true;
    } else if (ret == IM_AF_ERR_UNSUPPORTED || ret == IM_AF_ERR_BAD_STATE) {
        backend->hw_mute_enabled = false;
    }
    backend->muted = mute;
    return ret;
}

int im_af_cap_backend_read_cap(im_af_cap_backend_t *backend,
                               void *data, uint32_t frames,
                               im_af_frame_info_t *info,
                               uint32_t timeout_ms)
{
    if (backend == NULL || backend->aic_cap_stream == NULL || data == NULL ||
        info == NULL || !backend->aic_cap_started) {
        return IM_AF_ERR_BAD_STATE;
    }
    return im_af_device_read(backend->aic_cap_stream, data, frames, info, timeout_ms);
}

int im_af_cap_backend_read_loop(im_af_cap_backend_t *backend, void *data, uint32_t frames,
                                im_af_frame_info_t *info, uint32_t timeout_ms)
{
    if (backend == NULL || backend->aic_loop_stream == NULL || data == NULL ||
        info == NULL || !backend->aic_loop_started) {
        return IM_AF_ERR_BAD_STATE;
    }
    return im_af_device_read(backend->aic_loop_stream, data, frames, info, timeout_ms);
}

int im_af_cap_backend_start(im_af_cap_backend_t *backend)
{
    int ret;
    int volume_ret;
    int mute_ret;
    if (backend == NULL || backend->aic_cap_stream == NULL) {
        return IM_AF_ERR_INVALID_PARAM;
    }
    if (backend->aic_cap_started) {
        return backend->aic_loop_stream != NULL && !backend->aic_loop_started ?
               IM_AF_ERR_BAD_STATE : IM_AF_OK;
    }
    IM_LOGI("im_af cap backend: start codec=%u aic_loop=%u aic_cap=%u",
            backend->aic_cap_stream != NULL ? 1u : 0u,
            backend->aic_loop_stream != NULL ? 1u : 0u,
            backend->aic_cap_stream != NULL ? 1u : 0u);
    /* Capture first: the AIC RX path must be running before the LOOP FIFO
     * consumer is armed, otherwise the LOOP stream makes no progress. */
    ret = im_af_device_start(backend->aic_cap_stream);
    if (ret != IM_AF_OK) {
        IM_LOGE("im_af cap backend: AIC capture start failed ret=%d", ret);
        return ret;
    }
    backend->aic_cap_started = true;
    if (backend->aic_loop_stream != NULL) {
        ret = im_af_device_start(backend->aic_loop_stream);
        if (ret != IM_AF_OK) {
            IM_LOGE("im_af cap backend: AIC loop start failed ret=%d", ret);
            (void)im_af_device_stop(backend->aic_cap_stream,
                                    IM_AF_STOP_MODE_DROP);
            backend->aic_cap_started = false;
            return ret;
        }
        backend->aic_loop_started = true;
    }

    volume_ret = im_af_device_set_volume(
        backend->aic_cap_stream,
        backend->volume > 100u ? 100u : backend->volume);
    backend->hw_volume_enabled = volume_ret == IM_AF_OK && backend->volume <= 100u;
    mute_ret = im_af_device_set_mute(
        backend->aic_cap_stream,
        backend->muted);
    backend->hw_mute_enabled = mute_ret == IM_AF_OK;
    if (volume_ret != IM_AF_OK && volume_ret != IM_AF_ERR_UNSUPPORTED) {
        IM_LOGE("im_af cap backend: set volume failed ret=%d", volume_ret);
        return volume_ret;
    }
    if (mute_ret != IM_AF_OK && mute_ret != IM_AF_ERR_UNSUPPORTED) {
        IM_LOGE("im_af cap backend: set mute failed ret=%d", mute_ret);
        return mute_ret;
    }
    IM_LOGI("im_af cap backend: volume=%lu hardware=%u ret=%d",
            (unsigned long)backend->volume,
            backend->hw_volume_enabled ? 1u : 0u, volume_ret);

    return IM_AF_OK;
}

int im_af_cap_backend_stop(im_af_cap_backend_t *backend)
{
    int ret;

    if (backend == NULL || backend->aic_cap_stream == NULL) {
        return IM_AF_ERR_INVALID_PARAM;
    }
    if (!backend->aic_cap_started && !backend->aic_loop_started) {
        return IM_AF_OK;
    }
    /* LOOP stop also stops idle keepalive TX. Retain CAP until that dependency
     * is quiescent; an unrelated PCM owner keeps its playback stream. */
    if (backend->aic_loop_started) {
        ret = im_af_device_stop(backend->aic_loop_stream, IM_AF_STOP_MODE_DROP);
        if (ret != IM_AF_OK) {
            IM_LOGE("im_af cap backend: AIC loop/TX stop failed ret=%d", ret);
            return ret;
        }
        backend->aic_loop_started = false;
    }
    if (backend->aic_cap_started) {
        ret = im_af_device_stop(backend->aic_cap_stream, IM_AF_STOP_MODE_DROP);
        if (ret != IM_AF_OK) {
            IM_LOGE("im_af cap backend: AIC capture stop failed ret=%d", ret);
            return ret;
        }
        backend->aic_cap_started = false;
    }
    backend->hw_volume_enabled = false;
    backend->hw_mute_enabled = false;

    return IM_AF_OK;
}

int im_af_cap_backend_open(const im_af_pcm_format_t *format,
                           uint32_t frames_per_period,
                           uint32_t buffer_time_ms,
                           uint32_t period_time_ms,
                           bool loop_enabled,
                           im_af_cap_backend_t **backend_out)
{
    im_af_cap_backend_t *backend;
    im_af_device_cfg_t cfg;
    im_af_audio_device_info_t aic_cap;
    im_af_audio_device_info_t aic_loop;
    int ret;
    if (format == NULL || backend_out == NULL || frames_per_period == 0u ||
        buffer_time_ms == 0u || period_time_ms == 0u ||
        period_time_ms > buffer_time_ms || !im_af_pcm_format_valid(format)) {
        return IM_AF_ERR_INVALID_PARAM;
    }
    backend = (im_af_cap_backend_t *)calloc(1u, sizeof(*backend));
    if (backend == NULL) {
        IM_LOGE("im_af cap backend: alloc failed");
        return IM_AF_ERR_NO_RESOURCE;
    }
    backend->format = *format;
    backend->frames_per_period = frames_per_period;
    backend->volume = 100u;
    ret = im_af_device_get(IM_AF_AUDIO_DEVICE_AIC_CAP, &aic_cap);
    if (ret != IM_AF_OK) {
        IM_LOGE("im_af cap backend: get AIC capture device failed ret=%d", ret);
        free(backend);
        return ret;
    }
    if (loop_enabled) {
        ret = im_af_device_get(IM_AF_AUDIO_DEVICE_AIC_LOOP, &aic_loop);
        if (ret != IM_AF_OK) {
            IM_LOGE("im_af cap backend: get AIC loop device failed ret=%d", ret);
            free(backend);
            return ret;
        }
    }
    IM_LOGI("im_af cap backend: codec=%s aic_cap=%s aic_loop=%s",
            aic_cap.name, aic_cap.name,
            loop_enabled ? aic_loop.name : "none");
    cfg.role = IM_AF_AUDIO_DEVICE_AIC_CAP;
    cfg.type = IM_AF_STREAM_CAPTURE;
    cfg.format = *format;
    cfg.buffer_time_ms = buffer_time_ms;
    cfg.period_time_ms = period_time_ms;
    ret = im_af_device_open(&cfg, &backend->aic_cap_stream);
    if (ret != IM_AF_OK) {
        IM_LOGE("im_af cap backend: open AIC capture failed ret=%d", ret);
        free(backend);
        return ret;
    }
    if (loop_enabled) {
        cfg.type = IM_AF_STREAM_LOOP;
        cfg.role = IM_AF_AUDIO_DEVICE_AIC_LOOP;
        ret = im_af_device_open(&cfg, &backend->aic_loop_stream);
        if (ret != IM_AF_OK) {
            IM_LOGE("im_af cap backend: open AIC loop failed ret=%d", ret);
            im_af_device_close(backend->aic_cap_stream);
            free(backend);
            return ret;
        }
    }
    *backend_out = backend;

    return IM_AF_OK;
}

int im_af_cap_backend_close(im_af_cap_backend_t *backend)
{
    int ret;

    if (backend == NULL) {
        return IM_AF_OK;
    }
    ret = im_af_cap_backend_stop(backend);
    if (ret != IM_AF_OK) {
        return ret;
    }
    ret = im_af_device_close(backend->aic_loop_stream);
    if (ret != IM_AF_OK) {
        return ret;
    }
    backend->aic_loop_stream = NULL;
    ret = im_af_device_close(backend->aic_cap_stream);
    if (ret != IM_AF_OK) {
        return ret;
    }
    backend->aic_cap_stream = NULL;
    free(backend);

    return IM_AF_OK;
}
