#include <stdlib.h>
#include <malloc.h>
#include <os.h>
#include <dfs.h>
#include <dfs_fs.h>
#include <dfs_file.h>
#include <dfs_posix.h>
#include <math.h>
#include <stdbool.h>
#include <string.h>
#include "im_log.h"
#include "im_time.h"
#include "im_utils.h"
#include <ring_buffer.h>
#include "audio_kws.h"
#include "audio_run_status_ctrl.h"
#include "im_af_cap.h"
#include "im_af_player.h"
#include "kws.h"
#include "version.h"
#include "time_statistics.h"
#include "im_audio_cfg.h"
#include "tnpu_base.h"
#include "v1_cpu.h"

#define AUDIO_KWS_BUFFER_LEN (320 * 200)
#define AUDIO_KWS_ALG_SIZE 1280
#define AUDIO_KWS_PLAY_INTERVAL_TIME (1000 * 1000)

#define KWS_FILE_STORAGE_PATH "/fs/kws_model/"
#define KWS_MODEL_FILENAME "Ingenic_voice_8bit.mgk"
#define KWS_TOKEN_FILENAME "tokens.txt"

#define KWS_MODEL_PATH KWS_FILE_STORAGE_PATH KWS_MODEL_FILENAME
#define KWS_TOKEN_PATH KWS_FILE_STORAGE_PATH KWS_TOKEN_FILENAME
#define KWS_KEYWORD "小飞小飞"
#define WOZAI_WAV_PATH "/fs/audio/wozai.wav"

typedef struct {
    char *buf;
    struct ring_buffer_writer writer;
    struct ring_buffer_reader reader;
    struct mutex mutex;
} kws_buffer_t;

typedef struct {
    uint32_t bytes;
    uint32_t output_mask;
} audio_kws_frame_info_t;

typedef struct {
    int module;
    int getframe;
    int vad;
    int kws;
    int kws_all;
} im_audio_kws_time_stats_t;

static volatile audio_run_status_t kws_status = AUDIO_RUN_INIT;
static kws_buffer_t kws_buff;
static volatile bool kws_buff_initialized;
static kws_handle_t *handle_asr;
static void *g_kws_workspace = NULL;
static void *g_kws_workspace_raw = NULL; /**< Original allocation pointer for free(). */
static float g_kws_applied_threshold = -1.0f;
static uint64_t g_kws_last_hit_us = 0;
static char g_kws_buf[AUDIO_KWS_ALG_SIZE] = {0};
static int g_kws_index = 0;
static im_audio_kws_time_stats_t kws_time_stats;

static const im_audio_kws_core_ops_t *g_kws_core_ops = NULL;
static void *g_kws_core_user_data = NULL;

int im_audio_kws_core_register_ops(const im_audio_kws_core_ops_t *ops, void *user_data)
{
    if (ops == NULL) {
        return -1;
    }

    g_kws_core_ops = ops;
    g_kws_core_user_data = user_data;

    return 0;
}

int im_audio_kws_core_unregister_ops(const im_audio_kws_core_ops_t *ops)
{
    if (g_kws_core_ops != ops) {
        return -1;
    }

    g_kws_core_ops = NULL;
    g_kws_core_user_data = NULL;

    return 0;
}

int im_audio_kws_time_stats_init(void)
{
    kws_time_stats.module = im_time_stats_register_module("kws");
    kws_time_stats.getframe = im_time_stats_add_stage(kws_time_stats.module, "getframe");
    kws_time_stats.kws = im_time_stats_add_stage(kws_time_stats.module, "kws");
    kws_time_stats.kws_all = im_time_stats_add_stage(kws_time_stats.module, "kws_all");
    im_time_stats_set_stage_thresholds(kws_time_stats.getframe, 1, 2);
    im_time_stats_set_stage_thresholds(kws_time_stats.kws, 5, 20);
    im_time_stats_set_stage_thresholds(kws_time_stats.kws_all, 1, 10);

    return 0;
}

