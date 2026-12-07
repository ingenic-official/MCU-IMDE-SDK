#include <stdlib.h>
#include <string.h>
#include "im_af_player_common.h"
#include "im_af_volume.h"
#include "im_log.h"

#define IM_AF_PLAYER_WRITE_RETRY_COUNT 3u
/* Reopen the output backend at most this many times in a row after an IO
 * error (typically an XRUN); a stream that keeps failing is reported. */
#define IM_AF_PLAYER_IO_RECOVERY_LIMIT 3u

void im_af_player_notify(im_af_player_task_t *task, im_af_player_event_t event)
{
    if (task != NULL && task->task_cfg.event_cb != NULL) {
        task->task_cfg.event_cb(task->handle, event, task->task_cfg.user_data);
    }
}

static uint32_t im_af_player_task_period_bytes(const im_af_player_context_t *context,
                                               const im_af_player_task_t *task)
{
    uint32_t period_bytes;

    period_bytes = task->backend != NULL ?
                   im_af_player_backend_period_bytes(task->backend) :
                   im_af_frame_bytes(&context->output_format) *
                   (context->output_format.sample_rate_hz / 100u);
    return period_bytes != 0u ? period_bytes : 320u;
}

static uint32_t im_af_player_task_input_capacity(const im_af_player_context_t *context,
                                                 const im_af_player_task_t *task,
                                                 uint32_t period_bytes)
{
    uint32_t capacity = period_bytes;

    if (task->fmt_conv_initialized && context->fmt_conv_ops != NULL &&
        context->fmt_conv_ops->get_input_capacity != NULL) {
        capacity = context->fmt_conv_ops->get_input_capacity(task->fmt_conv,
                                                             period_bytes);
    }
    return capacity != 0u ? capacity : period_bytes;
}

static void im_af_player_task_update_state(im_af_player_context_t *context,
                                           im_af_player_task_t *task,
                                           bool *stop, bool *decoder_error,
                                           bool *source_done)
{
    im_af_player_stream_source_t *source;
    bool eos;

    os_mutex_lock(&context->lock);
    *stop = task->stop_requested;
    eos = task->eos_requested;
    *decoder_error = task->decoder_error;
    source = task->decoder != NULL ? task->pcm_source : task->input_source;
    *source_done = source != NULL ? im_af_player_stream_source_drained(source) : eos;
    if (*stop) {
        task->state = IM_AF_PLAYER_STOPPED;
    } else if (source != NULL && task->state == IM_AF_PLAYER_BUFFERING &&
               im_af_player_stream_source_ready(source)) {
        task->state = IM_AF_PLAYER_READY;
    }
    os_mutex_unlock(&context->lock);
}

static int im_af_player_task_read_source(im_af_player_task_t *task, void *input_buffer,
                                         uint32_t input_capacity, void *output_buffer,
                                         uint32_t output_capacity, uint32_t *bytes)
{
    if (task->is_file && task->decoder == NULL) {
        return im_af_player_file_source_read(task->file_source, input_buffer,
                                             input_capacity, bytes);
    }
    if (task->decoder == NULL && task->input_source != NULL) {
        return im_af_player_stream_source_read_pcm(task->input_source,
                                                   input_buffer, input_capacity,
                                                   bytes);
    }
    if (task->is_file) {
        return im_af_player_stream_source_read(task->pcm_source, output_buffer,
                                               output_capacity, bytes);
    }
    return im_af_player_stream_source_read_pcm(task->pcm_source, output_buffer,
                                               output_capacity, bytes);
}

