#include <os.h>
#include <stdlib.h>
#include <string.h>
#include "im_af_cap_common.h"
#include "im_af_device.h"
#include "im_log.h"

#define IM_AF_CAP_OUTPUT_VALID_MASK \
    (IM_AF_CAP_OUTPUT_CAP | IM_AF_CAP_OUTPUT_LOOP | \
     IM_AF_CAP_OUTPUT_PROCESSED | IM_AF_CAP_OUTPUT_PROCESSED_FOR_VI)

static im_af_cap_session_t *g_cap_session;
/* Serialize session and stream lifecycle transitions in task context. */
static unsigned int g_cap_lifecycle_gate;
static unsigned int g_cap_refs;
static unsigned int g_cap_start_refs;
static bool g_cap_deinit_pending;

static void im_af_cap_lifecycle_lock(void)
{
    while (__atomic_exchange_n(&g_cap_lifecycle_gate, 1U, __ATOMIC_ACQUIRE) != 0U) {
        os_msleep(1u);
    }
}

static void im_af_cap_lifecycle_unlock(void)
{
    __atomic_store_n(&g_cap_lifecycle_gate, 0U, __ATOMIC_RELEASE);
}

im_af_cap_session_t *im_af_cap_session_get(void)
{
    return g_cap_session;
}

static bool im_af_cap_output_mask_valid(uint32_t mask)
{
    return mask != 0u && (mask & ~IM_AF_CAP_OUTPUT_VALID_MASK) == 0u;
}

static uint32_t im_af_cap_frames_to_ms(uint32_t frames, uint32_t sample_rate_hz)
{
    uint64_t time_ms;

    if (sample_rate_hz == 0u) {
        return 0u;
    }
    time_ms = ((uint64_t)frames * 1000u + sample_rate_hz - 1u) / sample_rate_hz;
    return time_ms > UINT32_MAX ? UINT32_MAX : (uint32_t)time_ms;
}

static int im_af_cap_processing_start(im_af_cap_session_t *cap)
{
    int ret;

    if (!cap->cfg.audio_3a.enabled) {
        return IM_AF_OK;
    }
    if (cap->audio_3a_initialized || cap->audio_3a_context != NULL) {
        return IM_AF_ERR_BAD_STATE;
    }
    ret = cap->audio_3a_ops->init(&cap->cfg.format,
                                  &cap->cfg.audio_3a,
                                  &cap->audio_3a_context);
    if (ret != IM_AF_OK) {
        IM_LOGE("im_af cap: 3a processing init failed, ret=%d", ret);
        /* An implementation may allocate resources before reporting failure. */
        if (cap->audio_3a_context != NULL) {
            cap->audio_3a_ops->deinit(cap->audio_3a_context);
            cap->audio_3a_context = NULL;
        }
        cap->audio_3a_initialized = false;
        return ret;
    }
    cap->audio_3a_initialized = true;
    return IM_AF_OK;
}

static void im_af_cap_processing_stop(im_af_cap_session_t *cap)
{
    if (cap == NULL) {
        return;
    }
    /* Failed init may also leave a partial context for the caller to release. */
    if (cap->audio_3a_initialized || cap->audio_3a_context != NULL) {
        cap->audio_3a_ops->deinit(cap->audio_3a_context);
    }
    cap->audio_3a_context = NULL;
    cap->audio_3a_initialized = false;
}

int im_af_cap_cfg_default(im_af_cap_cfg_t *cfg)
{
    if (cfg == NULL) {
        return IM_AF_ERR_INVALID_PARAM;
    }
    memset(cfg, 0, sizeof(*cfg));
    cfg->format.sample_rate_hz = 16000u;
    cfg->format.channels = 1u;
    cfg->format.bits_per_sample = 16u;
    cfg->format.sample_format = IM_AF_SAMPLE_S16LE;
    cfg->loop_enabled = false;
    cfg->frames_per_period = 320u;
    cfg->periods_per_buffer = 20u;
    cfg->cap_output_mask = 0u;
    cfg->audio_3a.enabled = false;
    cfg->audio_3a.loop_cap_diff_ms = 20;
    cfg->audio_3a.sync_tolerance_us = 2000u;
    return IM_AF_OK;
}

