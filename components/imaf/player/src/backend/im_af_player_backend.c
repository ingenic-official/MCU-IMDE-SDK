#include "im_time.h"
#include <os.h>
#include <stdio.h>
#include <stdlib.h>
#include "im_af_device.h"
#include "im_af_player_backend.h"
#include "im_log.h"

struct im_af_player_backend {
    im_af_pcm_format_t format;
    imaf_stream_t *pwma_stream;
    imaf_stream_t *aic_playback_stream;
    bool pwma_started;
    bool aic_playback_started;
    bool keepalive;
    uint32_t period_frames;
};

uint32_t im_af_player_backend_period_bytes(const im_af_player_backend_t *backend)
{
    return backend == NULL ? 0u : backend->period_frames * im_af_frame_bytes(&backend->format);
}

uint32_t im_af_player_backend_frame_bytes(const im_af_player_backend_t *backend)
{
    return backend == NULL ? 0u : im_af_frame_bytes(&backend->format);
}

int im_af_player_backend_set_volume(im_af_player_backend_t *backend, uint32_t volume)
{
    if (backend == NULL || backend->pwma_stream == NULL) {
        return IM_AF_ERR_INVALID_PARAM;
    }
    return im_af_device_set_volume(backend->pwma_stream, volume);
}

int im_af_player_backend_set_mute(im_af_player_backend_t *backend, bool mute)
{
    if (backend == NULL || backend->pwma_stream == NULL) {
        return IM_AF_ERR_INVALID_PARAM;
    }
    return im_af_device_set_mute(backend->pwma_stream, mute);
}

int im_af_player_backend_write(im_af_player_backend_t *backend, const void *data,
                               uint32_t frames, uint32_t timeout_ms)
{
    int pwma_frames;
    int aic_frames;

    if (backend == NULL || backend->pwma_stream == NULL || data == NULL) {
        return IM_AF_ERR_INVALID_PARAM;
    }
    if (!backend->pwma_started) {
        IM_LOGE("im_af backend: write before start");
        return IM_AF_ERR_BAD_STATE;
    }
    if (backend->keepalive) {
        return im_af_device_playback_keepalive_write(backend->pwma_stream, data, frames, timeout_ms);
    }

    pwma_frames = im_af_device_write(backend->pwma_stream, data,
                                     frames, timeout_ms);
    if (pwma_frames < 0) {
        IM_LOGE("im_af backend: PWMA write failed ret=%d req=%lu timeout=%lu "
                "state=%d pos=%llu",
                pwma_frames, (unsigned long)frames, (unsigned long)timeout_ms,
                im_af_device_get_state(backend->pwma_stream),
                (unsigned long long)im_af_device_position(backend->pwma_stream));
        return pwma_frames;
    }
    if (pwma_frames != (int)frames) {
        IM_LOGE("im_af backend: PWMA short write=%d req=%lu timeout=%lu "
                "state=%d pos=%llu",
                pwma_frames, (unsigned long)frames, (unsigned long)timeout_ms,
                im_af_device_get_state(backend->pwma_stream),
                (unsigned long long)im_af_device_position(backend->pwma_stream));
        return IM_AF_ERR_IO;
    }

    if (backend->aic_playback_started) {
        aic_frames = im_af_device_write(backend->aic_playback_stream, data,
                                        frames, timeout_ms);
        if (aic_frames < 0) {
            /* Keep the cause: a full ring must stay retryable. */
            IM_LOGE("im_af backend: AIC write failed ret=%d req=%lu timeout=%lu "
                    "state=%d pos=%llu",
                    aic_frames, (unsigned long)frames, (unsigned long)timeout_ms,
                    im_af_device_get_state(backend->aic_playback_stream),
                    (unsigned long long)im_af_device_position(backend->aic_playback_stream));
            return aic_frames;
        }
        if (aic_frames != (int)frames) {
            IM_LOGE("im_af backend: AIC short write=%d req=%lu timeout=%lu "
                    "state=%d pos=%llu",
                    aic_frames, (unsigned long)frames, (unsigned long)timeout_ms,
                    im_af_device_get_state(backend->aic_playback_stream),
                    (unsigned long long)im_af_device_position(backend->aic_playback_stream));
            return IM_AF_ERR_IO;
        }
    }

    return pwma_frames;
}

