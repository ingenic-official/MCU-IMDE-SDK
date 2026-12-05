#include <os.h>
#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <string.h>

#include "im_af_cap.h"
#include "im_af_encoder.h"
#include "im_af_ogg_muxer.h"
#include "im_af_examples.h"
#include "im_log.h"

#define IM_AF_EXAMPLE_CAP_OPUS_PATH \
    "/mscblk1p0/im_af_cap_opus_16k.opus"
#define IM_AF_EXAMPLE_CAP_OPUS_RUN_MS 10000u
/* The 3A tuning file ships in the resource fs, so no SD card is required. */
#define IM_AF_EXAMPLE_CAP_OPUS_INI_PATH "/fs/audio/config/voxa.ini"
#define IM_AF_EXAMPLE_CAP_OPUS_QUEUE_DEPTH 256u
#define IM_AF_EXAMPLE_CAP_OPUS_SAMPLE_RATE_HZ 16000u
#define IM_AF_EXAMPLE_CAP_OPUS_CHANNELS 1u
#define IM_AF_EXAMPLE_CAP_OPUS_FRAME_SAMPLES 320u
#define IM_AF_EXAMPLE_CAP_OPUS_FRAME_BYTES \
    (IM_AF_EXAMPLE_CAP_OPUS_FRAME_SAMPLES * \
     IM_AF_EXAMPLE_CAP_OPUS_CHANNELS * sizeof(int16_t))
#define IM_AF_EXAMPLE_CAP_OPUS_PACKET_CAPACITY 4096u
#define IM_AF_EXAMPLE_CAP_OPUS_WORKER_STACK_SIZE (64u * 1024u)

typedef struct {
    uint8_t data[IM_AF_EXAMPLE_CAP_OPUS_FRAME_BYTES];
    uint32_t bytes;
} im_af_example_cap_opus_frame_t;

typedef struct {
    struct mutex queue_lock;
    thread_cond_t queue_cond;
    im_af_example_cap_opus_frame_t *queue;
    uint32_t queue_head;
    uint32_t queue_tail;
    uint32_t queue_count;
    volatile bool stop_requested;
    volatile int error;
    uint32_t encoded_packets;
    uint32_t ogg_bytes;
    uint32_t ogg_capacity;
    uint8_t *ogg_data;
    FILE *file;
    im_af_encoder_t *encoder;
    im_af_ogg_muxer_t *muxer;
    thread_ptr_t worker;
    bool cap_inited;
    bool cap_started;
    bool subscribed;
} im_af_example_cap_opus_context_t;

static void im_af_example_cap_opus_set_error(
    im_af_example_cap_opus_context_t *context, int error)
{
    os_mutex_lock(&context->queue_lock);
    if (context->error == IM_AF_OK) {
        context->error = error;
    }
    context->stop_requested = true;
    os_thread_cond_broadcast(&context->queue_cond);
    os_mutex_unlock(&context->queue_lock);
}

static int im_af_example_cap_opus_write_ogg(void *user_data,
                                            const void *data,
                                            uint32_t bytes)
{
    im_af_example_cap_opus_context_t *context = user_data;
    uint8_t *ogg_data;
    uint32_t required_bytes;
    uint32_t new_capacity;

    if (context == NULL || data == NULL || bytes == 0u ||
        context->ogg_bytes > UINT32_MAX - bytes) {
        return -1;
    }
    required_bytes = context->ogg_bytes + bytes;
    if (required_bytes > context->ogg_capacity) {
        new_capacity = context->ogg_capacity == 0u ? 4096u :
                       context->ogg_capacity;
        while (new_capacity < required_bytes) {
            if (new_capacity > UINT32_MAX / 2u) {
                new_capacity = required_bytes;
                break;
            }
            new_capacity *= 2u;
        }
        ogg_data = (uint8_t *)realloc(context->ogg_data, new_capacity);
        if (ogg_data == NULL) {
            return -1;
        }
        context->ogg_data = ogg_data;
        context->ogg_capacity = new_capacity;
    }
    memcpy(context->ogg_data + context->ogg_bytes, data, bytes);
    context->ogg_bytes = required_bytes;
    return 0;
}

static int im_af_example_cap_opus_write_file(
    im_af_example_cap_opus_context_t *context)
{
    if (context == NULL || context->file == NULL ||
        (context->ogg_data == NULL && context->ogg_bytes != 0u)) {
        return IM_AF_ERR_INVALID_PARAM;
    }
    if (context->ogg_bytes != 0u &&
        fwrite(context->ogg_data, 1u, context->ogg_bytes,
               context->file) != context->ogg_bytes) {
        return IM_AF_ERR_IO;
    }
    return IM_AF_OK;
}