int im_af_cap_get_state(im_af_stream_state_t *state)
{
    const im_af_cap_session_t *cap = im_af_cap_session_get();
    if (cap == NULL || state == NULL) {
        return IM_AF_ERR_INVALID_PARAM;
    }
    *state = cap->stream_state;
    return IM_AF_OK;
}

int im_af_cap_subscribe(im_af_cap_frame_cb callback, void *user_data)
{
    im_af_cap_session_t *cap = im_af_cap_session_get();
    uint32_t i;
    im_af_cap_subscriber_t *free_subscriber = NULL;

    if (cap == NULL || callback == NULL) {
        return IM_AF_ERR_INVALID_PARAM;
    }
    os_mutex_lock(&cap->lock);
    for (i = 0u; i < IM_AF_CAP_MAX_SUBSCRIBERS; ++i) {
        im_af_cap_subscriber_t *subscriber = &cap->subscribers[i];

        if (subscriber->callback == callback &&
            subscriber->user_data == user_data) {
            os_mutex_unlock(&cap->lock);
            return IM_AF_ERR_BUSY;
        }
        if (!subscriber->used && subscriber->callback == NULL &&
            free_subscriber == NULL) {
            free_subscriber = subscriber;
        }
    }
    if (free_subscriber == NULL) {
        IM_LOGE("im_af cap: no free subscriber slot (max=%u)",
                IM_AF_CAP_MAX_SUBSCRIBERS);
        os_mutex_unlock(&cap->lock);
        return IM_AF_ERR_NO_RESOURCE;
    }
    free_subscriber->callback = callback;
    free_subscriber->user_data = user_data;
    free_subscriber->used = true;
    os_mutex_unlock(&cap->lock);
    return IM_AF_OK;
}

int im_af_cap_unsubscribe(im_af_cap_frame_cb callback, void *user_data)
{
    im_af_cap_session_t *cap = im_af_cap_session_get();
    im_af_cap_subscriber_t *subscriber = NULL;
    uint32_t i;

    if (cap == NULL) {
        return IM_AF_ERR_INVALID_PARAM;
    }
    os_mutex_lock(&cap->lock);
    for (i = 0u; i < IM_AF_CAP_MAX_SUBSCRIBERS; ++i) {
        if (cap->subscribers[i].used &&
            cap->subscribers[i].callback == callback &&
            cap->subscribers[i].user_data == user_data) {
            subscriber = &cap->subscribers[i];
            break;
        }
    }
    if (subscriber == NULL) {
        os_mutex_unlock(&cap->lock);
        return IM_AF_ERR_NOT_FOUND;
    }

    subscriber->used = false;
    subscriber->callback = NULL;
    subscriber->user_data = NULL;
    os_mutex_unlock(&cap->lock);
    return IM_AF_OK;
}

static int im_af_cap_start_impl(void)
{
    im_af_cap_session_t *cap = im_af_cap_session_get();
    int ret;
    if (cap == NULL) {
        return IM_AF_ERR_INVALID_PARAM;
    }
    os_mutex_lock(&cap->lock);
    if (cap->stream_state == IM_AF_STREAM_RUNNING) {
        os_mutex_unlock(&cap->lock);
        return IM_AF_OK;
    }
    if (cap->stream_state != IM_AF_STREAM_INITED) {
        os_mutex_unlock(&cap->lock);
        return IM_AF_ERR_BAD_STATE;
    }
    ret = im_af_cap_processing_start(cap);
    if (ret != IM_AF_OK) {
        cap->stream_state = IM_AF_STREAM_ERROR;
        os_mutex_unlock(&cap->lock);
        return ret;
    }

    ret = im_af_cap_backend_start(cap->backend);
    if (ret != IM_AF_OK) {
        im_af_cap_processing_stop(cap);
        cap->stream_state = IM_AF_STREAM_ERROR;
        os_mutex_unlock(&cap->lock);
        return ret;
    }
    cap->hw_volume_enabled =
        im_af_cap_backend_hw_volume_enabled(cap->backend);
    cap->hw_mute_enabled =
        im_af_cap_backend_hw_mute_enabled(cap->backend);
    cap->hdr_applied_level_valid = false;

    cap->stream_generation++;
    ret = im_af_cap_proc_start(cap);
    if (ret != IM_AF_OK) {
        im_af_cap_backend_stop(cap->backend);
        im_af_cap_processing_stop(cap);
        cap->stream_state = IM_AF_STREAM_ERROR;
        os_mutex_unlock(&cap->lock);
        return ret;
    }

    os_mutex_unlock(&cap->lock);
    return IM_AF_OK;
}