static int im_af_player_task_ensure_backend(im_af_player_context_t *context,
                                            im_af_player_task_t *task)
{
    uint32_t output_volume;
    bool output_muted;
    uint32_t hardware_volume;
    int volume_ret;
    int mute_ret;
    int ret;

    if (task->backend == NULL) {
        if (context->mix_ops != NULL && context->mix_ops->suspend_shared != NULL) {
            context->mix_ops->suspend_shared(context->mix_context);
        }
        ret = im_af_player_backend_open(&context->output_format, context->cfg.use_aic_path,
                                        context->cfg.output_buffer_time_ms,
                                        context->cfg.output_period_time_ms,
                                        &task->backend);
        if (ret != IM_AF_OK) {
            return ret;
        }
    }
    if (task->backend_started) {
        return IM_AF_OK;
    }
    ret = im_af_player_backend_start(task->backend);
    if (ret != IM_AF_OK) {
        return ret;
    }
    task->backend_started = true;
    os_mutex_lock(&context->lock);
    output_volume = context->output_volume;
    output_muted = context->output_muted;
    hardware_volume = output_volume > 100u ? 100u : output_volume;
    volume_ret = im_af_player_backend_set_volume(task->backend, hardware_volume);
    mute_ret = im_af_player_backend_set_mute(task->backend, output_muted);
    task->hw_volume_enabled = volume_ret == IM_AF_OK && output_volume <= 100u;
    task->hw_mute_enabled = mute_ret == IM_AF_OK;
    os_mutex_unlock(&context->lock);
    if ((volume_ret != IM_AF_OK && volume_ret != IM_AF_ERR_UNSUPPORTED) ||
        (mute_ret != IM_AF_OK && mute_ret != IM_AF_ERR_UNSUPPORTED)) {
        return volume_ret != IM_AF_OK && volume_ret != IM_AF_ERR_UNSUPPORTED ?
               volume_ret : mute_ret;
    }
    if (task->resume_pending) {
        task->resume_pending = false;
        im_af_player_notify(task, IM_AF_PLAYER_EVENT_RESUMED);
    }
    return IM_AF_OK;
}

static void im_af_player_task_release_backend(im_af_player_task_t *task)
{
    if (task == NULL || task->backend == NULL) {
        return;
    }

    if (im_af_player_backend_close(task->backend) != IM_AF_OK) {
        return;
    }
    task->backend = NULL;
    task->backend_started = false;
    task->hw_volume_enabled = false;
    task->hw_mute_enabled = false;
}

static void im_af_player_task_fail(im_af_player_context_t *context,
                                   im_af_player_task_t *task,
                                   const char *stage, int error)
{
    if (task->backend != NULL) {
        im_af_player_backend_stop(task->backend, IM_AF_STOP_MODE_DROP);
    }
    im_af_player_task_release_backend(task);
    os_mutex_lock(&context->lock);
    task->state = IM_AF_PLAYER_ERROR;
    task->stop_requested = true;
    os_mutex_unlock(&context->lock);
    im_af_player_scheduler_finish(task);
    IM_LOGE("im_af player: task '%s' failed stage=%s error=%d",
            task->name, stage, error);
    im_af_player_notify(task, IM_AF_PLAYER_EVENT_ERROR);
}

static void im_af_player_task_handle_stop(im_af_player_task_t *task)
{
    if (task->backend != NULL) {
        im_af_player_backend_stop(task->backend, IM_AF_STOP_MODE_DROP);
    }
    im_af_player_task_release_backend(task);
    im_af_player_scheduler_finish(task);
    im_af_player_notify(task, IM_AF_PLAYER_EVENT_STOPPED);
}

static bool im_af_player_task_handle_interrupt(im_af_player_context_t *context,
                                               im_af_player_task_t *task)
{
    bool paused;
    int ret;

    paused = task->pause_requested;
    ret = task->backend != NULL ?
          im_af_player_backend_stop(task->backend, IM_AF_STOP_MODE_DROP) :
          IM_AF_OK;

    im_af_player_task_release_backend(task);
    im_af_player_scheduler_interrupt(task, ret == IM_AF_OK);
    if (ret != IM_AF_OK) {
        im_af_player_task_fail(context, task, "interrupt", ret);
        return false;
    }
    im_af_player_notify(task, paused ? IM_AF_PLAYER_EVENT_PAUSED : IM_AF_PLAYER_EVENT_INTERRUPTED);
    os_msleep(IM_AF_PLAYER_WORKER_PERIOD_MS);
    return true;
}

