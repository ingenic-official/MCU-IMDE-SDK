/*
 * TTS G32S10 offline listening sample.
 *
 * The callback copies PCM to a customer-owned FIFO. A separate thread drains
 * that FIFO into one WAV file across all process() calls. Input text is read
 * incrementally in sentence-sized chunks instead of a file-sized allocation.
 *
 * The SDK runs application main() on a 4 KiB FreeRTOS task (core_v1_init calls
 * thread_create("main", 0x1000, ...)), but TTS synthesis needs a much deeper
 * stack: the G32S10 realtime TTS demos give it 256 KiB. Running the sample body
 * directly in main() overflows that 4 KiB stack as soon as the first
 * tts_process() enters model inference, so the body runs on its own thread.
 */

#include <os.h>
#include <pthread.h>
#include <FreeRTOS.h>
#include <task.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <im_config.h>
#include <im_error.h>

#include "im_log.h"
#include "im_time.h"
#include "tnpu_base.h"
#include "tts.h"
#include "v1_cpu.h"

#if defined(CONFIG_MIDDLEWARE_MSC)
#include "board_msc.h"
#include "im_msc_device.h"
#endif

#ifndef TTS_SAMPLE_SD_DIR
#define TTS_SAMPLE_SD_DIR "/mscblk1p0/tts_test"
#endif
#define TTS_SAMPLE_MODEL_PATH TTS_SAMPLE_SD_DIR "/tts_model.bin"
#define TTS_SAMPLE_RESOURCE_PATH TTS_SAMPLE_SD_DIR "/tts_resource.bin"
#define TTS_SAMPLE_INPUT_PATH TTS_SAMPLE_SD_DIR "/tts_input.txt"
#define TTS_SAMPLE_OUTPUT_PATH TTS_SAMPLE_SD_DIR "/tts_out.wav"
#define TTS_SAMPLE_CACHE_FRAMES 4
#define TTS_SAMPLE_SD_MSC_CONTROLLER 1U
#define TTS_SAMPLE_PCM_SAMPLES 512U
#define TTS_SAMPLE_WAV_QUEUE_FRAMES 8U
#define TTS_SAMPLE_WAV_STACK_BYTES (64U * 1024U)
#define TTS_SAMPLE_RUN_STACK_BYTES (256U * 1024U)
#define TTS_SAMPLE_MAX_SENTENCE_CHARS 50U
#define TTS_SAMPLE_SENTENCE_BUFFER_BYTES \
    (TTS_SAMPLE_MAX_SENTENCE_CHARS * 4U + 1U)

static const char g_default_text[] =
    "这是一个语音合成离线测试。";

typedef struct {
    int16_t pcm[TTS_SAMPLE_PCM_SAMPLES];
    size_t bytes;
} TtsSamplePcmFrame;

typedef struct {
    TtsSamplePcmFrame frames[TTS_SAMPLE_WAV_QUEUE_FRAMES];
    size_t head;
    size_t tail;
    size_t count;
    pthread_mutex_t mutex;
    pthread_cond_t data_ready;
    pthread_cond_t writer_state;
    pthread_t writer_thread;
    int writer_started;
    int writer_ready;
    int writer_failed;
    int producer_done;
    uint32_t data_bytes;
    uint32_t written_bytes;
    uint32_t expected_seq;
    int sequence_failed;
    int last_seen;
} TtsSampleOutput;

static TtsSampleOutput g_output;

static void write_le16(unsigned char *buffer, uint16_t value)
{
    buffer[0] = (unsigned char)(value & 0xffu);
    buffer[1] = (unsigned char)((value >> 8) & 0xffu);
}

static void write_le32(unsigned char *buffer, uint32_t value)
{
    buffer[0] = (unsigned char)(value & 0xffu);
    buffer[1] = (unsigned char)((value >> 8) & 0xffu);
    buffer[2] = (unsigned char)((value >> 16) & 0xffu);
    buffer[3] = (unsigned char)((value >> 24) & 0xffu);
}

static int write_wav_header(FILE *file, uint32_t data_bytes)
{
    unsigned char header[44] = {0};

    memcpy(header, "RIFF", 4);
    write_le32(header + 4, 36u + data_bytes);
    memcpy(header + 8, "WAVEfmt ", 8);
    write_le32(header + 16, 16u);
    write_le16(header + 20, 1u);
    write_le16(header + 22, 1u);
    write_le32(header + 24, 16000u);
    write_le32(header + 28, 16000u * 2u);
    write_le16(header + 32, 2u);
    write_le16(header + 34, 16u);
    memcpy(header + 36, "data", 4);
    write_le32(header + 40, data_bytes);

    if (fseek(file, 0, SEEK_SET) != 0 ||
        fwrite(header, 1, sizeof(header), file) != sizeof(header)) {
        return -1;
    }
    return fflush(file);
}

