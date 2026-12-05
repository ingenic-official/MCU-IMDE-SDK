#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../core/im_af_player_common.h"
#include "im_log.h"

#define IM_AF_DECODER_INPUT_CHUNK 2048u
#define IM_AF_DECODER_OUTPUT_CHUNK (32u * 1024u)
#define IM_AF_DECODER_CONVERTED_CHUNK (128u * 1024u)
#define IM_AF_DECODER_WAIT_MS 10u
#define IM_AF_DECODER_STACK_SIZE (128u * 1024u)

static int im_af_player_decoder_create(im_af_decoder_type_t decoder_type,
                                       const im_af_decoder_config_t *config,
                                       im_af_player_decoder_t **decoder_out)
{
    return im_af_decoder_init(decoder_type, config, decoder_out);
}

static void im_af_player_decoder_destroy(im_af_player_decoder_t *decoder)
{
    im_af_decoder_deinit(decoder);
}

static bool im_af_player_decoder_stop_requested(im_af_player_task_t *task)
{
    im_af_player_context_t *context = im_af_player_context_get();
    bool stop;

    os_mutex_lock(&context->lock);
    stop = task->stop_requested;
    os_mutex_unlock(&context->lock);
    return stop;
}

static int im_af_player_decoder_write_pcm(im_af_player_task_t *task,
                                          const void *data,
                                          uint32_t bytes)
{
    int ret;

    while (!im_af_player_decoder_stop_requested(task)) {
        ret = im_af_player_stream_source_write(task->pcm_source, data, bytes,
                                               IM_AF_DECODER_WAIT_MS);
        if (ret == (int)bytes) {
            return IM_AF_OK;
        }
        if (ret != IM_AF_ERR_TIMEOUT) {
            return ret < 0 ? ret : IM_AF_ERR_IO;
        }
    }
    return IM_AF_ERR_BAD_STATE;
}

static int im_af_player_decoder_convert_pcm(
    im_af_player_task_t *task, const void *input, uint32_t input_bytes,
    void *output, uint32_t output_capacity, void **converter_context,
    const im_af_pcm_format_t *input_format)
{
    im_af_player_context_t *context = im_af_player_context_get();
    int ret;

    if (task == NULL || context == NULL || input == NULL || output == NULL ||
        converter_context == NULL || input_format == NULL ||
        !im_af_pcm_format_valid(input_format)) {
        return IM_AF_ERR_INVALID_PARAM;
    }
    if (im_af_pcm_format_equal(input_format, &context->output_format)) {
        if (input_bytes > output_capacity) {
            return IM_AF_ERR_OVERFLOW;
        }
        memcpy(output, input, input_bytes);
        return (int)input_bytes;
    }
    if (context->fmt_conv_ops == NULL || context->fmt_conv_ops->init == NULL ||
        context->fmt_conv_ops->process == NULL ||
        context->fmt_conv_ops->deinit == NULL) {
        return IM_AF_ERR_UNSUPPORTED;
    }
    if (*converter_context == NULL) {
        ret = context->fmt_conv_ops->init(input_format, &context->output_format,
                                           converter_context);
        if (ret != IM_AF_OK) {
            return ret;
        }
    }
    {
        uint32_t consumed_bytes = 0u;
        uint32_t output_bytes = 0u;

        ret = context->fmt_conv_ops->process(*converter_context, input,
                                              input_bytes, &consumed_bytes,
                                              output, output_capacity,
                                              &output_bytes);
        if (ret != IM_AF_OK) {
            return ret;
        }
        if (consumed_bytes != input_bytes) {
            return IM_AF_ERR_FORMAT;
        }
        return (int)output_bytes;
    }
}

/* Publish completion only after the decoder's final source/context access. */
static void im_af_player_decoder_worker_finish(im_af_player_task_t *task)
{
    im_af_player_context_t *context = im_af_player_context_get();

    os_mutex_lock(&context->lock);
    task->decoder_worker = NULL;
    task->decoder_worker_exited = true;
    os_mutex_unlock(&context->lock);
}