static void im_af_example_cap_opus_cb(im_af_cap_output_t output_mask,
                                      const im_af_frame_t *frame,
                                      void *user_data)
{
    im_af_example_cap_opus_context_t *context = user_data;
    im_af_example_cap_opus_frame_t *slot;

    if (context == NULL ||
#if defined(CONFIG_IMAF_CAP_3A) && CONFIG_IMAF_CAP_3A
        output_mask != IM_AF_CAP_OUTPUT_PROCESSED ||
#else
        output_mask != IM_AF_CAP_OUTPUT_CAP ||
#endif
        frame == NULL || frame->data == NULL ||
        frame->bytes == 0u ||
        frame->bytes > IM_AF_EXAMPLE_CAP_OPUS_FRAME_BYTES ||
        frame->info.frame_count == 0u ||
        frame->info.frame_count > IM_AF_EXAMPLE_CAP_OPUS_FRAME_SAMPLES ||
        frame->bytes != frame->info.frame_count *
            IM_AF_EXAMPLE_CAP_OPUS_CHANNELS * sizeof(int16_t)) {
        if (context != NULL) {
            im_af_example_cap_opus_set_error(context, IM_AF_ERR_FORMAT);
        }
        return;
    }

    os_mutex_lock(&context->queue_lock);
    if (context->stop_requested || context->error != IM_AF_OK) {
        os_mutex_unlock(&context->queue_lock);
        return;
    }
    if (context->queue_count >= IM_AF_EXAMPLE_CAP_OPUS_QUEUE_DEPTH) {
        context->error = IM_AF_ERR_OVERFLOW;
        context->stop_requested = true;
        os_thread_cond_broadcast(&context->queue_cond);
        os_mutex_unlock(&context->queue_lock);
        return;
    }
    slot = &context->queue[context->queue_tail];
    memcpy(slot->data, frame->data, frame->bytes);
    slot->bytes = frame->bytes;
    context->queue_tail =
        (context->queue_tail + 1u) % IM_AF_EXAMPLE_CAP_OPUS_QUEUE_DEPTH;
    context->queue_count++;
    os_thread_cond_signal(&context->queue_cond);
    os_mutex_unlock(&context->queue_lock);
}

static bool im_af_example_cap_opus_pop(
    im_af_example_cap_opus_context_t *context, uint8_t *pcm,
    uint32_t *bytes)
{
    im_af_example_cap_opus_frame_t *slot;

    os_mutex_lock(&context->queue_lock);
    while (context->queue_count == 0u && !context->stop_requested &&
           context->error == IM_AF_OK) {
        os_thread_cond_wait(&context->queue_cond, &context->queue_lock);
    }
    if (context->error != IM_AF_OK ||
        (context->queue_count == 0u && context->stop_requested)) {
        os_mutex_unlock(&context->queue_lock);
        return false;
    }
    slot = &context->queue[context->queue_head];
    memcpy(pcm, slot->data, slot->bytes);
    *bytes = slot->bytes;
    context->queue_head =
        (context->queue_head + 1u) % IM_AF_EXAMPLE_CAP_OPUS_QUEUE_DEPTH;
    context->queue_count--;
    os_mutex_unlock(&context->queue_lock);
    return true;
}