static void im_af_player_task_handle_eos(im_af_player_context_t *context,
                                         im_af_player_task_t *task,
                                         bool decoder_error)
{
    int ret;

    os_mutex_lock(&context->lock);
    task->state = IM_AF_PLAYER_DRAINING;
    os_mutex_unlock(&context->lock);
    if (task->backend != NULL) {
        ret = im_af_player_backend_drain(task->backend, 1000u);
        if (ret != IM_AF_OK) {
            im_af_player_task_fail(context, task, "drain", ret);
            return;
        }
    }

    im_af_player_task_release_backend(task);
    im_af_player_scheduler_finish(task);
    os_mutex_lock(&context->lock);
    task->state = decoder_error ? IM_AF_PLAYER_ERROR : IM_AF_PLAYER_COMPLETED;
    os_mutex_unlock(&context->lock);
    im_af_player_notify(task, decoder_error ? IM_AF_PLAYER_EVENT_ERROR :
                                              IM_AF_PLAYER_EVENT_COMPLETE);
}

static int im_af_player_task_process_output(im_af_player_context_t *context,
                                            im_af_player_task_t *task,
                                            const void *input_buffer,
                                            uint32_t input_bytes,
                                            void *output_buffer,
                                            uint32_t output_capacity,
                                            uint32_t *output_bytes)
{
    if (output_bytes == NULL) {
        return IM_AF_ERR_INVALID_PARAM;
    }
    *output_bytes = input_bytes;
    if (task->fmt_conv_initialized && context->fmt_conv_ops != NULL) {
        uint32_t consumed = 0u;
        uint32_t converted = 0u;
        int ret;

        if (context->fmt_conv_ops->process == NULL) {
            return IM_AF_ERR_BAD_STATE;
        }
        ret = context->fmt_conv_ops->process(task->fmt_conv, input_buffer,
                                             input_bytes, &consumed, output_buffer,
                                             output_capacity, &converted);
        if (ret != IM_AF_OK) {
            return ret;
        }
        if (consumed != input_bytes) {
            return IM_AF_ERR_IO;
        }
        *output_bytes = converted;
        return IM_AF_OK;
    }
    if (task->decoder == NULL && input_buffer != output_buffer) {
        memcpy(output_buffer, input_buffer, input_bytes);
    }
    return IM_AF_OK;
}

static int im_af_player_task_write(im_af_player_task_t *task,
                                   void *buffer,
                                   uint32_t bytes)
{
    im_af_player_context_t *context = im_af_player_context_get();
    uint32_t frame_bytes;
    uint32_t period_ms;

    if (task == NULL || task->backend == NULL || buffer == NULL) {
        return IM_AF_ERR_BAD_STATE;
    }
    frame_bytes = im_af_player_backend_frame_bytes(task->backend);
    if (frame_bytes == 0u) {
        return IM_AF_ERR_BAD_STATE;
    }
    /* Wait for a free period with margin over one DMA period, so a late
     * period event does not immediately surface as a write timeout. */
    period_ms = context != NULL ? context->cfg.output_period_time_ms : 0u;
    if (period_ms == 0u) {
        period_ms = IM_AF_PLAYER_OUTPUT_PERIOD_MS;
    }
    return im_af_player_backend_write(task->backend, buffer,
                                      bytes / frame_bytes,
                                      period_ms * IM_AF_PLAYER_WRITE_TIMEOUT_PERIODS);
}