static void *tts_sample_wav_worker(void *user_data)
{
    TtsSampleOutput *output = (TtsSampleOutput *)user_data;
    FILE *file = fopen(TTS_SAMPLE_OUTPUT_PATH, "wb+");
    int failed = file == NULL || write_wav_header(file, 0) != 0;

    pthread_mutex_lock(&output->mutex);
    output->writer_failed = failed;
    output->writer_ready = 1;
    pthread_cond_signal(&output->writer_state);
    pthread_mutex_unlock(&output->mutex);

    while (!failed) {
        TtsSamplePcmFrame *frame;

        pthread_mutex_lock(&output->mutex);
        while (output->count == 0 && !output->producer_done) {
            pthread_cond_wait(&output->data_ready, &output->mutex);
        }
        if (output->count == 0) {
            pthread_mutex_unlock(&output->mutex);
            break;
        }
        frame = &output->frames[output->head];
        pthread_mutex_unlock(&output->mutex);

        /* Keep this slot queued until fwrite has finished using its PCM. */
        failed = fwrite(frame->pcm, 1, frame->bytes, file) != frame->bytes;
        pthread_mutex_lock(&output->mutex);
        if (failed) {
            output->writer_failed = 1;
        } else {
            output->written_bytes += (uint32_t)frame->bytes;
            output->head =
                (output->head + 1U) % TTS_SAMPLE_WAV_QUEUE_FRAMES;
            --output->count;
        }
        pthread_mutex_unlock(&output->mutex);
    }
    if (file != NULL) {
        int header_status = write_wav_header(file, output->written_bytes);
        int close_status = fclose(file);

        if (header_status != 0 || close_status != 0) {
            pthread_mutex_lock(&output->mutex);
            output->writer_failed = 1;
            pthread_mutex_unlock(&output->mutex);
        }
    }
    return NULL;
}

static int tts_sample_wav_start(TtsSampleOutput *output)
{
    pthread_attr_t attributes;
    int thread_status;
    int failed;

    if (pthread_mutex_init(&output->mutex, NULL) != 0) {
        return -1;
    }
    if (pthread_cond_init(&output->data_ready, NULL) != 0) {
        goto destroy_mutex;
    }
    if (pthread_cond_init(&output->writer_state, NULL) != 0) {
        goto destroy_data_ready;
    }
    if (pthread_attr_init(&attributes) != 0) {
        goto destroy_writer_state;
    }
    thread_status =
        pthread_attr_setstacksize(&attributes, TTS_SAMPLE_WAV_STACK_BYTES);
    if (thread_status == 0) {
        thread_status = pthread_create(
            &output->writer_thread, &attributes, tts_sample_wav_worker, output);
    }
    pthread_attr_destroy(&attributes);
    if (thread_status != 0) {
        goto destroy_writer_state;
    }
    output->writer_started = 1;
    pthread_mutex_lock(&output->mutex);
    while (!output->writer_ready) {
        pthread_cond_wait(&output->writer_state, &output->mutex);
    }
    failed = output->writer_failed;
    pthread_mutex_unlock(&output->mutex);
    return failed ? -1 : 0;

destroy_writer_state:
    pthread_cond_destroy(&output->writer_state);
destroy_data_ready:
    pthread_cond_destroy(&output->data_ready);
destroy_mutex:
    pthread_mutex_destroy(&output->mutex);
    return -1;
}

static int tts_sample_wav_finish(TtsSampleOutput *output)
{
    int failed;

    pthread_mutex_lock(&output->mutex);
    output->producer_done = 1;
    pthread_cond_signal(&output->data_ready);
    pthread_mutex_unlock(&output->mutex);
    if (pthread_join(output->writer_thread, NULL) != 0) {
        IM_LOGE("tts sample: cannot join WAV writer");
        return -1;
    }
    output->writer_started = 0;
    failed = output->writer_failed || output->count != 0 ||
             output->written_bytes != output->data_bytes;
    pthread_cond_destroy(&output->writer_state);
    pthread_cond_destroy(&output->data_ready);
    pthread_mutex_destroy(&output->mutex);
    return failed ? -1 : 0;
}