static void im_af_example_cap_opus_worker(void *user_data)
{
    im_af_example_cap_opus_context_t *context = user_data;
    uint8_t pcm[IM_AF_EXAMPLE_CAP_OPUS_FRAME_BYTES];
    uint8_t chunk[IM_AF_EXAMPLE_CAP_OPUS_FRAME_BYTES];
    uint8_t packet[IM_AF_EXAMPLE_CAP_OPUS_PACKET_CAPACITY];
    uint32_t pcm_bytes = 0u;
    uint32_t chunk_bytes;

    if (context == NULL) {
        os_thread_delete(NULL);
        return;
    }
    while (im_af_example_cap_opus_pop(context, chunk, &chunk_bytes)) {
        uint32_t chunk_offset = 0u;

        /* A capture read may return a partial frame. Accumulate arbitrary
         * chunks and submit only complete Opus frames to the encoder.
         */
        while (chunk_offset < chunk_bytes) {
            uint32_t copy_bytes = IM_AF_EXAMPLE_CAP_OPUS_FRAME_BYTES -
                                  pcm_bytes;
            uint32_t remaining_bytes = chunk_bytes - chunk_offset;
            uint32_t consumed_bytes = 0u;
            uint32_t packet_bytes = 0u;
            int ret;

            if (copy_bytes > remaining_bytes) {
                copy_bytes = remaining_bytes;
            }
            memcpy(pcm + pcm_bytes, chunk + chunk_offset, copy_bytes);
            pcm_bytes += copy_bytes;
            chunk_offset += copy_bytes;
            if (pcm_bytes < IM_AF_EXAMPLE_CAP_OPUS_FRAME_BYTES) {
                continue;
            }

            ret = im_af_encoder_process(context->encoder, pcm, sizeof(pcm),
                                        packet, sizeof(packet), &consumed_bytes,
                                        &packet_bytes);
            if (ret != IM_AF_OK || consumed_bytes != sizeof(pcm) ||
                packet_bytes == 0u) {
                im_af_example_cap_opus_set_error(
                    context, ret != IM_AF_OK ? ret : IM_AF_ERR_FORMAT);
                break;
            }
            ret = im_af_ogg_muxer_write_packet(
                context->muxer, packet, packet_bytes,
                IM_AF_EXAMPLE_CAP_OPUS_FRAME_SAMPLES * 48000u /
                    IM_AF_EXAMPLE_CAP_OPUS_SAMPLE_RATE_HZ, false);
            if (ret != IM_AF_OK) {
                im_af_example_cap_opus_set_error(context, ret);
                break;
            }
            context->encoded_packets++;
            pcm_bytes = 0u;
        }
        if (context->error != IM_AF_OK) {
            break;
        }
    }
    os_thread_delete(NULL);
}

static void im_af_example_cap_opus_signal_stop(
    im_af_example_cap_opus_context_t *context)
{
    os_mutex_lock(&context->queue_lock);
    context->stop_requested = true;
    os_thread_cond_broadcast(&context->queue_cond);
    os_mutex_unlock(&context->queue_lock);
}

static int im_af_example_cap_opus_start(
    im_af_example_cap_opus_context_t *context)
{
    im_af_cap_cfg_t cap_cfg;
    im_af_opus_encoder_config_t encoder_cfg;
    im_af_ogg_opus_muxer_config_t muxer_cfg;
    int ret;

    context->file = fopen(IM_AF_EXAMPLE_CAP_OPUS_PATH, "wb");
    if (context->file == NULL) {
        return IM_AF_ERR_IO;
    }

    ret = im_af_cap_cfg_default(&cap_cfg);
    if (ret != IM_AF_OK || cap_cfg.format.sample_rate_hz !=
            IM_AF_EXAMPLE_CAP_OPUS_SAMPLE_RATE_HZ ||
        cap_cfg.format.channels != IM_AF_EXAMPLE_CAP_OPUS_CHANNELS ||
        cap_cfg.format.sample_format != IM_AF_SAMPLE_S16LE ||
        cap_cfg.format.bits_per_sample != 16u ||
        cap_cfg.frames_per_period != IM_AF_EXAMPLE_CAP_OPUS_FRAME_SAMPLES) {
        ret = ret != IM_AF_OK ? ret : IM_AF_ERR_FORMAT;
        return ret;
    }
#if defined(CONFIG_IMAF_CAP_3A) && CONFIG_IMAF_CAP_3A
    /* Use processed audio only when the build provides the 3A pipeline. */
    cap_cfg.loop_enabled = true;
    cap_cfg.audio_3a.enabled = true;
    memcpy(cap_cfg.audio_3a.ini_path, IM_AF_EXAMPLE_CAP_OPUS_INI_PATH,
           sizeof(IM_AF_EXAMPLE_CAP_OPUS_INI_PATH));
    cap_cfg.cap_output_mask = IM_AF_CAP_OUTPUT_PROCESSED;
#else
    /* Capture-only boards do not need an AIC loop device for this example. */
    cap_cfg.cap_output_mask = IM_AF_CAP_OUTPUT_CAP;
#endif

    memset(&encoder_cfg, 0, sizeof(encoder_cfg));
    encoder_cfg.input_format = cap_cfg.format;
    encoder_cfg.frame_samples = cap_cfg.frames_per_period;
    encoder_cfg.complexity = 3u;
    ret = im_af_encoder_init(IM_AF_ENCODER_CODEC_OPUS, &encoder_cfg,
                             &context->encoder);
    if (ret != IM_AF_OK) {
        return ret;
    }

    memset(&muxer_cfg, 0, sizeof(muxer_cfg));
    muxer_cfg.sample_rate_hz = cap_cfg.format.sample_rate_hz;
    muxer_cfg.channels = cap_cfg.format.channels;
    ret = im_af_ogg_muxer_init(&muxer_cfg,
                               im_af_example_cap_opus_write_ogg, context,
                               &context->muxer);
    if (ret != IM_AF_OK) {
        return ret;
    }

    ret = im_af_cap_init(&cap_cfg);
    if (ret != IM_AF_OK) {
        return ret;
    }

    im_af_cap_set_volume(76);
    os_msleep(2000);/* wait codec stable */
    context->cap_inited = true;
    ret = im_af_cap_subscribe(im_af_example_cap_opus_cb, context);
    if (ret != IM_AF_OK) {
        return ret;
    }
    context->subscribed = true;
    context->worker = os_thread_create("im_af_cap_opus",
                                    IM_AF_EXAMPLE_CAP_OPUS_WORKER_STACK_SIZE,
                                    im_af_example_cap_opus_worker, context);
    if (context->worker == NULL) {
        return IM_AF_ERR_NO_RESOURCE;
    }
    ret = im_af_cap_start();
    if (ret != IM_AF_OK) {
        return ret;
    }
    context->cap_started = true;
    return IM_AF_OK;
}

