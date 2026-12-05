#include <os.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../core/im_af_cap_common.h"
#include "im_af_cap.h"
#include "im_af_volume.h"
#include "im_log.h"

#define IM_AF_CAP_PROC_NOT_READY_RECOV_FRAMES 64u
#define IM_AF_CAP_PROC_MAX_RECOVERIES 3u
#define IM_AF_CAP_PROC_RECOV_SYNC_STALL 6u
#define IM_AF_CAP_PROC_RECOV_3A 7u

typedef struct {
    uint8_t *cap;
    uint8_t *loop;
    uint8_t *processed;
    uint8_t *processed_for_vi;
} im_af_cap_proc_buffers_t;

static void im_af_cap_make_frame(im_af_frame_t *frame, void *data,
                                 int frames, uint32_t frame_bytes,
                                 const im_af_frame_info_t *info)
{
    frame->data = data;
    frame->bytes = frames > 0 ? (uint32_t)frames * frame_bytes : 0u;
    frame->info = *info;
}

static void im_af_cap_proc_deliver(im_af_cap_session_t *cap,
                                   im_af_cap_output_t source,
                                   const im_af_frame_t *frame)
{
    uint32_t i;

    for (i = 0u; i < IM_AF_CAP_MAX_SUBSCRIBERS; ++i) {
        im_af_cap_frame_cb callback;
        void *user_data;
        im_af_cap_subscriber_t *subscriber = &cap->subscribers[i];

        os_mutex_lock(&cap->lock);
        if (!subscriber->used || subscriber->callback == NULL) {
            os_mutex_unlock(&cap->lock);
            continue;
        }
        callback = subscriber->callback;
        user_data = subscriber->user_data;
        os_mutex_unlock(&cap->lock);

        callback(source, frame, user_data);
    }
}

static void im_af_cap_proc_dispatch(im_af_cap_session_t *cap,
                                    const im_af_frame_t *cap_frame,
                                    const im_af_frame_t *loop_frame,
                                    const im_af_frame_t *processed_frame,
                                    const im_af_frame_t *processed_for_vi_frame)
{
    uint32_t mask = cap->cfg.cap_output_mask;

    if (cap_frame != NULL && (mask & IM_AF_CAP_OUTPUT_CAP) != 0u) {
        im_af_cap_proc_deliver(cap, IM_AF_CAP_OUTPUT_CAP, cap_frame);
    }
    if (loop_frame != NULL && (mask & IM_AF_CAP_OUTPUT_LOOP) != 0u) {
        im_af_cap_proc_deliver(cap, IM_AF_CAP_OUTPUT_LOOP, loop_frame);
    }
    if (processed_frame != NULL && (mask & IM_AF_CAP_OUTPUT_PROCESSED) != 0u) {
        im_af_cap_proc_deliver(cap, IM_AF_CAP_OUTPUT_PROCESSED, processed_frame);
    }
    if (processed_for_vi_frame != NULL &&
        (mask & IM_AF_CAP_OUTPUT_PROCESSED_FOR_VI) != 0u) {
        im_af_cap_proc_deliver(cap, IM_AF_CAP_OUTPUT_PROCESSED_FOR_VI,
                               processed_for_vi_frame);
    }
}

static void im_af_cap_proc_set_error(im_af_cap_session_t *cap,
                                     const char *operation, int error)
{
    IM_LOGE("im_af cap: %s failed, ret=%d", operation, error);
    os_mutex_lock(&cap->lock);
    cap->stream_state = IM_AF_STREAM_ERROR;
    os_mutex_unlock(&cap->lock);
}