static void im_af_player_decoder_worker(void *data)
{
    im_af_player_task_t *task = (im_af_player_task_t *)data;
    im_af_player_context_t *context = im_af_player_context_get();
    uint8_t *input = NULL;
    uint8_t *output = NULL;
    uint8_t *converted_output = NULL;
    void *converter_context = NULL;
    im_af_pcm_format_t decoder_format;
    bool decoder_format_ready = false;
    uint32_t input_bytes = 0u;
    uint32_t input_offset = 0u;
    bool input_eos = false;
    bool failed = false;

    /* The creator holds this lock until the thread handle is published. */
    os_mutex_lock(&context->lock);
    if (os_thread_detach(NULL) != 0) {
        IM_LOGE("im_af decoder: worker detach failed");
    }
    os_mutex_unlock(&context->lock);

    if (task == NULL || context == NULL || task->decoder == NULL ||
        (task->input_source == NULL && task->file_source == NULL) ||
        task->pcm_source == NULL) {
        if (task != NULL && context != NULL) {
            os_mutex_lock(&context->lock);
            task->decoder_error = true;
            im_af_player_stream_source_set_eos(task->pcm_source);
            os_mutex_unlock(&context->lock);
            im_af_player_decoder_worker_finish(task);
        }
        os_thread_delete(NULL);
        return;
    }

    input = (uint8_t *)malloc(IM_AF_DECODER_INPUT_CHUNK);
    output = (uint8_t *)malloc(IM_AF_DECODER_OUTPUT_CHUNK);
    converted_output = (uint8_t *)malloc(IM_AF_DECODER_CONVERTED_CHUNK);
    if (input == NULL || output == NULL || converted_output == NULL) {
        IM_LOGE("im_af decoder: buffer alloc failed task='%s'", task->name);
        failed = true;
        goto out;
    }

    while (!im_af_player_decoder_stop_requested(task)) {
        uint32_t consumed = 0u;
        uint32_t produced = 0u;
        int ret;

        if (input_offset == input_bytes && !input_eos) {
            input_offset = 0u;
            input_bytes = 0u;
            if (task->file_source != NULL) {
                ret = im_af_player_file_source_read(task->file_source, input,
                                                    IM_AF_DECODER_INPUT_CHUNK,
                                                    &input_bytes);
            } else {
                ret = im_af_player_stream_source_read(task->input_source, input,
                                                      IM_AF_DECODER_INPUT_CHUNK,
                                                      &input_bytes);
            }
            if (ret == IM_AF_ERR_NOT_READY && input_bytes == 0u) {
                if (task->file_source != NULL ||
                    im_af_player_stream_source_drained(task->input_source)) {
                    input_eos = true;
                } else {
                    os_msleep(IM_AF_DECODER_WAIT_MS);
                    continue;
                }
            } else if (ret != IM_AF_OK) {
                IM_LOGE("im_af decoder: input read failed ret=%d", ret);
                failed = true;
                break;
            }
        }

        ret = im_af_decoder_process(task->decoder,
                                    input_offset < input_bytes ? input + input_offset : NULL,
                                    input_bytes - input_offset, input_eos,
                                    output, IM_AF_DECODER_OUTPUT_CHUNK,
                                    &consumed, &produced);
        input_offset += consumed;
        if (produced != 0u &&
            (!decoder_format_ready &&
             im_af_decoder_get_output_format(task->decoder, &decoder_format) != IM_AF_OK)) {
            IM_LOGE("im_af decoder: output format unavailable");
            failed = true;
            break;
        }
        if (produced != 0u) {
            int converted;

            decoder_format_ready = true;
            converted = im_af_player_decoder_convert_pcm(task, output, produced,
                                                         converted_output,
                                                         IM_AF_DECODER_CONVERTED_CHUNK,
                                                         &converter_context,
                                                         &decoder_format);
            if (converted < 0 ||
                (converted != 0 &&
                 im_af_player_decoder_write_pcm(task, converted_output,
                                                (uint32_t)converted) != IM_AF_OK)) {
                if (!im_af_player_decoder_stop_requested(task)) {
                    IM_LOGE("im_af decoder: PCM convert/write failed ret=%d",
                            converted);
                    failed = true;
                }
                break;
            }
        }
        if (ret == IM_AF_DECODER_COMPLETE) {
            im_af_player_stream_source_set_eos(task->pcm_source);
            break;
        }
        if (ret < 0) {
            IM_LOGE("im_af decoder: process failed ret=%d", ret);
            failed = true;
            break;
        }
        if (consumed == 0u && produced == 0u) {
            if (ret == IM_AF_DECODER_NEED_INPUT && input_offset < input_bytes) {
                IM_LOGE("im_af decoder: input stalled at offset=%lu/%lu",
                        (unsigned long)input_offset,
                        (unsigned long)input_bytes);
                failed = true;
                break;
            }
            os_msleep(1u);
        }
    }

out:
    if (failed) {
        IM_LOGE("im_af player decoder: failed, stream_type=%u",
                (unsigned int)task->stream_type);
    }
    free(output);
    free(input);
    free(converted_output);
    if (converter_context != NULL && context->fmt_conv_ops != NULL) {
        context->fmt_conv_ops->deinit(converter_context);
    }
    os_mutex_lock(&context->lock);
    task->decoder_error = failed;
    if (failed) {
        im_af_player_stream_source_set_eos(task->pcm_source);
    }
    os_mutex_unlock(&context->lock);
    im_af_player_decoder_worker_finish(task);
    os_thread_delete(NULL);
}

int im_af_player_decoder_start(im_af_player_task_t *task)
{
    if (task == NULL || task->decoder == NULL) {
        return IM_AF_ERR_INVALID_PARAM;
    }
    task->decoder_error = false;
    task->decoder_worker_exited = false;
    task->decoder_worker = os_thread_create("im_af_decoder",
                                         IM_AF_DECODER_STACK_SIZE,
                                         im_af_player_decoder_worker, task);
    if (task->decoder_worker == NULL) {
        IM_LOGE("im_af decoder: worker create failed");
        task->decoder_worker_exited = true;
        return IM_AF_ERR_NO_RESOURCE;
    }
    return IM_AF_OK;
}

void im_af_player_decoder_stop(im_af_player_task_t *task)
{
    im_af_player_context_t *context = im_af_player_context_get();
    bool exited;

    if (task == NULL) {
        return;
    }
    do {
        os_mutex_lock(&context->lock);
        task->stop_requested = true;
        exited = task->decoder_worker_exited;
        os_mutex_unlock(&context->lock);
        if (!exited) {
            os_msleep(1u);
        }
    } while (!exited);
}

static const im_af_player_decoder_runtime_ops_t g_decoder_ops = {
    .create = im_af_player_decoder_create,
    .destroy = im_af_player_decoder_destroy,
    .start = im_af_player_decoder_start,
    .stop = im_af_player_decoder_stop,
};

int im_af_player_decoder_get_ops(const im_af_player_decoder_runtime_ops_t **ops_out)
{
    if (ops_out == NULL) {
        return IM_AF_ERR_INVALID_PARAM;
    }
    *ops_out = &g_decoder_ops;
    return IM_AF_OK;
}