static int im_af_example_cap_opus_stop(
    im_af_example_cap_opus_context_t *context)
{
    int ret = IM_AF_OK;

    if (context->cap_started) {
        ret = im_af_cap_stop();
        context->cap_started = false;
    }
    if (context->subscribed) {
        im_af_cap_unsubscribe(im_af_example_cap_opus_cb, context);
        context->subscribed = false;
    }
    if (context->worker != NULL) {
        im_af_example_cap_opus_signal_stop(context);
        /* The worker may have already exited after reporting an error. In
         * that case os_thread_join() can return -ENODEV even though no work is
         * still running; keep the original capture/encoder error instead. */
        (void)os_thread_join(context->worker, NULL);
        context->worker = NULL;
    }
    if (context->error != IM_AF_OK) {
        ret = context->error;
    }
    if (context->muxer != NULL) {
        int muxer_ret = im_af_ogg_muxer_finish(context->muxer);

        if (ret == IM_AF_OK) {
            ret = muxer_ret;
        }
    }
    if (context->file != NULL) {
        int file_ret = im_af_example_cap_opus_write_file(context);

        if (ret == IM_AF_OK && file_ret != IM_AF_OK) {
            ret = file_ret;
        }
    }
    if (context->cap_inited) {
        im_af_cap_deinit();
        context->cap_inited = false;
    }
    im_af_ogg_muxer_deinit(context->muxer);
    context->muxer = NULL;
    im_af_encoder_deinit(context->encoder);
    context->encoder = NULL;
    free(context->ogg_data);
    context->ogg_data = NULL;
    context->ogg_capacity = 0u;
    free(context->queue);
    context->queue = NULL;
    if (context->file != NULL) {
        if (fflush(context->file) != 0 && ret == IM_AF_OK) {
            ret = IM_AF_ERR_IO;
        }
        fclose(context->file);
        context->file = NULL;
    }
    return ret;
}

int im_af_example_cap_encode_opus_file(void)
{
    im_af_example_cap_opus_context_t context;
    uint32_t elapsed_ms = 0u;
    int ret;

    memset(&context, 0, sizeof(context));
    context.error = IM_AF_OK;
    os_mutex_init(&context.queue_lock);
    os_thread_cond_init(&context.queue_cond);
    context.queue = (im_af_example_cap_opus_frame_t *)calloc(
        IM_AF_EXAMPLE_CAP_OPUS_QUEUE_DEPTH, sizeof(*context.queue));
    if (context.queue == NULL) {
        ret = IM_AF_ERR_NO_RESOURCE;
        im_af_example_cap_opus_stop(&context);
        goto out;
    }
    ret = im_af_example_cap_opus_start(&context);
    if (ret != IM_AF_OK) {
        im_af_example_cap_opus_stop(&context);
        goto out;
    }

    while (elapsed_ms < IM_AF_EXAMPLE_CAP_OPUS_RUN_MS &&
           context.error == IM_AF_OK) {
        os_msleep(100u);
        elapsed_ms += 100u;
    }

    ret = im_af_example_cap_opus_stop(&context);
out:
    if (ret == IM_AF_OK && context.encoded_packets == 0u) {
        ret = IM_AF_ERR_IO;
    }
    IM_LOGI("im_af cap opus: packets=%lu bytes=%lu path=%s ret=%d",
            (unsigned long)context.encoded_packets,
            (unsigned long)context.ogg_bytes, IM_AF_EXAMPLE_CAP_OPUS_PATH, ret);
    if (ret != IM_AF_OK) {
        IM_LOGE("im_af cap opus: capture failed ret=%d", ret);
    }
    return ret;
}