/* Flush the last PCM of ordinary playback before waiting for PWMA. */
static int im_af_player_backend_drain_begin(im_af_player_backend_t *backend)
{
    int ret;

    if (backend->aic_playback_started) {
        ret = im_af_device_flush(backend->aic_playback_stream);
        if (ret != IM_AF_OK && ret != IM_AF_ERR_NOT_READY) {
            return ret;
        }
    }
    /* Flush also starts a short clip that never reached the prefill threshold.
     * NOT_READY is expected when an empty deferred stream has nothing to drain. */
    ret = im_af_device_flush(backend->pwma_stream);
    return ret == IM_AF_ERR_NOT_READY ? IM_AF_OK : ret;
}

int im_af_player_backend_drain(im_af_player_backend_t *backend, uint32_t timeout_ms)
{
    uint64_t start_us;
    int stop_ret;
    int ret;

    if (backend == NULL || backend->pwma_stream == NULL) {
        return IM_AF_ERR_INVALID_PARAM;
    }
    if (backend->keepalive) {
        return im_af_device_playback_keepalive_drain(backend->pwma_stream, timeout_ms);
    }

    ret = im_af_player_backend_drain_begin(backend);
    start_us = sys_time_get_us();
    while (ret == IM_AF_OK && im_af_device_delay(backend->pwma_stream) != 0u) {
        if (timeout_ms != UINT32_MAX &&
            sys_time_get_us() - start_us >= (uint64_t)timeout_ms * 1000u) {
            IM_LOGE("im_af backend: drain timeout=%lu", (unsigned long)timeout_ms);
            ret = IM_AF_ERR_TIMEOUT;
            break;
        }
        os_msleep(1u);
    }
    stop_ret = im_af_player_backend_stop(backend, IM_AF_STOP_MODE_DROP);
    return ret != IM_AF_OK ? ret : stop_ret;
}

int im_af_player_backend_start(im_af_player_backend_t *backend)
{
    int ret;
    if (backend == NULL || backend->pwma_stream == NULL) {
        return IM_AF_ERR_INVALID_PARAM;
    }
    if (backend->pwma_started) {
        return IM_AF_OK;
    }
    if (backend->keepalive) {
        backend->pwma_started = true;
        backend->aic_playback_started = true;
        return IM_AF_OK;
    }
    ret = im_af_device_start(backend->pwma_stream);
    if (ret != IM_AF_OK) {
        IM_LOGE("im_af backend: PWMA start failed ret=%d", ret);
        return ret;
    }
    backend->pwma_started = true;
    if (backend->aic_playback_stream != NULL) {
        ret = im_af_device_start(backend->aic_playback_stream);
        if (ret != IM_AF_OK) {
            IM_LOGE("im_af backend: AIC start failed ret=%d", ret);
            im_af_device_stop(backend->pwma_stream, IM_AF_STOP_MODE_DROP);
            backend->pwma_started = false;
            return ret;
        }
        backend->aic_playback_started = true;
    }
    return IM_AF_OK;
}

int im_af_player_backend_stop(im_af_player_backend_t *backend, im_af_stream_stop_mode_t mode)
{
    int ret = IM_AF_OK;
    int stop_ret;

    if (backend == NULL || backend->pwma_stream == NULL) {
        return IM_AF_ERR_INVALID_PARAM;
    }
    if (backend->keepalive) {
        backend->pwma_started = false;
        backend->aic_playback_started = false;
        return IM_AF_OK;
    }
    if (backend->aic_playback_started) {
        backend->aic_playback_started = false;
        stop_ret = im_af_device_stop(backend->aic_playback_stream, mode);
        if (stop_ret != IM_AF_OK) {
            IM_LOGE("im_af backend: AIC stop failed ret=%d", stop_ret);
        }
        if (ret == IM_AF_OK && stop_ret != IM_AF_OK) {
            ret = IM_AF_ERR_IO;
        }
    }
    if (backend->pwma_started) {
        backend->pwma_started = false;
        stop_ret = im_af_device_stop(backend->pwma_stream, mode);
        if (stop_ret != IM_AF_OK) {
            IM_LOGE("im_af backend: PWMA stop failed ret=%d", stop_ret);
        }
        if (ret == IM_AF_OK && stop_ret != IM_AF_OK) {
            ret = IM_AF_ERR_IO;
        }
    }
    return ret;
}

