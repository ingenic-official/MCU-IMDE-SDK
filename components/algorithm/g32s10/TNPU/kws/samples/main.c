/*
 * KWS G32S10 real-time microphone sample.
 *
 * The internal ADC captures 20 ms periods. Two periods are accumulated into
 * the engine's fixed 40 ms frame and fed to kws_process() continuously.
 * Only the model and token table are read from SD card.
 */

#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <im_config.h>
#include <im_error.h>

#include "audio/audio.h"
#include "board_audio.h"
#include "im_cache.h"
#include "im_log.h"
#include "im_time.h"
#include "kws.h"
#include "os/os.h"
#include "tnpu_base.h"
#include "v1_cpu.h"

#if defined(CONFIG_MIDDLEWARE_MSC)
#include "board_msc.h"
#include "im_msc_device.h"
#endif

#ifndef KWS_SAMPLE_SD_DIR
#define KWS_SAMPLE_SD_DIR "/mscblk1p0/kws"
#endif

#define KWS_SAMPLE_MODEL_PATH KWS_SAMPLE_SD_DIR "/Ingenic_voice_8bit.mgk"
#define KWS_SAMPLE_TOKEN_PATH KWS_SAMPLE_SD_DIR "/tokens.txt"

#define KWS_SAMPLE_SD_MSC_CONTROLLER 1U
#define KWS_SAMPLE_SAMPLE_RATE 16000U
#define KWS_SAMPLE_FRAME_SAMPLES 640U
#define KWS_SAMPLE_PERIOD_FRAMES 320U
#define KWS_SAMPLE_PERIOD_COUNT 8U
#define KWS_SAMPLE_THREAD_STACK (256U * 1024U)
#define KWS_SAMPLE_WORKSPACE_ALIGNMENT 64U
#define KWS_SAMPLE_KEYWORD_MAX_BYTES 128U
#define KWS_SAMPLE_RESOURCE_WAIT_MS 10000U

#ifndef KWS_SAMPLE_REPORT_FRAMES
#define KWS_SAMPLE_REPORT_FRAMES 25U
#endif

#ifndef KWS_SAMPLE_PGA_GAIN_CODE
/* +28.5 dB, matching the BSP MICBIAS working point. The sample re-applies the
 * PGA after the stream is open, so it must not fall back to the old 20 dB. */
#define KWS_SAMPLE_PGA_GAIN_CODE 31U
#endif

#ifndef KWS_SAMPLE_SW_GAIN
#define KWS_SAMPLE_SW_GAIN 1
#endif

typedef struct {
    uint64_t frames;
    uint32_t hits;
    float best_score;
    char best_keyword[KWS_SAMPLE_KEYWORD_MAX_BYTES];
} KwsSampleContext;

static int16_t s_capture_ring[KWS_SAMPLE_PERIOD_FRAMES * KWS_SAMPLE_PERIOD_COUNT]
    __attribute__((aligned(IM_CACHE_MAX_LINE_SIZE_BYTES)));
static int16_t s_frame[KWS_SAMPLE_FRAME_SAMPLES];
static char s_keyword[] = "小飞小飞";

static void kws_sample_hit(void *user_data, const kws_result_t *result)
{
    KwsSampleContext *context = (KwsSampleContext *)user_data;

    if (context == NULL || result == NULL) {
        return;
    }
    ++context->hits;
    if (result->score > context->best_score) {
        context->best_score = result->score;
        (void)snprintf(context->best_keyword, sizeof(context->best_keyword),
                       "%s", result->keyword);
    }
    IM_LOGI("kws sample: hit #%u score=%.3f keyword=%s",
            (unsigned)context->hits, (double)result->score, result->keyword);
}

static error_code_t kws_sample_sd_init(void)
{
#if defined(CONFIG_MIDDLEWARE_MSC)
    error_code_t ret;

    ret = board_msc_register_devices();
    if (ret != IM_OK) {
        IM_LOGE("kws sample: board MSC register failed ret=%d", (int)ret);
        return ret;
    }
    ret = im_msc_device_start(KWS_SAMPLE_SD_MSC_CONTROLLER);
    if (ret != IM_OK) {
        IM_LOGE("kws sample: SD controller start failed ret=%d", (int)ret);
        return ret;
    }
#endif
    return IM_OK;
}

static bool kws_sample_file_exists(const char *path)
{
    FILE *file = fopen(path, "rb");

    if (file == NULL) {
        return false;
    }
    fclose(file);
    return true;
}

static int kws_sample_wait_resources(void)
{
    uint32_t waited_ms = 0U;

    while (waited_ms < KWS_SAMPLE_RESOURCE_WAIT_MS) {
        if (kws_sample_file_exists(KWS_SAMPLE_MODEL_PATH) &&
            kws_sample_file_exists(KWS_SAMPLE_TOKEN_PATH)) {
            return 0;
        }
        im_time_delay_ms(100U);
        waited_ms += 100U;
    }
    IM_LOGE("kws sample: model or token table not found under %s",
            KWS_SAMPLE_SD_DIR);
    return -1;
}