static void im_af_player_task_apply_software_volume(im_af_player_task_t *task,
                                                    void *buffer, uint32_t bytes)
{
    im_af_player_context_t *context = im_af_player_context_get();
    uint32_t volume;
    uint32_t software_volume;
    bool muted;
    bool software_muted;
    bool hw_volume_enabled;
    bool hw_mute_enabled;

    if (task == NULL || buffer == NULL || context == NULL ||
        task->output_format.sample_format != IM_AF_SAMPLE_S16LE) {
        return;
    }
    os_mutex_lock(&context->lock);
    volume = context->output_volume;
    muted = context->output_muted;
    hw_volume_enabled = task->hw_volume_enabled;
    hw_mute_enabled = task->hw_mute_enabled;
    os_mutex_unlock(&context->lock);
    software_volume = hw_volume_enabled ? 100u : volume;
    software_muted = muted && !hw_mute_enabled;
    if (software_volume == 100u && !software_muted) {
        return;
    }
    im_af_volume_apply(&task->output_format, buffer, bytes,
                       software_volume, software_muted);
}

static int im_af_player_task_write_output(im_af_player_task_t *task,
                                          void *buffer,
                                          uint32_t bytes)
{
    uint32_t attempt;
    int ret = IM_AF_ERR_IO;

    im_af_player_task_apply_software_volume(task, buffer, bytes);
    for (attempt = 0u; attempt < IM_AF_PLAYER_WRITE_RETRY_COUNT; ++attempt) {
        ret = im_af_player_task_write(task, buffer, bytes);
        if (ret >= 0 || (ret != IM_AF_ERR_TIMEOUT &&
                         ret != IM_AF_ERR_NOT_READY)) {
            return ret;
        }
        os_msleep(20);
    }
    return ret;
}