static int tts_sample_queue_frame(TtsSampleOutput *output,
                                  const tts_audio_frame_t *frame)
{
    if (frame->data == NULL || frame->size == 0 ||
        frame->size > sizeof(output->frames[0].pcm) ||
        frame->size % sizeof(int16_t) != 0 ||
        frame->seq != output->expected_seq || output->last_seen ||
        UINT32_MAX - 36U - output->data_bytes < frame->size) {
        output->sequence_failed = 1;
        return -1;
    }
    if (output->count == TTS_SAMPLE_WAV_QUEUE_FRAMES) {
        return 1;
    }
    memcpy(output->frames[output->tail].pcm, frame->data, frame->size);
    output->frames[output->tail].bytes = frame->size;
    output->tail = (output->tail + 1U) % TTS_SAMPLE_WAV_QUEUE_FRAMES;
    ++output->count;
    output->data_bytes += (uint32_t)frame->size;
    ++output->expected_seq;
    output->last_seen = frame->is_last;
    pthread_cond_signal(&output->data_ready);
    return 0;
}

/* Customer callback: copy or keep busy; the writer thread owns file writes. */
static void tts_sample_frame_out(void *user_data, tts_audio_frame_t *frame)
{
    TtsSampleOutput *output = (TtsSampleOutput *)user_data;
    int queued;

    if (output == NULL || frame == NULL) {
        return;
    }
    pthread_mutex_lock(&output->mutex);
    queued = output->writer_failed || output->sequence_failed ||
             output->producer_done ? -1 : tts_sample_queue_frame(output, frame);
    /* 0=copied, 1=queue full (SDK retries), -1=failure (main reports). */
    frame->is_busy = queued == 1;
    pthread_mutex_unlock(&output->mutex);
}

static error_code_t tts_sample_sd_init(void)
{
#if defined(CONFIG_MIDDLEWARE_MSC)
    error_code_t ret;

    ret = board_msc_register_devices();
    if (ret != IM_OK) {
        IM_LOGE("tts sample: board MSC register failed ret=%d", (int)ret);
        return ret;
    }
    ret = im_msc_device_start(TTS_SAMPLE_SD_MSC_CONTROLLER);
    if (ret != IM_OK) {
        IM_LOGE("tts sample: SD controller start failed ret=%d", (int)ret);
        return ret;
    }
#endif
    return IM_OK;
}

static int read_sentence_chunk(FILE *file,
                               char *chunk,
                               size_t chunk_capacity,
                               size_t *chunk_bytes,
                               int *eof)
{
    long start_offset;
    size_t bytes = 0;
    size_t characters = 0;
    size_t last_soft_end = 0;

    if (file == NULL || chunk == NULL || chunk_bytes == NULL || eof == NULL ||
        chunk_capacity == 0) {
        return -1;
    }
    start_offset = ftell(file);
    if (start_offset < 0) {
        return -1;
    }
    *eof = 0;

    while (characters < TTS_SAMPLE_MAX_SENTENCE_CHARS) {
        unsigned char sequence[4];
        uint32_t codepoint;
        size_t expected_bytes;
        size_t actual_bytes = 1u;
        size_t index;
        int value = fgetc(file);
        int strong_boundary = 0;
        int soft_boundary = 0;

        if (value == EOF) {
            *eof = 1;
            break;
        }
        sequence[0] = (unsigned char)value;
        expected_bytes = 1u;
        if (sequence[0] >= 0x80u) {
            if ((sequence[0] & 0xe0u) == 0xc0u) {
                expected_bytes = 2u;
            } else if ((sequence[0] & 0xf0u) == 0xe0u) {
                expected_bytes = 3u;
            } else if ((sequence[0] & 0xf8u) == 0xf0u) {
                expected_bytes = 4u;
            }
        }
        for (index = 1u; index < expected_bytes; ++index) {
            int continuation = fgetc(file);
            if (continuation == EOF) {
                break;
            }
            if (((unsigned char)continuation & 0xc0u) != 0x80u) {
                if (ungetc(continuation, file) == EOF) {
                    return -1;
                }
                break;
            }
            sequence[actual_bytes++] = (unsigned char)continuation;
        }
        if (bytes + actual_bytes >= chunk_capacity) {
            return -1;
        }
        memcpy(chunk + bytes, sequence, actual_bytes);
        bytes += actual_bytes;
        characters++;

        if (actual_bytes == 1u) {
            codepoint = sequence[0];
        } else if (actual_bytes == 2u) {
            codepoint = ((uint32_t)(sequence[0] & 0x1fu) << 6) |
                        (uint32_t)(sequence[1] & 0x3fu);
        } else if (actual_bytes == 3u) {
            codepoint = ((uint32_t)(sequence[0] & 0x0fu) << 12) |
                        ((uint32_t)(sequence[1] & 0x3fu) << 6) |
                        (uint32_t)(sequence[2] & 0x3fu);
        } else {
            codepoint = ((uint32_t)(sequence[0] & 0x07u) << 18) |
                        ((uint32_t)(sequence[1] & 0x3fu) << 12) |
                        ((uint32_t)(sequence[2] & 0x3fu) << 6) |
                        (uint32_t)(sequence[3] & 0x3fu);
        }

        strong_boundary =
            codepoint == '\n' || codepoint == 0x3002u ||
            codepoint == 0xff01u || codepoint == 0xff1fu ||
            codepoint == '!' || codepoint == '?';
        soft_boundary =
            codepoint == 0xff0cu || codepoint == 0x3001u ||
            codepoint == 0xff1bu || codepoint == 0xff1au ||
            codepoint == ',' || codepoint == ';' || codepoint == ':';
        if (soft_boundary) {
            last_soft_end = bytes;
        }
        if (strong_boundary) {
            break;
        }
    }
    if (ferror(file)) {
        return -1;
    }
    if (characters == TTS_SAMPLE_MAX_SENTENCE_CHARS &&
        last_soft_end > 0 && last_soft_end < bytes) {
        if (fseek(file, start_offset + (long)last_soft_end, SEEK_SET) != 0) {
            return -1;
        }
        bytes = last_soft_end;
    }
    chunk[bytes] = '\0';
    *chunk_bytes = bytes;
    return bytes > 0 ? 1 : 0;
}