int im_af_player_backend_open(const im_af_pcm_format_t *format,
                              bool use_aic_path,
                              uint32_t buffer_time_ms,
                              uint32_t period_time_ms,
                              im_af_player_backend_t **backend_out)
{
    im_af_player_backend_t *backend;
    im_af_device_cfg_t cfg;
    im_af_audio_device_info_t pwma;
    int ret;

    if (format == NULL || backend_out == NULL ||
        !im_af_pcm_format_valid(format) || buffer_time_ms == 0u ||
        period_time_ms == 0u || period_time_ms > buffer_time_ms) {
        return IM_AF_ERR_INVALID_PARAM;
    }
    backend = (im_af_player_backend_t *)calloc(1u, sizeof(*backend));
    if (backend == NULL) {
        IM_LOGE("im_af backend: alloc failed");
        return IM_AF_ERR_NO_RESOURCE;
    }
    backend->format = *format;
    backend->period_frames = (uint32_t)(((uint64_t)format->sample_rate_hz *
                                         period_time_ms) / 1000u);
    if (backend->period_frames == 0u) {
        backend->period_frames = 1u;
    }
    cfg.role = IM_AF_AUDIO_DEVICE_PWMA;
    cfg.type = IM_AF_STREAM_PLAYBACK;
    cfg.format = *format;
    cfg.buffer_time_ms = buffer_time_ms;
    cfg.period_time_ms = period_time_ms;

    ret = im_af_device_get(IM_AF_AUDIO_DEVICE_PWMA, &pwma);
    if (ret != IM_AF_OK) {
        IM_LOGE("im_af backend: get PWMA device failed ret=%d", ret);
        free(backend);
        return ret;
    }
    if (use_aic_path) {
        /* The device layer owns the AIC playback stream; acquire it for this
         * playback session instead of opening a private one. */
        cfg.role = IM_AF_AUDIO_DEVICE_AIC_PLAYBACK;
        ret = im_af_device_playback_acquire(&cfg, &backend->aic_playback_stream);
        if (ret != IM_AF_OK) {
            IM_LOGE("im_af backend: acquire AIC playback failed ret=%d", ret);
            free(backend);
            return ret;
        }
        IM_LOGD("im_af player backend: pwma=%s aic-playback=shared",
                pwma.name);
        cfg.role = IM_AF_AUDIO_DEVICE_PWMA;
        ret = im_af_device_playback_keepalive_acquire(backend->aic_playback_stream,
                                                      &backend->pwma_stream);
        if (ret == IM_AF_OK) {
            backend->keepalive = true;
        } else if (ret != IM_AF_ERR_UNSUPPORTED) {
            goto cleanup;
        }
    }
    if (!backend->keepalive) {
        ret = im_af_device_open(&cfg, &backend->pwma_stream);
        if (ret != IM_AF_OK) {
            IM_LOGE("im_af backend: open PWMA failed ret=%d", ret);
            goto cleanup;
        }
    }
    *backend_out = backend;
    return IM_AF_OK;

cleanup:
    if (backend->aic_playback_stream != NULL) {
        int release_ret = im_af_device_playback_release(backend->aic_playback_stream);

        if (release_ret != IM_AF_OK) {
            /* Match the API's close-retry contract on a partial open. */
            *backend_out = backend;
            return release_ret;
        }
    }
    free(backend);
    return ret;
}

int im_af_player_backend_close(im_af_player_backend_t *backend)
{
    int ret;

    if (backend == NULL) {
        return IM_AF_OK;
    }
    if (backend->keepalive && backend->pwma_stream != NULL) {
        ret = im_af_device_playback_keepalive_release(backend->pwma_stream);
        if (ret != IM_AF_OK) {
            return ret;
        }
        backend->pwma_stream = NULL;
    }
    if (backend->aic_playback_stream != NULL) {
        ret = im_af_device_playback_release(backend->aic_playback_stream);
        if (ret != IM_AF_OK) {
            IM_LOGE("im_af backend: release AIC playback failed ret=%d", ret);
            return ret;
        }
        backend->aic_playback_stream = NULL;
    }
    if (backend->pwma_stream != NULL) {
        ret = im_af_device_close(backend->pwma_stream);
        if (ret != IM_AF_OK) {
            IM_LOGE("im_af backend: close PWMA failed ret=%d", ret);
            return ret;
        }
        backend->pwma_stream = NULL;
    }
    free(backend);
    return IM_AF_OK;
}