void im_af_player_task_worker(void *data)
{
    im_af_player_task_t *task = (im_af_player_task_t *)data;
    im_af_player_context_t *context = im_af_player_context_get();
    uint32_t period_bytes;
    uint32_t input_capacity;
    uint32_t output_capacity;
    uint8_t *out_buffer;
    uint8_t *input_buffer;

    /* The creator holds this lock until the thread handle is published. */
    os_mutex_lock(&context->lock);
    if (os_thread_detach(NULL) != 0) {
        IM_LOGE("im_af player: worker detach failed");
    }
    os_mutex_unlock(&context->lock);

    if (task == NULL || context == NULL) {
        os_thread_delete(NULL);
        return;
    }
    period_bytes = im_af_player_task_period_bytes(context, task);
    input_capacity = im_af_player_task_input_capacity(context, task, period_bytes);
    output_capacity = period_bytes > (UINT32_MAX / 4u) ? period_bytes : (period_bytes * 4u);
    if (input_capacity == 0u) {
        input_capacity = period_bytes;
    }
    out_buffer = (uint8_t *)malloc(output_capacity);
    input_buffer = (uint8_t *)malloc(input_capacity);
    if (out_buffer == NULL || input_buffer == NULL) {
        IM_LOGE("im_af player: task '%s' buffer alloc failed out=%lu in=%lu",
                task->name, (unsigned long)output_capacity,
                (unsigned long)input_capacity);
        free(out_buffer);
        free(input_buffer);
        os_mutex_lock(&context->lock);
        task->state = IM_AF_PLAYER_ERROR;
        os_mutex_unlock(&context->lock);
        im_af_player_notify(task, IM_AF_PLAYER_EVENT_ERROR);
        im_af_player_worker_finish(task);
        os_thread_delete(NULL);
        return;
    }

    while (1) {
        uint32_t bytes = 0u;
        int ret;
        bool stop;
        bool decoder_error;
        bool source_done;
        im_af_player_scheduler_result_t schedule;

        im_af_player_task_update_state(context, task, &stop,
                                       &decoder_error, &source_done);

        if (stop) {
            im_af_player_task_handle_stop(task);
            break;
        }
        schedule = im_af_player_scheduler_prepare(task);
        if (schedule == IM_AF_PLAYER_SCHED_WAIT) {
            os_msleep(IM_AF_PLAYER_WORKER_PERIOD_MS);
            continue;
        }
        if (schedule == IM_AF_PLAYER_SCHED_INTERRUPT) {
            if (!im_af_player_task_handle_interrupt(context, task)) {
                break;
            }
            continue;
        }
        if (schedule == IM_AF_PLAYER_SCHED_ERROR) {
            IM_LOGE("im_af player: task '%s' scheduler error", task->name);
            break;
        }
        ret = im_af_player_task_ensure_backend(context, task);
        if (ret != IM_AF_OK) {
            im_af_player_task_fail(context, task, "backend", ret);
            break;
        }

        ret = im_af_player_task_read_source(task, input_buffer,
                                            input_capacity, out_buffer,
                                            period_bytes, &bytes);
        if (ret == IM_AF_ERR_UNDERFLOW) {
            IM_LOGE("im_af player: task '%s' input underflow", task->name);
            os_mutex_lock(&context->lock);
            task->stop_requested = true;
            task->state = IM_AF_PLAYER_STOPPED;
            /* Unblock any producer still waiting for input queue space. */
            im_af_player_stream_source_set_eos(task->input_source);
            os_mutex_unlock(&context->lock);
            im_af_player_task_handle_stop(task);
            break;
        }
        if (ret == IM_AF_ERR_NOT_READY && bytes == 0u) {
            /* EOS/error may have been published after the first snapshot. */
            im_af_player_task_update_state(context, task, &stop,
                                           &decoder_error, &source_done);
            if (stop) {
                im_af_player_task_handle_stop(task);
                break;
            }
            if ((task->is_file && task->decoder == NULL) || source_done) {
                im_af_player_task_handle_eos(context, task, decoder_error);
                break;
            }
            os_msleep(IM_AF_PLAYER_WORKER_PERIOD_MS);
            continue;
        }

        if (ret < 0 || bytes == 0u) {
            im_af_player_task_fail(context, task, "source", ret);
            break;
        }
        ret = im_af_player_task_process_output(context, task, input_buffer,
                                               bytes, out_buffer,
                                               output_capacity, &bytes);
        if (ret != IM_AF_OK) {
            IM_LOGE("im_af player: task '%s' process failed ret=%d",
                    task->name, ret);
            continue;
        }
        if (bytes == 0u) {
            /* A short final input block can be below the sample-rate converter's output
             * quantum. Keep reading; EOF is handled on the next iteration. */
            continue;
        }
        ret = im_af_player_task_write_output(task, out_buffer, bytes);
        if (ret < 0) {
            bool stop_requested;

            IM_LOGE("im_af player: task '%s' write failed ret=%d",
                    task->name, ret);
            /* A stop/close was requested while this write was in flight. The
             * owner is already tearing the task down, so reopening a backend
             * here would race the close; finish the stop path instead. */
            os_mutex_lock(&context->lock);
            stop_requested = task->stop_requested;
            if (stop_requested) {
                task->state = IM_AF_PLAYER_STOPPED;
            }
            os_mutex_unlock(&context->lock);
            if (stop_requested) {
                im_af_player_task_handle_stop(task);
                break;
            }
            if (ret == IM_AF_ERR_IO &&
                task->io_recovery_count < IM_AF_PLAYER_IO_RECOVERY_LIMIT) {
                /* A playback XRUN is handled inside the device layer by
                 * restarting the stream in place, so reaching this point means
                 * the stream is genuinely dead. Drop this backend and let the
                 * next iteration reopen a fresh one. */
                ++task->io_recovery_count;
                IM_LOGW("im_af player: task '%s' output error, reopening "
                        "backend (%lu/%lu)", task->name,
                        (unsigned long)task->io_recovery_count,
                        (unsigned long)IM_AF_PLAYER_IO_RECOVERY_LIMIT);
                im_af_player_task_release_backend(task);
                continue;
            }
            if (ret == IM_AF_ERR_IO) {
                im_af_player_task_fail(context, task, "output", ret);
                break;
            }
            continue;
        }
        task->io_recovery_count = 0U;
    }
    free(out_buffer);
    free(input_buffer);

    im_af_player_task_release_backend(task);
    im_af_player_worker_finish(task);
    os_thread_delete(NULL);
}