/* The caller frees all buffers, including after a partial allocation. */
static int im_af_cap_proc_buffers_init(const im_af_cap_cfg_t *cfg,
                                       im_af_cap_proc_buffers_t *buffers)
{
    uint32_t frame_bytes = im_af_frame_bytes(&cfg->format);
    uint32_t buffer_bytes;

    if (frame_bytes == 0u || cfg->frames_per_period == 0u) {
        return IM_AF_ERR_INVALID_PARAM;
    }
    if (cfg->frames_per_period > UINT32_MAX / frame_bytes) {
        IM_LOGE("im_af cap: buffer size overflow frames=%lu frame_bytes=%lu",
                (unsigned long)cfg->frames_per_period,
                (unsigned long)frame_bytes);
        return IM_AF_ERR_OVERFLOW;
    }
    buffer_bytes = frame_bytes * cfg->frames_per_period;
    buffers->cap = malloc(buffer_bytes);
    if (buffers->cap == NULL) {
        return IM_AF_ERR_NO_RESOURCE;
    }
    if (cfg->loop_enabled) {
        buffers->loop = malloc(buffer_bytes);
        if (buffers->loop == NULL) {
            return IM_AF_ERR_NO_RESOURCE;
        }
    }
    if (cfg->audio_3a.enabled) {
        /* Keep one internal output for the legacy 3A-only configuration. */
        buffers->processed = malloc(buffer_bytes);
        if (buffers->processed == NULL) {
            return IM_AF_ERR_NO_RESOURCE;
        }
        if ((cfg->cap_output_mask & IM_AF_CAP_OUTPUT_PROCESSED_FOR_VI) != 0u) {
            buffers->processed_for_vi = malloc(buffer_bytes);
            if (buffers->processed_for_vi == NULL) {
                return IM_AF_ERR_NO_RESOURCE;
            }
        }
    }
    return IM_AF_OK;
}

static void im_af_cap_proc_buffers_deinit(im_af_cap_proc_buffers_t *buffers)
{
    free(buffers->cap);
    free(buffers->loop);
    free(buffers->processed);
    free(buffers->processed_for_vi);
}

/* Frame data points at caller-owned buffers. NULL loop_frame skips loop input. */
static int im_af_cap_proc_read(im_af_cap_session_t *cap,
                               im_af_frame_t *cap_frame,
                               im_af_frame_t *loop_frame)
{
    im_af_frame_info_t cap_info;
    im_af_frame_info_t loop_info;
    uint32_t frames = cap->cfg.frames_per_period;
    uint32_t frame_bytes = im_af_frame_bytes(&cap->cfg.format);
    int ret;

    ret = im_af_cap_backend_read_cap(cap->backend, cap_frame->data,
                                     frames, &cap_info, 100u);
    if (ret == 0 || ret == IM_AF_ERR_TIMEOUT || ret == IM_AF_ERR_NOT_READY) {
        return IM_AF_ERR_NOT_READY;
    }
    if (ret < 0) {
        im_af_cap_proc_set_error(cap, "cap read", ret);
        return ret;
    }
    im_af_cap_make_frame(cap_frame, cap_frame->data, ret, frame_bytes, &cap_info);
    if (loop_frame == NULL) {
        return IM_AF_OK;
    }
    ret = im_af_cap_backend_read_loop(cap->backend, loop_frame->data,
                                      frames, &loop_info, 100u);
    if (ret == 0 || ret == IM_AF_ERR_TIMEOUT || ret == IM_AF_ERR_NOT_READY) {
        return IM_AF_ERR_NOT_READY;
    }
    if (ret < 0) {
        im_af_cap_proc_set_error(cap, "loop read", ret);
        return ret;
    }
    im_af_cap_make_frame(loop_frame, loop_frame->data, ret, frame_bytes, &loop_info);
    return IM_AF_OK;
}

static int im_af_cap_proc_3a(im_af_cap_session_t *cap,
                             im_af_frame_t *cap_frame,
                             im_af_frame_t *loop_frame,
                             im_af_frame_t *processed_frame,
                             im_af_frame_t *processed_for_vi_frame)
{
    return cap->audio_3a_ops->process(cap->audio_3a_context,
                                      cap_frame, loop_frame, processed_frame,
                                      processed_for_vi_frame);
}