static int tts_sample_run(void)
{
    tts_config_t config;
    tts_params_t params;
    tts_handle_t *tts = NULL;
    void *workspace = NULL;
    size_t required_memory = 0;
    FILE *input_file = NULL;
    char input_sentence[TTS_SAMPLE_SENTENCE_BUFFER_BYTES];
    size_t input_sentence_bytes = 0;
    const char *process_text;
    size_t process_text_bytes;
    uint32_t total_blocks = 0;
    uint32_t total_frames = 0;
    uint64_t total_elapsed_us = 0;
    uint64_t process_start_us;
    uint64_t process_elapsed_us;
    int input_eof = 0;
    int input_finished = 0;
    int use_default_text = 0;
    int status = 1;

    setvbuf(stdout, NULL, _IONBF, 0);
    setvbuf(stderr, NULL, _IONBF, 0);
    memset(&g_output, 0, sizeof(g_output));
    if (tts_sample_sd_init() != IM_OK) {
        IM_LOGE("tts sample: SD card init failed");
        return 1;
    }
    (void)arch_enable_fpu();
    (void)arch_enable_ingenic_aie_vector();
    if (tnpu_init() != 0) {
        IM_LOGE("tts sample: TNPU initialization failed");
        return 1;
    }
    memset(&config, 0, sizeof(config));
    config.model_path = TTS_SAMPLE_MODEL_PATH;
    config.res_path = TTS_SAMPLE_RESOURCE_PATH;
    config.audio_format.sample_rate_hz = 16000u;
    config.audio_format.bit_depth = 16u;
    config.audio_format.channels = 1u;
    config.audio_format.frame_samples = 512u;
    config.audio_format_out = tts_sample_frame_out;
    config.audio_format_out_user_data = &g_output;
    config.cache_frame_count = TTS_SAMPLE_CACHE_FRAMES;

    tts = tts_handle_create(&config);
    if (tts == NULL || tts_get_memory_size(tts, &required_memory) != 0 ||
        required_memory == 0) {
        IM_LOGE("tts sample: handle create or memory calculation failed");
        goto cleanup;
    }
    workspace = malloc(required_memory);
    if (workspace == NULL) {
        IM_LOGE("tts sample: workspace allocation failed");
        goto cleanup;
    }

    memset(&params, 0, sizeof(params));
    params.speed = 1.0f;
    params.pitch = 1.0f;
    params.volume_dbfs = 0.0f;
    params.voice_id = 0u;
    {
        tts_meminfo_t memory_info;
        memory_info.addr = workspace;
        memory_info.size = required_memory;
        if (tts_init(tts, &memory_info, &params) != 0) {
            IM_LOGE("tts sample: init failed");
            goto cleanup;
        }
    }

    if (tts_sample_wav_start(&g_output) != 0) {
        IM_LOGE("tts sample: cannot start WAV writer for %s",
                TTS_SAMPLE_OUTPUT_PATH);
        goto cleanup;
    }
    IM_LOGI("tts sample: async WAV writer ready, queue_frames=%u",
            (unsigned)TTS_SAMPLE_WAV_QUEUE_FRAMES);
    input_file = fopen(TTS_SAMPLE_INPUT_PATH, "rb");
    use_default_text = input_file == NULL;
    for (;;) {
        int have_text = 0;

        if (input_file != NULL) {
            int chunk_status = read_sentence_chunk(
                input_file, input_sentence, sizeof(input_sentence) - 1u,
                &input_sentence_bytes, &input_eof);
            if (chunk_status < 0) {
                IM_LOGE("tts sample: input read failed");
                goto cleanup;
            }
            if (chunk_status > 0) {
                process_text = input_sentence;
                process_text_bytes = input_sentence_bytes;
                have_text = 1;
            }
            if (input_eof || chunk_status == 0) {
                fclose(input_file);
                input_file = NULL;
                input_finished = 1;
            }
        }
        if (!have_text && use_default_text) {
            use_default_text = 0;
            process_text = g_default_text;
            process_text_bytes = sizeof(g_default_text) - 1u;
            have_text = 1;
        }
        if (!have_text) {
            break;
        }

        pthread_mutex_lock(&g_output.mutex);
        g_output.expected_seq = 0;
        g_output.last_seen = 0;
        pthread_mutex_unlock(&g_output.mutex);
        process_start_us = sys_time_get_us();
        {
            int output_failed;
            int process_status =
                tts_process(tts, process_text, process_text_bytes);

            process_elapsed_us = sys_time_get_us() - process_start_us;
            total_elapsed_us += process_elapsed_us;

            pthread_mutex_lock(&g_output.mutex);
            output_failed = g_output.sequence_failed || g_output.writer_failed;
            total_frames += g_output.expected_seq;
            pthread_mutex_unlock(&g_output.mutex);
            if (process_status != 0 || output_failed ||
                (g_output.expected_seq > 0 && !g_output.last_seen)) {
                IM_LOGE("tts sample: process failed block=%u status=%d frames=%u bytes=%u",
                        (unsigned)total_blocks, process_status,
                        (unsigned)g_output.expected_seq,
                        (unsigned)g_output.data_bytes);
                goto cleanup;
            }
        }
        total_blocks++;
        if (input_finished) {
            break;
        }
    }
    IM_LOGI("tts sample: stream done segments=%u frames=%u bytes=%u elapsed_us=%llu",
            (unsigned)total_blocks, (unsigned)total_frames,
            (unsigned)g_output.data_bytes,
            (unsigned long long)total_elapsed_us);
    status = 0;

cleanup:
    if (input_file != NULL) {
        fclose(input_file);
        input_file = NULL;
    }
    if (tts != NULL) {
        (void)tts_deinit(tts);
        tts_handle_destory(tts);
    }
    if (g_output.writer_started) {
        if (tts_sample_wav_finish(&g_output) != 0) {
            IM_LOGE("tts sample: WAV save failed written=%u accepted=%u",
                    (unsigned)g_output.written_bytes,
                    (unsigned)g_output.data_bytes);
            status = 1;
        } else if (status == 0) {
            IM_LOGI("tts sample: wrote %s (%u PCM bytes)",
                    TTS_SAMPLE_OUTPUT_PATH, (unsigned)g_output.written_bytes);
        }
    }
    free(workspace);
    IM_LOGI("tts sample: worker stack min free=%u bytes",
            (unsigned)(uxTaskGetStackHighWaterMark(NULL) *
                       sizeof(StackType_t)));
    /*
     * This is a one-shot offline sample. Keep the global TNPU service alive
     * until reset; tearing it down after the Uranus libraries are unloaded
     * exposes a FreeRTOS semaphore lifecycle assert in the SDK.
     */
    return status;
}

typedef struct {
    int status;
} TtsSampleRun;

static void *tts_sample_run_thread(void *user_data)
{
    TtsSampleRun *run = (TtsSampleRun *)user_data;

    run->status = tts_sample_run();
    return NULL;
}

int main(void)
{
    pthread_attr_t attributes;
    pthread_t thread;
    TtsSampleRun run = { 1 };

    if (pthread_attr_init(&attributes) != 0) {
        IM_LOGE("tts sample: cannot initialize thread attributes");
        return 1;
    }
    if (pthread_attr_setstacksize(&attributes, TTS_SAMPLE_RUN_STACK_BYTES) !=
            0 ||
        pthread_create(&thread, &attributes, tts_sample_run_thread, &run) != 0) {
        IM_LOGE("tts sample: cannot start worker with %u byte stack",
                (unsigned)TTS_SAMPLE_RUN_STACK_BYTES);
        pthread_attr_destroy(&attributes);
        return 1;
    }
    pthread_attr_destroy(&attributes);
    if (pthread_join(thread, NULL) != 0) {
        IM_LOGE("tts sample: cannot join worker");
        return 1;
    }
    return run.status;
}