static const audio_device_t *kws_sample_capture_device(void)
{
    const board_audio_config_t *config = board_audio_config_get();
    uint32_t index;

    if (config == NULL || config->devices == NULL) {
        return NULL;
    }
    for (index = 0U; index < config->device_count; ++index) {
        if (config->devices[index].direction == AUDIO_DIRECTION_CAPTURE) {
            return &config->devices[index];
        }
    }
    return NULL;
}

static void kws_sample_apply_gain(audio_stream_t *capture)
{
    error_code_t ret;

    ret = audio_stream_gain_set(capture,
                                IM_AUDIO_GAIN_ANALOG,
                                IM_AUDIO_GAIN_UNIT_RAW,
                                (int32_t)KWS_SAMPLE_PGA_GAIN_CODE);
    IM_LOGI("kws sample: capture PGA code=%u ret=%d",
            (unsigned)KWS_SAMPLE_PGA_GAIN_CODE, (int)ret);
}

static void kws_sample_apply_software_gain(int16_t *frame)
{
#if KWS_SAMPLE_SW_GAIN != 1
    uint32_t index;

    for (index = 0U; index < KWS_SAMPLE_FRAME_SAMPLES; ++index) {
        int32_t sample = (int32_t)frame[index] * (int32_t)KWS_SAMPLE_SW_GAIN;

        if (sample > 32767) {
            sample = 32767;
        } else if (sample < -32768) {
            sample = -32768;
        }
        frame[index] = (int16_t)sample;
    }
#else
    (void)frame;
#endif
}