static void im_af_cap_proc_apply_hdr_gain(im_af_cap_session_t *cap)
{
    int level;
    int ret;

    if (cap == NULL || cap->audio_3a_ops == NULL ||
        cap->audio_3a_ops->get_hdr_level == NULL ||
        cap->audio_3a_ops->set_hdr_applied_level == NULL) {
        return;
    }
    ret = cap->audio_3a_ops->get_hdr_level(cap->audio_3a_context, &level);
    if (ret != IM_AF_OK || level < 0 || level > (int)IM_AF_ALCL_GAIN_MAX) {
        return;
    }
    if (cap->hdr_applied_level_valid && cap->hdr_applied_level == level) {
        return;
    }
    ret = im_af_cap_backend_set_alcl_gain(cap->backend, (uint32_t)level);
    if (ret != IM_AF_OK) {
        return;
    }
    if (cap->audio_3a_ops->set_hdr_applied_level(cap->audio_3a_context, level) ==
        IM_AF_OK) {
        cap->hdr_applied_level = level;
        cap->hdr_applied_level_valid = true;
    }
}

static bool im_af_cap_proc_recover_3a(im_af_cap_session_t *cap,
                                      uint32_t reason,
                                      uint32_t *recovery_count)
{
    if (cap == NULL || recovery_count == NULL ||
        cap->audio_3a_ops == NULL || cap->audio_3a_ops->reset == NULL) {
        return false;
    }
    if (*recovery_count >= IM_AF_CAP_PROC_MAX_RECOVERIES) {
        return false;
    }
    (*recovery_count)++;
    cap->audio_3a_ops->reset(cap->audio_3a_context, reason);
    return true;
}

static void im_af_cap_proc_worker(void *data)
{
    im_af_cap_session_t *cap = (im_af_cap_session_t *)data;
    im_af_cap_proc_buffers_t buffers = {0};
    bool need_loop;
    bool use_audio_3a;
    uint32_t three_a_not_ready_frames = 0u;
    uint32_t three_a_recoveries = 0u;
    int ret;

    if (cap == NULL) {
        os_thread_delete(NULL);
        return;
    }
    need_loop = cap->cfg.loop_enabled;
    use_audio_3a = cap->cfg.audio_3a.enabled;
    ret = im_af_cap_proc_buffers_init(&cap->cfg, &buffers);
    if (ret != IM_AF_OK) {
        im_af_cap_proc_set_error(cap, "buffer allocation", ret);
        goto out;
    }
    while (1) {
        im_af_frame_t cap_frame = {.data = buffers.cap};
        im_af_frame_t loop_frame = {.data = buffers.loop};
        im_af_frame_t processed_frame = {.data = buffers.processed};
        im_af_frame_t processed_for_vi_frame = {
            .data = buffers.processed_for_vi};

        os_mutex_lock(&cap->lock);
        if (cap->stop_requested) {
            os_mutex_unlock(&cap->lock);
            break;
        }
        os_mutex_unlock(&cap->lock);
        ret = im_af_cap_proc_read(cap, &cap_frame,
                                  need_loop ? &loop_frame : NULL);
        if (ret == IM_AF_ERR_NOT_READY) {
            continue;
        }
        if (ret != IM_AF_OK) {
            break;
        }
        os_mutex_lock(&cap->lock);
        uint32_t volume = cap->volume;
        bool hw_volume_enabled = cap->hw_volume_enabled;
        bool hw_mute_enabled = cap->hw_mute_enabled;
        bool muted = cap->muted;
        os_mutex_unlock(&cap->lock);
        if (!hw_volume_enabled || (muted && !hw_mute_enabled)) {
            im_af_volume_apply(&cap->cfg.format, cap_frame.data, cap_frame.bytes,
                               hw_volume_enabled ? 100u : volume,
                               muted && !hw_mute_enabled);
        }
        if (use_audio_3a) {
            ret = im_af_cap_proc_3a(
                cap, &cap_frame, &loop_frame,
                ((cap->cfg.cap_output_mask & IM_AF_CAP_OUTPUT_PROCESSED) != 0u ||
                 (cap->cfg.cap_output_mask & IM_AF_CAP_OUTPUT_PROCESSED_FOR_VI) == 0u) ?
                    &processed_frame : NULL,
                (cap->cfg.cap_output_mask & IM_AF_CAP_OUTPUT_PROCESSED_FOR_VI) != 0u ?
                    &processed_for_vi_frame : NULL);
            if (ret == IM_AF_ERR_NOT_READY) {
                if (++three_a_not_ready_frames >=
                    IM_AF_CAP_PROC_NOT_READY_RECOV_FRAMES) {
                    if (!im_af_cap_proc_recover_3a(cap, IM_AF_CAP_PROC_RECOV_SYNC_STALL,
                                                   &three_a_recoveries)) {
                        im_af_cap_proc_set_error(cap, "3A sync recovery", ret);
                        break;
                    }
                    three_a_not_ready_frames = 0u;
                }
                continue;
            }
            if (ret != IM_AF_OK) {
                if (!im_af_cap_proc_recover_3a(cap, IM_AF_CAP_PROC_RECOV_3A,
                                               &three_a_recoveries)) {
                    im_af_cap_proc_set_error(cap, "3A process", ret);
                    break;
                }
                three_a_not_ready_frames = 0u;
                continue;
            }
            three_a_not_ready_frames = 0u;
            three_a_recoveries = 0u;
            im_af_cap_proc_apply_hdr_gain(cap);
        }
        im_af_cap_proc_dispatch(cap, &cap_frame,
                                need_loop ? &loop_frame : NULL,
                                use_audio_3a &&
                                (cap->cfg.cap_output_mask &
                                 IM_AF_CAP_OUTPUT_PROCESSED) != 0u ?
                                    &processed_frame : NULL,
                                use_audio_3a &&
                                (cap->cfg.cap_output_mask &
                                 IM_AF_CAP_OUTPUT_PROCESSED_FOR_VI) != 0u ?
                                    &processed_for_vi_frame : NULL);
    }
out:
    im_af_cap_proc_buffers_deinit(&buffers);
    ret = im_af_cap_backend_stop(cap->backend);
    if (ret != IM_AF_OK) {
        im_af_cap_proc_set_error(cap, "backend stop", ret);
    }
    os_mutex_lock(&cap->lock);
    cap->worker_exited = true;
    if (cap->stream_state != IM_AF_STREAM_ERROR) {
        cap->stream_state = IM_AF_STREAM_INITED;
    }
    os_mutex_unlock(&cap->lock);
    os_thread_delete(NULL);
}