static int im_af_cap_stop_impl(void)
{
    im_af_cap_session_t *cap = im_af_cap_session_get();
    int ret;

    if (cap == NULL) {
        return IM_AF_ERR_INVALID_PARAM;
    }
    ret = im_af_cap_proc_stop(cap);
    if (ret != IM_AF_OK) {
        os_mutex_lock(&cap->lock);
        cap->stream_state = IM_AF_STREAM_ERROR;
        os_mutex_unlock(&cap->lock);
        return ret;
    }
    /* Retry a worker's failed stop before releasing its backend. */
    ret = cap->backend != NULL ? im_af_cap_backend_stop(cap->backend) : IM_AF_OK;
    im_af_cap_processing_stop(cap);

    os_mutex_lock(&cap->lock);
    cap->hw_volume_enabled = false;
    cap->hw_mute_enabled = false;
    cap->hdr_applied_level_valid = false;
    if (ret != IM_AF_OK) {
        cap->stream_state = IM_AF_STREAM_ERROR;
    } else if (cap->stream_state != IM_AF_STREAM_ERROR) {
        cap->stream_state = IM_AF_STREAM_INITED;
    }
    os_mutex_unlock(&cap->lock);

    return ret;
}

static int im_af_cap_init_impl(const im_af_cap_cfg_t *cfg)
{
    im_af_cap_session_t *cap;
    uint32_t buffer_frames;
    uint32_t buffer_time_ms;
    uint32_t period_time_ms;
    int ret = IM_AF_ERR_INVALID_PARAM;
    if (im_af_cap_session_get() != NULL) {
        return IM_AF_ERR_BUSY;
    }
    cap = (im_af_cap_session_t *)calloc(1u, sizeof(*cap));
    if (cap == NULL) {
        IM_LOGE("im_af cap: out of memory");
        return IM_AF_ERR_NO_RESOURCE;
    }
    if (cfg == NULL) {
        im_af_cap_cfg_default(&cap->cfg);
    } else {
        cap->cfg = *cfg;
    }
    if (cap->cfg.cap_output_mask == 0u) {
        cap->cfg.cap_output_mask = cap->cfg.audio_3a.enabled ?
                                      IM_AF_CAP_OUTPUT_PROCESSED :
                                      IM_AF_CAP_OUTPUT_CAP;
    }
    if (cap->cfg.periods_per_buffer == 0u) {
        cap->cfg.periods_per_buffer = 4u;
    }
    cfg = &cap->cfg;
    if (!im_af_pcm_format_valid(&cfg->format) || cfg->frames_per_period == 0u ||
        cfg->periods_per_buffer == 0u ||
        cfg->frames_per_period > UINT32_MAX / cfg->periods_per_buffer ||
        !im_af_cap_output_mask_valid(cfg->cap_output_mask)) {
        goto out_free;
    }
    if ((cfg->cap_output_mask
        & (IM_AF_CAP_OUTPUT_LOOP | IM_AF_CAP_OUTPUT_PROCESSED |
           IM_AF_CAP_OUTPUT_PROCESSED_FOR_VI)) != 0u
        && !cfg->loop_enabled) {
        goto out_free;
    }
    if ((cfg->cap_output_mask & (IM_AF_CAP_OUTPUT_PROCESSED |
                                 IM_AF_CAP_OUTPUT_PROCESSED_FOR_VI)) != 0u &&
        !cfg->audio_3a.enabled) {
        goto out_free;
    }
    if (cfg->audio_3a.enabled &&
        (!cfg->loop_enabled || cfg->audio_3a.sync_tolerance_us == 0u ||
         cfg->audio_3a.loop_cap_diff_ms < -1000 ||
         cfg->audio_3a.loop_cap_diff_ms > 1000)) {
        goto out_free;
    }
    cap->stream_state = IM_AF_STREAM_INITED;
    cap->stream_generation = 1u;
    cap->volume = 100u;
    if (cfg->audio_3a.enabled) {
        const im_af_cap_3a_ops_t *ops;

        ret = im_af_cap_3a_get_ops(&cap->audio_3a_ops);
        ops = cap->audio_3a_ops;
        if (ret == IM_AF_OK &&
            (ops == NULL || ops->init == NULL || ops->process == NULL ||
             ops->reset == NULL || ops->deinit == NULL)) {
            ret = IM_AF_ERR_INVALID_PARAM;
        }
        if (ret != IM_AF_OK) {
            goto out_free;
        }
    }
    buffer_frames = cfg->frames_per_period * cfg->periods_per_buffer;
    period_time_ms = im_af_cap_frames_to_ms(cfg->frames_per_period,
                                            cfg->format.sample_rate_hz);
    buffer_time_ms = im_af_cap_frames_to_ms(buffer_frames, cfg->format.sample_rate_hz);
    os_mutex_init(&cap->lock);
    ret = im_af_device_init();
    if (ret != IM_AF_OK) {
        goto out_free;
    }
    ret = im_af_cap_backend_open(&cfg->format,
                                 cfg->frames_per_period,
                                 buffer_time_ms,
                                 period_time_ms,
                                 cfg->loop_enabled,
                                 &cap->backend);
    if (ret != IM_AF_OK) {
        im_af_device_deinit();
        goto out_free;
    }
    im_af_cap_proc_init(cap);
    g_cap_session = cap;
    return IM_AF_OK;

out_free:
    IM_LOGE("im_af cap: init failed, ret=%d", ret);
    os_mutex_uninit(&cap->lock);
    free(cap);
    return ret;
}