int im_audio_kws_time_stats_deinit(void)
{
    return im_time_stats_unregister_module(kws_time_stats.module);
}

static void kws_hit_callback(void *user_data, const kws_result_t *result);

/** @brief Reject initialization if the header and library versions differ.
 * @note Compare the string returned by kws_get_version() with strcmp(). */
static int im_audio_kws_check_version(void)
{
    const char *include_version = KWS_SDK_VERSION;
    const char *lib_version = kws_get_version();

    if (lib_version == NULL || strcmp(include_version, lib_version) != 0) {
        IM_LOGE("kws version mismatch: include=%s lib=%s\n",
                include_version, (lib_version != NULL) ? lib_version : "(null)");
        return -1;
    }
    return 0;
}

int im_audio_kws_init(void)
{
    kws_config_t config;
    kws_param_t param;
    kws_meminfo_t mem_info;
    size_t need = 0u;
    im_audio_cfg_t *audio_param;
    static char keyword_text[] = KWS_KEYWORD;

    if (im_audio_kws_check_version() != 0) {
        return -1;
    }

    /* libkws runs on Uranus/TNPU. Start the TNPU core via middleware before
     * creating the model; tnpu_init() is idempotent. */
    (void)arch_enable_fpu();
    (void)arch_enable_ingenic_aie_vector();
    if (tnpu_init() != 0) {
        IM_LOGE("tnpu_init failed\n");
        return -1;
    }

    memset(&config, 0, sizeof(config));
    config.model_path = KWS_MODEL_PATH;
    config.token_path = KWS_TOKEN_PATH;
    config.keyword.data = keyword_text;
    config.keyword.count = 0u; /* Let the library determine the number of parsed keywords. */
    config.audio_format.sample_rate_hz = 16000u;
    config.audio_format.bit_depth = 16u;
    config.audio_format.channels = 1u;
    config.audio_format.frame_samples = AUDIO_KWS_ALG_SIZE / 2;
    config.keyword_hit = kws_hit_callback;
    config.hit_callback_user_data = NULL;
    config.vad_assit_enable = false;

    handle_asr = kws_create(&config);
    if (handle_asr == NULL) {
        IM_LOGE("kws_create failed: %s\n", KWS_MODEL_PATH);
        return -1;
    }

    if (kws_get_memory_size(handle_asr, &need) != 0 || need == 0u) {
        IM_LOGE("kws_get_memory_size failed\n");
        kws_destroy(handle_asr);
        handle_asr = NULL;
        return -1;
    }
    IM_LOGI("kws workspace need:%u\n", (unsigned)need);

    /* The workspace must be 64-byte aligned (see kws_type.h). Round up with
     * IM_ALIGN_UP and keep the original pointer for free(). */
    g_kws_workspace_raw = malloc(need + (64u - 1u));
    if (g_kws_workspace_raw == NULL) {
        IM_LOGE("kws workspace malloc failed:%u\n", (unsigned)need);
        kws_destroy(handle_asr);
        handle_asr = NULL;
        return -1;
    }
    g_kws_workspace = (void *)IM_ALIGN_UP((uintptr_t)g_kws_workspace_raw, 64u);

    memset(&param, 0, sizeof(param));
    audio_param = im_get_audio_param();
    param.kws_threshold = audio_param->kws_threshold;
    param.vad_threshold = 0.5f;
    g_kws_applied_threshold = param.kws_threshold;

    memset(&mem_info, 0, sizeof(mem_info));
    mem_info.addr = g_kws_workspace;
    mem_info.size = need;

    if (kws_init(handle_asr, &mem_info, &param) != 0) {
        IM_LOGE("kws_init failed\n");
        free(g_kws_workspace_raw);
        g_kws_workspace_raw = NULL;
        g_kws_workspace = NULL;
        kws_destroy(handle_asr);
        handle_asr = NULL;
        return -1;
    }

    return 0;
}