int im_af_cap_proc_start(im_af_cap_session_t *cap)
{
    if (cap == NULL) {
        return IM_AF_ERR_INVALID_PARAM;
    }
    cap->stop_requested = false;
    cap->worker_exited = false;
    cap->stream_state = IM_AF_STREAM_RUNNING;
    cap->work_thread = os_thread_create("im_af_cap", 8192u, im_af_cap_proc_worker, cap);
    if (cap->work_thread == NULL) {
        IM_LOGE("im_af cap: worker create failed");
        cap->worker_exited = true;
        cap->stream_state = IM_AF_STREAM_ERROR;
        return IM_AF_ERR_NO_RESOURCE;
    }
    return IM_AF_OK;
}

int im_af_cap_proc_stop(im_af_cap_session_t *cap)
{
    thread_ptr_t work_thread;

    if (cap == NULL) {
        return IM_AF_ERR_INVALID_PARAM;
    }

    os_mutex_lock(&cap->lock);
    cap->stop_requested = true;
    work_thread = cap->work_thread;
    os_mutex_unlock(&cap->lock);

    if (work_thread == NULL) {
        return IM_AF_OK;
    }
    /* An exited task still owns its join object until joined. */
    if (os_thread_join(work_thread, NULL) != 0) {
        IM_LOGE("im_af cap: worker join failed");
        return IM_AF_ERR_IO;
    }

    os_mutex_lock(&cap->lock);
    cap->work_thread = NULL;
    cap->worker_exited = true;
    os_mutex_unlock(&cap->lock);

    return IM_AF_OK;
}

int im_af_cap_proc_init(im_af_cap_session_t *cap)
{
    if (cap == NULL) {
        return IM_AF_ERR_INVALID_PARAM;
    }
    cap->worker_exited = true;
    return IM_AF_OK;
}

int im_af_cap_proc_deinit(im_af_cap_session_t *cap)
{
    (void)cap;
    return IM_AF_OK;
}