static int kws_sample_run(void)
{
    KwsSampleContext context;
    kws_config_t config;
    kws_param_t params;
    kws_meminfo_t memory_info;
    kws_handle_t *kws = NULL;
    audio_stream_t *capture = NULL;
    audio_stream_open_config_t open_config;
    void *workspace_raw = NULL;
    void *workspace = NULL;
    size_t required_memory = 0U;
    uint32_t fill_samples = 0U;
    uint32_t overruns = 0U;
    bool audio_initialized = false;
    bool capture_started = false;
    int status = -1;

    memset(&context, 0, sizeof(context));
    context.best_score = -1.0f;
    memset(&open_config, 0, sizeof(open_config));

    if (kws_sample_sd_init() != IM_OK ||
        kws_sample_wait_resources() != 0) {
        goto cleanup;
    }
    if (tnpu_init() != 0) {
        IM_LOGE("kws sample: TNPU initialization failed");
        goto cleanup;
    }

    memset(&config, 0, sizeof(config));
    config.model_path = KWS_SAMPLE_MODEL_PATH;
    config.token_path = KWS_SAMPLE_TOKEN_PATH;
    config.keyword.data = s_keyword;
    config.keyword.count = 1U;
    config.audio_format.sample_rate_hz = KWS_SAMPLE_SAMPLE_RATE;
    config.audio_format.bit_depth = 16U;
    config.audio_format.channels = 1U;
    config.audio_format.frame_samples = KWS_SAMPLE_FRAME_SAMPLES;
    config.keyword_hit = kws_sample_hit;
    config.hit_callback_user_data = &context;
    config.vad_assit_enable = false;

    kws = kws_create(&config);
    if (kws == NULL ||
        kws_get_memory_size(kws, &required_memory) != 0 ||
        required_memory == 0U ||
        required_memory > SIZE_MAX - (KWS_SAMPLE_WORKSPACE_ALIGNMENT - 1U)) {
        IM_LOGE("kws sample: create or memory calculation failed");
        goto cleanup;
    }
    workspace_raw = malloc(required_memory + KWS_SAMPLE_WORKSPACE_ALIGNMENT - 1U);
    if (workspace_raw == NULL) {
        IM_LOGE("kws sample: workspace allocation failed");
        goto cleanup;
    }
    workspace = (void *)(((uintptr_t)workspace_raw +
                          KWS_SAMPLE_WORKSPACE_ALIGNMENT - 1U) &
                         ~(uintptr_t)(KWS_SAMPLE_WORKSPACE_ALIGNMENT - 1U));

    memset(&params, 0, sizeof(params));
    params.kws_threshold = 0.0f;
    params.vad_threshold = 0.5f;
    memset(&memory_info, 0, sizeof(memory_info));
    memory_info.addr = workspace;
    memory_info.size = required_memory;
    if (kws_init(kws, &memory_info, &params) != 0) {
        IM_LOGE("kws sample: init failed");
        goto cleanup;
    }
    if (kws_set_param(kws, &params) != 0) {
        IM_LOGE("kws sample: set param failed");
        goto cleanup;
    }

    if (audio_init() != IM_OK) {
        IM_LOGE("kws sample: audio init failed");
        goto cleanup;
    }
    audio_initialized = true;

    {
        const audio_device_t *device = kws_sample_capture_device();

        if (device == NULL) {
            IM_LOGE("kws sample: capture device not found");
            goto cleanup;
        }
        open_config.stream.format.sample_rate = IM_AUDIO_SAMPLE_RATE_16000_HZ;
        open_config.stream.format.sample_width = IM_AUDIO_SAMPLE_WIDTH_16_BITS;
        open_config.stream.format.channels = 1U;
        open_config.stream.period_frames = KWS_SAMPLE_PERIOD_FRAMES;
        open_config.stream.period_count = KWS_SAMPLE_PERIOD_COUNT;
        open_config.stream.min_start_frames = 0U;
        open_config.buffer.data = s_capture_ring;
        open_config.buffer.data_bytes = sizeof(s_capture_ring);
        open_config.buffer.flags = IM_AUDIO_BUFFER_FLAG_DMA_ACCESSIBLE |
                                   IM_AUDIO_BUFFER_FLAG_CACHEABLE;
        if (audio_stream_open((audio_device_t *)device, &open_config,
                              &capture) != IM_OK) {
            IM_LOGE("kws sample: audio stream open failed");
            capture = NULL;
            goto cleanup;
        }
    }

    kws_sample_apply_gain(capture);
    if (audio_stream_start(capture) != IM_OK) {
        IM_LOGE("kws sample: audio stream start failed");
        goto cleanup;
    }
    capture_started = true;
    IM_LOGI("kws sample: ready keyword=%s period=%u ring=%u pga=%u sw_gain=%d",
            s_keyword, (unsigned)KWS_SAMPLE_PERIOD_FRAMES,
            (unsigned)KWS_SAMPLE_PERIOD_COUNT,
            (unsigned)KWS_SAMPLE_PGA_GAIN_CODE, (int)KWS_SAMPLE_SW_GAIN);

    for (;;) {
        uint32_t events = 0U;
        uint32_t frames_read = 0U;
        uint32_t want;
        error_code_t ret;

        ret = audio_stream_wait(capture,
                                AUDIO_EVENT_PERIOD_DONE |
                                AUDIO_EVENT_XRUN |
                                AUDIO_EVENT_ERROR,
                                1000U, &events);
        if (ret == IM_ERR_TIMEOUT) {
            continue;
        }
        if (ret != IM_OK) {
            IM_LOGE("kws sample: audio wait failed ret=%d", (int)ret);
            break;
        }
        if ((events & (AUDIO_EVENT_XRUN | AUDIO_EVENT_ERROR)) != 0U) {
            ++overruns;
            fill_samples = 0U;
            continue;
        }
        if ((events & AUDIO_EVENT_PERIOD_DONE) == 0U) {
            continue;
        }

        want = KWS_SAMPLE_FRAME_SAMPLES - fill_samples;
        ret = audio_stream_read(capture, &s_frame[fill_samples], want,
                                &frames_read, NULL);
        if (ret == IM_ERR_NOT_READY || frames_read == 0U) {
            continue;
        }
        if (ret != IM_OK) {
            IM_LOGE("kws sample: audio read failed ret=%d", (int)ret);
            break;
        }
        if (frames_read > want) {
            frames_read = want;
        }
        fill_samples += frames_read;
        if (fill_samples < KWS_SAMPLE_FRAME_SAMPLES) {
            continue;
        }
        fill_samples = 0U;

        kws_sample_apply_software_gain(s_frame);
        {
            kws_frame_t frame;

            frame.frame = s_frame;
            frame.vad_info = NULL;
            if (kws_process(kws, &frame) != 0) {
                IM_LOGE("kws sample: process failed frame=%u",
                        (unsigned)context.frames);
                break;
            }
        }
        ++context.frames;
        if (KWS_SAMPLE_REPORT_FRAMES > 0U &&
            context.frames % KWS_SAMPLE_REPORT_FRAMES == 0U) {
            IM_LOGI("kws sample: frames=%u hits=%u overruns=%u best=%.3f",
                    (unsigned)context.frames, (unsigned)context.hits,
                    (unsigned)overruns, (double)context.best_score);
        }
    }

    IM_LOGE("kws sample: stopped frames=%u hits=%u overruns=%u",
            (unsigned)context.frames, (unsigned)context.hits,
            (unsigned)overruns);
    status = 0;

cleanup:
    if (capture != NULL) {
        if (capture_started) {
            (void)audio_stream_stop(capture, AUDIO_STOP_MODE_DROP);
        }
        (void)audio_stream_close(capture);
    }
    if (audio_initialized) {
        (void)audio_deinit();
    }
    if (kws != NULL) {
        (void)kws_deinit(kws);
        kws_destroy(kws);
    }
    free(workspace_raw);
    tnpu_deinit();
    return status;
}

static void kws_sample_thread(void *data)
{
    int ret;

    (void)data;
    (void)arch_enable_fpu();
    (void)arch_enable_ingenic_aie_vector();
    ret = kws_sample_run();
    IM_LOGE("kws sample: thread exit ret=%d", ret);
    thread_delete(NULL);
}

int main(void)
{
    setvbuf(stdout, NULL, _IONBF, 0);
    setvbuf(stderr, NULL, _IONBF, 0);
    IM_LOGI("kws sample: G32S107 EVB real-time microphone KWS");
    if (thread_create("kws sample", KWS_SAMPLE_THREAD_STACK,
                      kws_sample_thread, NULL) == NULL) {
        IM_LOGE("kws sample: thread creation failed");
        return 1;
    }
    for (;;) {
        (void)msleep(1000U);
    }
}