static void im_kws_response_cb(im_af_player_handle_t handle,
                               im_af_player_event_t event,
                               void *user_data)
{
    (void)handle;
    IM_LOGI("kws response cb handle:%u event:%d\n", handle, event);
    if (event == IM_AF_PLAYER_EVENT_COMPLETE) {
        if (g_kws_core_ops && g_kws_core_ops->on_wakeup_response_play_end) {
            g_kws_core_ops->on_wakeup_response_play_end(g_kws_core_user_data);
        }
    }
}

/*
 * @brief Handle a keyword match synchronously from kws_process().
 */
static void kws_hit_callback(void *user_data, const kws_result_t *result)
{
    im_audio_cfg_t *audio_param;

    (void)user_data;
    if (result == NULL) {
        return;
    }

    audio_param = im_get_audio_param();
    IM_LOGI("det key word: %s, score: %.3f kws_response_enabled:%d\n",
                result->keyword, result->score, audio_param->kws_response_enabled);
    if (audio_param->kws_response_enabled) {
        im_af_player_task_cfg_t task_cfg;
        im_af_player_handle_t handle = IM_AF_PLAYER_INVALID_HANDLE;
        im_af_player_file_cfg_t file_cfg;
        int file_exist_ret;
        int open_ret;

        im_af_player_task_cfg_set_default(&task_cfg);
        task_cfg.name = "kws_response";
        task_cfg.pri = IM_AF_PLAYER_PRI_URGENT;
        task_cfg.event_cb = im_kws_response_cb;
        file_exist_ret = access(WOZAI_WAV_PATH, 0);

        im_af_player_file_cfg_set_default(&file_cfg);
        file_cfg.file_type = IM_AF_PLAYER_FILE_TYPE_WAV;
        open_ret = im_af_player_open_file(WOZAI_WAV_PATH, &file_cfg, &task_cfg,
                                          &handle);
        IM_LOGI("kws response open path:%s access_ret:%d ret:%d handle:%u\n",
                    WOZAI_WAV_PATH, file_exist_ret, open_ret, handle);
    }

    g_kws_last_hit_us = sys_time_get_us();
}

int im_audio_kws_handle(short *frame, int size)
{
    kws_frame_t kws_frame;
    im_audio_cfg_t *audio_param;
    uint64_t now;

    now = sys_time_get_us();
    if ((now - g_kws_last_hit_us) < AUDIO_KWS_PLAY_INTERVAL_TIME) {
        IM_LOGD("now:%lld old time:%lld \n", (long long)now,
                (long long)g_kws_last_hit_us);
        return 0;
    }

    if (handle_asr == NULL || frame == NULL || size != AUDIO_KWS_ALG_SIZE / 2) {
        IM_LOGE("kws frame invalid size:%d\n", size);
        return 0;
    }

    audio_param = im_get_audio_param();
    if (audio_param->kws_threshold != g_kws_applied_threshold) {
        kws_param_t param;

        memset(&param, 0, sizeof(param));
        if (kws_get_param(handle_asr, &param) == 0) {
            param.kws_threshold = audio_param->kws_threshold;
            if (kws_set_param(handle_asr, &param) == 0) {
                g_kws_applied_threshold = audio_param->kws_threshold;
                IM_LOGI("kws threshold updated:%.2f\n", audio_param->kws_threshold);
            }
        }
    }

    im_time_stats_start(kws_time_stats.kws);

    kws_frame.frame = frame;
    kws_frame.vad_info = NULL;
    if (kws_process(handle_asr, &kws_frame) != 0) {
        IM_LOGE("kws_process failed\n");
    }

    im_time_stats_end(kws_time_stats.kws);

    return 0;
}

/**
 * @brief Receive captured audio for KWS.
 * Copy the frame into the keyword detector's ring buffer.
 */