static int im_af_cap_deinit_impl(void)
{
    im_af_cap_session_t *cap = im_af_cap_session_get();
    int ret;

    if (cap == NULL) {
        return IM_AF_OK;
    }
    ret = im_af_cap_stop_impl();
    if (ret != IM_AF_OK) {
        return ret;
    }
    ret = im_af_cap_backend_close(cap->backend);
    if (ret == IM_AF_OK) {
        cap->backend = NULL;
        ret = im_af_cap_proc_deinit(cap);
    }
    if (ret == IM_AF_OK) {
        ret = im_af_device_deinit();
    }
    if (ret != IM_AF_OK) {
        os_mutex_lock(&cap->lock);
        cap->stream_state = IM_AF_STREAM_ERROR;
        os_mutex_unlock(&cap->lock);
        return ret;
    }
    /* The worker has joined and all stream handles are released. */
    os_mutex_uninit(&cap->lock);
    g_cap_session = NULL;
    free(cap);
    return IM_AF_OK;
}

int im_af_cap_init(const im_af_cap_cfg_t *cfg)
{
    int ret = IM_AF_OK;

    im_af_cap_lifecycle_lock();
    if (g_cap_deinit_pending) {
        ret = IM_AF_ERR_BUSY;
    } else if (g_cap_refs == 0U) {
        ret = im_af_cap_init_impl(cfg);
    }
    if (ret == IM_AF_OK) {
        ++g_cap_refs;
    }
    im_af_cap_lifecycle_unlock();
    return ret;
}

int im_af_cap_deinit(void)
{
    int ret = IM_AF_OK;

    im_af_cap_lifecycle_lock();
    if (g_cap_refs > 1U) {
        --g_cap_refs;
    } else if (g_cap_refs == 1U) {
        /* The final owner can deinit without stopping the stream first. */
        g_cap_deinit_pending = true;
        ret = im_af_cap_deinit_impl();
        if (ret == IM_AF_OK) {
            g_cap_refs = 0U;
            g_cap_start_refs = 0U;
            g_cap_deinit_pending = false;
        }
    }
    im_af_cap_lifecycle_unlock();
    return ret;
}

int im_af_cap_start(void)
{
    int ret = IM_AF_OK;

    im_af_cap_lifecycle_lock();
    if (g_cap_deinit_pending) {
        ret = IM_AF_ERR_BUSY;
    } else if (g_cap_start_refs == 0U) {
        ret = im_af_cap_start_impl();
    }
    if (ret == IM_AF_OK) {
        ++g_cap_start_refs;
    }
    im_af_cap_lifecycle_unlock();
    return ret;
}

int im_af_cap_stop(void)
{
    int ret = IM_AF_OK;

    im_af_cap_lifecycle_lock();
    if (g_cap_start_refs > 1U) {
        --g_cap_start_refs;
    } else {
        /* With no start references this can still clean up a failed start. */
        ret = im_af_cap_stop_impl();
        if (ret == IM_AF_OK) {
            g_cap_start_refs = 0U;
        }
    }
    im_af_cap_lifecycle_unlock();
    return ret;
}