static void kws_data_cb(im_af_cap_output_t output_mask,
                        const im_af_frame_t *frame,
                        void *user_data)
{
    audio_kws_frame_info_t info;

    (void)user_data;
    if (!kws_buff_initialized) {
        return;
    }

    os_mutex_lock(&(kws_buff.mutex));
    if (kws_status != AUDIO_RUN_RUNNING || kws_buff.buf == NULL ||
        frame == NULL || frame->data == NULL || frame->bytes == 0u ||
        frame->bytes > AUDIO_KWS_BUFFER_LEN ||
        ((output_mask & (IM_AF_CAP_OUTPUT_CAP |
                         IM_AF_CAP_OUTPUT_PROCESSED_FOR_VI)) == 0u)) {
        os_mutex_unlock(&(kws_buff.mutex));
        IM_LOGD("kws not ready!!!\n");
        return;
    }

    info.bytes = frame->bytes;
    info.output_mask = (uint32_t)output_mask;
    if (ring_buffer_free_size(&(kws_buff.reader)) >= sizeof(info) + info.bytes) {
        ring_buffer_write(&(kws_buff.writer), &info, sizeof(info));
        ring_buffer_write(&(kws_buff.writer), frame->data, info.bytes);
    } else {
        IM_LOGI("kws_buf is full, capacity:%d info:%d data len:%u buf free size:%u\n",
                    AUDIO_KWS_BUFFER_LEN, (int)sizeof(info), info.bytes, ring_buffer_free_size(&(kws_buff.reader)));
    }
    os_mutex_unlock(&(kws_buff.mutex));
}

void im_kws_buffer_init(size_t capacity)
{
    if (kws_buff.buf == NULL) {
        kws_buff.buf = malloc(capacity);
        if (kws_buff.buf == NULL) {
            IM_LOGE("Failed to malloc kws_buf\n");
            return;
        }

        ring_buffer_writer_init(&(kws_buff.writer), kws_buff.buf, capacity);
        ring_buffer_reader_init(&(kws_buff.reader), &(kws_buff.writer));
        os_mutex_init(&(kws_buff.mutex));
        kws_buff_initialized = true;
    } else {
        IM_LOGE("kws_buf exists\n");
    }
}

void im_kws_buffer_release(void)
{
    char *buf;

    if (kws_buff.buf && kws_buff_initialized) {
        os_mutex_lock(&(kws_buff.mutex));
        buf = kws_buff.buf;
        kws_buff.buf = NULL;
        kws_buff_initialized = false;
        os_mutex_unlock(&(kws_buff.mutex));
        free(buf);
    } else {
        IM_LOGE("kws_buf is NULL\n");
    }
}

void im_audio_kws_process(void *arg)
{
    unsigned int bytes_read = 0u;
    char *audio_data = malloc(AUDIO_KWS_ALG_SIZE);
    audio_kws_frame_info_t info;

    (void)arg;

    if (audio_data == NULL) {
        IM_LOGE("Failed to malloc kws audio frame\n");
        goto out;
    }

    IM_LOGI("kws init begin model:%s token:%s\n", KWS_MODEL_PATH, KWS_TOKEN_PATH);
    if (im_audio_kws_init() != 0) {
        goto out;
    }

    while (kws_status == AUDIO_RUN_RUNNING) {
        os_mutex_lock(&(kws_buff.mutex));
        if (ring_buffer_used_size(&(kws_buff.reader)) < sizeof(info)) {
            os_mutex_unlock(&(kws_buff.mutex));
            usleep(1 * 1000);
            continue;
        }
        ring_buffer_read(&(kws_buff.reader), &info, sizeof(info));
        os_mutex_unlock(&(kws_buff.mutex));

        if (info.bytes == 0u || info.bytes > AUDIO_KWS_ALG_SIZE) {
            IM_LOGE("Invalid kws frame size:%u\n", info.bytes);
            continue;
        }

        im_time_stats_start(kws_time_stats.kws_all);

        im_time_stats_start(kws_time_stats.getframe);
        while (kws_status == AUDIO_RUN_RUNNING) {
            os_mutex_lock(&(kws_buff.mutex));
            if (ring_buffer_used_size(&(kws_buff.reader)) >= info.bytes) {
                bytes_read = ring_buffer_read(&(kws_buff.reader), audio_data, info.bytes);
                os_mutex_unlock(&(kws_buff.mutex));
                break;
            }
            os_mutex_unlock(&(kws_buff.mutex));
            usleep(1 * 1000);
        }
        im_time_stats_end(kws_time_stats.getframe);

        if (kws_status != AUDIO_RUN_RUNNING || bytes_read != info.bytes) {
            im_time_stats_end(kws_time_stats.kws_all);
            continue;
        }

        if ((info.output_mask & IM_AF_CAP_OUTPUT_PROCESSED_FOR_VI) != 0u &&
            info.bytes >= AUDIO_KWS_ALG_SIZE / 2u) {
            char *p = g_kws_buf + g_kws_index * (AUDIO_KWS_ALG_SIZE / 2u);
            memcpy(p, audio_data, AUDIO_KWS_ALG_SIZE / 2u);
            if (g_kws_index == 1) {
                im_audio_kws_handle((short *)g_kws_buf, AUDIO_KWS_ALG_SIZE / 2);
            }
            g_kws_index++;
            g_kws_index %= 2;
        }

        /* Forward the captured frame so the client can process it locally or send it to the cloud. */
        if ((info.output_mask & IM_AF_CAP_OUTPUT_CAP) != 0u &&
            g_kws_core_ops && g_kws_core_ops->on_audio_frame) {
            g_kws_core_ops->on_audio_frame((uint8_t *)audio_data,
                                            info.bytes,
                                            g_kws_core_user_data);
        }

        im_time_stats_end(kws_time_stats.kws_all);
    }

out:
    if (audio_data) {
        free(audio_data);
        audio_data = NULL;
    }

    im_kws_buffer_release();

    if (handle_asr != NULL) {
        (void)kws_deinit(handle_asr);
        kws_destroy(handle_asr);
        handle_asr = NULL;
    }
    if (g_kws_workspace_raw != NULL) {
        free(g_kws_workspace_raw);
        g_kws_workspace_raw = NULL;
        g_kws_workspace = NULL;
    }

    im_audio_run_status_set(&kws_status, AUDIO_RUN_INIT, AUDIO_APP_KWS_NAME);
}

int im_audio_kws_start(void)
{
    thread_ptr_t thread;

    if (kws_status != AUDIO_RUN_INIT) {
        IM_LOGI("kws already started\n");
        return -1;
    }

    im_kws_buffer_init(AUDIO_KWS_BUFFER_LEN);
    im_audio_run_status_set(&kws_status, AUDIO_RUN_RUNNING, AUDIO_APP_KWS_NAME);
    im_af_cap_subscribe(kws_data_cb, NULL);
    im_audio_kws_time_stats_init();
    thread = os_thread_create(AUDIO_APP_KWS_NAME, 20 * 1024, im_audio_kws_process, NULL);
    if (thread != NULL) {
        os_thread_detach(thread);
    }

    return 0;
}

int im_audio_kws_stop(void)
{
    if (kws_status == AUDIO_RUN_INIT) {
        return 0;
    }

    im_audio_run_status_set(&kws_status, AUDIO_RUN_STOP, AUDIO_APP_KWS_NAME);
    im_af_cap_unsubscribe(kws_data_cb, NULL);
    im_audio_run_status_wait(&kws_status, AUDIO_RUN_INIT, AUDIO_EXIT_TIMEOUT_MS, AUDIO_APP_KWS_NAME);
    im_audio_kws_time_stats_deinit();

    return 0;
}
