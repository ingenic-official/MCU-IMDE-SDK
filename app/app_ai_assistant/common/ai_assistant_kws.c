/** @file ai_assistant_kws.c
 * @brief Local wake-word detection, capture subscription, and prompt playback.
 */
#include <errno.h>
#include <stdlib.h>
#include <stdbool.h>
#include <os.h>
#include <dfs_posix.h>
#include <string.h>
#include "im_log.h"
#include "im_time.h"
#include "im_utils.h"
#include <ring_buffer.h>
#include "internal/ai_assistant_kws.h"
#include "im_af_cap.h"
#include "im_af_player.h"
#include "kws.h"
#include "version.h"
#include "time_statistics.h"
#include "json_utils.h"
#include "tnpu_base.h"
#include "v1_cpu.h"

/** Load the local wake-word model and configuration from application resources. */
#define VA_KWS_TASK_NAME "va_kws"
#define VA_KWS_STOP_TIMEOUT_MS 2000U
#define VA_KWS_BUFFER_LEN (320 * 200)
#define VA_KWS_ALG_SIZE 1280
#define VA_KWS_PLAY_INTERVAL_TIME (1000 * 1000)

#define KWS_FILE_STORAGE_PATH "/fs/kws_model/"
#define KWS_MODEL_FILENAME "Ingenic_voice_8bit.mgk"
#define KWS_TOKEN_FILENAME "tokens.txt"

#define KWS_MODEL_PATH KWS_FILE_STORAGE_PATH KWS_MODEL_FILENAME
#define KWS_TOKEN_PATH KWS_FILE_STORAGE_PATH KWS_TOKEN_FILENAME
#define KWS_KEYWORD "小飞小飞"
#define VA_KWS_SETTINGS_PATH "/fs/ai_assistant/kws.json"
#define VA_KWS_RESPONSE_PATH "/fs/ai_assistant/wozai.wav"

typedef struct {
    char *buf;
    struct ring_buffer_writer writer;
    struct ring_buffer_reader reader;
    struct mutex mutex;
} kws_buffer_t;

typedef struct {
    uint32_t bytes;
    uint32_t output_mask;
} va_kws_frame_info_t;

typedef struct {
    int module;
    int getframe;
    int kws;
    int kws_all;
} im_va_kws_time_stats_t;

typedef enum {
    VA_KWS_IDLE = 0,
    VA_KWS_RUNNING,
    VA_KWS_STOPPING,
} va_kws_state_t;

static va_kws_state_t kws_status;

static va_kws_state_t va_kws_get_state(void)
{
    return __atomic_load_n(&kws_status, __ATOMIC_ACQUIRE);
}

static void va_kws_set_state(va_kws_state_t state)
{
    __atomic_store_n(&kws_status, state, __ATOMIC_RELEASE);
}

/** Serialize capture subscription with startup timeout and shutdown. */
static DEFINE_MUTEX(g_kws_lifecycle_lock);
static int g_kws_start_result;
static bool g_kws_subscribed;
/** Keep the buffer lock available for capture callbacks dispatched before unsubscription. */
static kws_buffer_t kws_buff = { .mutex = __MUTEX_INITIALIZER(kws_buff.mutex) };
static volatile bool kws_buff_initialized;
static kws_handle_t *handle_asr;
static void *g_kws_workspace = NULL;
static void *g_kws_workspace_raw = NULL; /**< Original allocation pointer used to release the aligned workspace. */
static bool g_kws_response_enabled;
static uint64_t g_kws_last_hit_us = 0;
static char g_kws_buf[VA_KWS_ALG_SIZE] = {0};
static int g_kws_index = 0;
static im_va_kws_time_stats_t kws_time_stats;

static DEFINE_MUTEX(g_kws_ops_lock);

static void va_kws_load_settings(kws_param_t *param)
{
    cJSON *root = json_load(VA_KWS_SETTINGS_PATH);
    const cJSON *item = cJSON_GetObjectItem(root, "kws_threshold");

    param->kws_threshold = 0.5f;
    param->vad_threshold = 0.5f;
    g_kws_response_enabled = true;
    if (cJSON_IsNumber(item) && item->valuedouble >= 0.0 && item->valuedouble <= 1.0) {
        param->kws_threshold = (float)item->valuedouble;
    }
    item = cJSON_GetObjectItem(root, "kws_response_enabled");
    if (cJSON_IsNumber(item)) {
        g_kws_response_enabled = item->valueint != 0;
    }
    json_release(root);
}

static const ai_assistant_kws_core_ops_t *g_kws_callbacks = NULL;
static void *g_kws_core_user_data = NULL;

static const ai_assistant_kws_core_ops_t *im_va_kws_get_ops(void **user_data)
{
    const ai_assistant_kws_core_ops_t *ops;

    os_mutex_lock(&g_kws_ops_lock);
    ops = g_kws_callbacks;
    *user_data = g_kws_core_user_data;
    os_mutex_unlock(&g_kws_ops_lock);
    return ops;
}

void im_va_kws_set_callbacks(const ai_assistant_kws_core_ops_t *callbacks, void *user_data)
{
    os_mutex_lock(&g_kws_ops_lock);
    g_kws_callbacks = callbacks;
    g_kws_core_user_data = user_data;
    os_mutex_unlock(&g_kws_ops_lock);
}

static int im_va_kws_time_stats_init(void)
{
    kws_time_stats.module = im_time_stats_register_module("va_kws");
    kws_time_stats.getframe = im_time_stats_add_stage(kws_time_stats.module, "getframe");
    kws_time_stats.kws = im_time_stats_add_stage(kws_time_stats.module, "kws");
    kws_time_stats.kws_all = im_time_stats_add_stage(kws_time_stats.module, "kws_all");
    im_time_stats_set_stage_thresholds(kws_time_stats.getframe, 1, 2);
    im_time_stats_set_stage_thresholds(kws_time_stats.kws, 5, 20);
    im_time_stats_set_stage_thresholds(kws_time_stats.kws_all, 1, 10);

    return 0;
}

static int im_va_kws_time_stats_deinit(void)
{
    return im_time_stats_unregister_module(kws_time_stats.module);
}

static void kws_hit_callback(void *user_data, const kws_result_t *result);

/** @brief Verify that the library and header report the same KWS SDK version. */
static int im_va_kws_check_version(void)
{
    const char *include_version = KWS_SDK_VERSION;
    const char *lib_version = kws_get_version();

    if (lib_version == NULL) {
        IM_LOGE("va kws: missing library version");
        return -1;
    }
    if (strcmp(include_version, lib_version) != 0) {
        IM_LOGE("va kws version mismatch: include=%s lib=%s", include_version, lib_version);
        return -1;
    }
    return 0;
}

static int im_va_kws_init(void)
{
    kws_config_t config;
    kws_param_t param;
    kws_meminfo_t mem_info;
    size_t need = 0u;
    static char keyword_text[] = KWS_KEYWORD;

    if (im_va_kws_check_version() != 0) {
        return -1;
    }

    /**
     * Enable floating-point and AIE vector support for the KWS task, then initialize
     * the TNPU before creating the model.
     */
    (void)arch_enable_fpu();
    (void)arch_enable_ingenic_aie_vector();
    if (tnpu_init() != 0) {
        IM_LOGE("tnpu_init failed");
        return -1;
    }

    memset(&config, 0, sizeof(config));
    config.model_path = KWS_MODEL_PATH;
    config.token_path = KWS_TOKEN_PATH;
    config.keyword.data = keyword_text;
    config.keyword.count = 0u; /**< 0: the library determines the number of keywords from the input. */
    config.audio_format.sample_rate_hz = 16000u;
    config.audio_format.bit_depth = 16u;
    config.audio_format.channels = 1u;
    config.audio_format.frame_samples = VA_KWS_ALG_SIZE / 2;
    config.keyword_hit = kws_hit_callback;
    config.hit_callback_user_data = NULL;
    config.vad_assit_enable = false;

    handle_asr = kws_create(&config);
    if (handle_asr == NULL) {
        IM_LOGE("kws_create failed: %s", KWS_MODEL_PATH);
        return -1;
    }

    if (kws_get_memory_size(handle_asr, &need) != 0 || need == 0u) {
        IM_LOGE("kws_get_memory_size failed");
        kws_destroy(handle_asr);
        handle_asr = NULL;
        return -1;
    }
    IM_LOGI("kws workspace need:%u", (unsigned)need);

    /** The workspace requires 64-byte alignment. Keep the allocation pointer for free(). */
    g_kws_workspace_raw = malloc(need + (64u - 1u));
    if (g_kws_workspace_raw == NULL) {
        IM_LOGE("kws workspace malloc failed:%u", (unsigned)need);
        kws_destroy(handle_asr);
        handle_asr = NULL;
        return -1;
    }
    g_kws_workspace = (void *)IM_ALIGN_UP((uintptr_t)g_kws_workspace_raw, 64u);

    memset(&param, 0, sizeof(param));
    va_kws_load_settings(&param);

    memset(&mem_info, 0, sizeof(mem_info));
    mem_info.addr = g_kws_workspace;
    mem_info.size = need;

    if (kws_init(handle_asr, &mem_info, &param) != 0) {
        IM_LOGE("kws_init failed");
        free(g_kws_workspace_raw);
        g_kws_workspace_raw = NULL;
        g_kws_workspace = NULL;
        kws_destroy(handle_asr);
        handle_asr = NULL;
        return -1;
    }

    return 0;
}

static void va_kws_notify_wakeup(void)
{
    void *backend_user;
    const ai_assistant_kws_core_ops_t *ops;

    if (va_kws_get_state() != VA_KWS_RUNNING) {
        return;
    }
    ops = im_va_kws_get_ops(&backend_user);
    if (ops != NULL && ops->on_wakeup_response_play_end != NULL) {
        ops->on_wakeup_response_play_end(backend_user);
    }
}

static void im_kws_response_cb(im_af_player_handle_t handle,
                               im_af_player_event_t event,
                               void *user_data)
{
    (void)handle;
    (void)user_data;
    if (event == IM_AF_PLAYER_EVENT_COMPLETE || event == IM_AF_PLAYER_EVENT_ERROR) {
        va_kws_notify_wakeup();
    }
}

/** @brief Handle a keyword match synchronously from kws_process(). */
static void kws_hit_callback(void *user_data, const kws_result_t *result)
{
    (void)user_data;
    if (result == NULL) {
        return;
    }

    g_kws_last_hit_us = sys_time_get_us();
    IM_LOGI("det key word: %s, score: %.3f kws_response_enabled:%d",
            result->keyword, result->score, g_kws_response_enabled);
    if (g_kws_response_enabled) {
        im_af_player_task_cfg_t task_cfg;
        im_af_player_handle_t handle = IM_AF_PLAYER_INVALID_HANDLE;
        im_af_player_file_cfg_t file_cfg;
        int ret;

        im_af_player_task_cfg_set_default(&task_cfg);
        task_cfg.name = "kws_response";
        task_cfg.pri = IM_AF_PLAYER_PRI_URGENT;
        task_cfg.event_cb = im_kws_response_cb;

        im_af_player_file_cfg_set_default(&file_cfg);
        file_cfg.file_type = IM_AF_PLAYER_FILE_TYPE_WAV;
        ret = im_af_player_open_file(VA_KWS_RESPONSE_PATH, &file_cfg, &task_cfg, &handle);
        if (ret == IM_AF_OK) {
            return;
        }
        IM_LOGW("kws response open failed: %s, ret=%d", VA_KWS_RESPONSE_PATH, ret);
    }

    /** Notify the backend when wake-up completes, even without a prompt. */
    va_kws_notify_wakeup();
}

static int im_va_kws_handle(short *frame, int size)
{
    kws_frame_t kws_frame;
    uint64_t now;

    now = sys_time_get_us();
    if ((now - g_kws_last_hit_us) < VA_KWS_PLAY_INTERVAL_TIME) {
        IM_LOGD("now:%lld old time:%lld ", (long long)now,
                (long long)g_kws_last_hit_us);
        return 0;
    }

    if (handle_asr == NULL || frame == NULL || size != VA_KWS_ALG_SIZE / 2) {
        IM_LOGE("kws frame invalid size:%d", size);
        return 0;
    }

    im_time_stats_start(kws_time_stats.kws);

    kws_frame.frame = frame;
    kws_frame.vad_info = NULL;
    if (kws_process(handle_asr, &kws_frame) != 0) {
        IM_LOGE("kws_process failed");
    }

    im_time_stats_end(kws_time_stats.kws);

    return 0;
}

/** @brief Copy a captured audio frame into the KWS ring buffer. */
static void kws_data_cb(im_af_cap_output_t output_mask,
                        const im_af_frame_t *frame,
                        void *user_data)
{
    va_kws_frame_info_t info;

    (void)user_data;
    os_mutex_lock(&(kws_buff.mutex));
    if (!kws_buff_initialized || va_kws_get_state() != VA_KWS_RUNNING || kws_buff.buf == NULL ||
        frame == NULL || frame->data == NULL || frame->bytes == 0u ||
        frame->bytes > VA_KWS_BUFFER_LEN ||
        ((output_mask & (IM_AF_CAP_OUTPUT_CAP |
                         IM_AF_CAP_OUTPUT_PROCESSED_FOR_VI)) == 0u)) {
        os_mutex_unlock(&(kws_buff.mutex));
        IM_LOGD("kws not ready!!!");
        return;
    }

    info.bytes = frame->bytes;
    info.output_mask = (uint32_t)output_mask;
    if (ring_buffer_free_size(&(kws_buff.reader)) >= sizeof(info) + info.bytes) {
        ring_buffer_write(&(kws_buff.writer), &info, sizeof(info));
        ring_buffer_write(&(kws_buff.writer), frame->data, info.bytes);
    } else {
        IM_LOGI("kws_buf is full, capacity:%d info:%d data len:%lu buf free size:%u",
                VA_KWS_BUFFER_LEN, (int)sizeof(info), (unsigned long)info.bytes,
                ring_buffer_free_size(&(kws_buff.reader)));
    }
    os_mutex_unlock(&(kws_buff.mutex));
}

static void va_kws_buffer_init(size_t capacity)
{
    os_mutex_lock(&kws_buff.mutex);
    if (kws_buff.buf == NULL) {
        kws_buff.buf = malloc(capacity);
        if (kws_buff.buf == NULL) {
            IM_LOGE("Failed to malloc kws_buf");
            os_mutex_unlock(&kws_buff.mutex);
            return;
        }

        ring_buffer_writer_init(&(kws_buff.writer), kws_buff.buf, capacity);
        ring_buffer_reader_init(&(kws_buff.reader), &(kws_buff.writer));
        kws_buff_initialized = true;
    } else {
        IM_LOGE("kws_buf exists");
    }
    os_mutex_unlock(&kws_buff.mutex);
}

static void va_kws_buffer_release(void)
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
        IM_LOGE("kws_buf is NULL");
    }
}

static void im_va_kws_process(void *arg)
{
    unsigned int bytes_read = 0u;
    char *audio_data;
    va_kws_frame_info_t info;
    int ret = -ENOMEM;

    (void)arg;
    /** Shutdown waits for the run state to change rather than joining the task. */
    os_thread_detach(NULL);

    audio_data = malloc(VA_KWS_ALG_SIZE);
    if (audio_data == NULL) {
        IM_LOGE("Failed to malloc kws audio frame");
        goto out;
    }

    IM_LOGI("kws init begin model:%s token:%s", KWS_MODEL_PATH, KWS_TOKEN_PATH);
    ret = im_va_kws_init();
    if (ret != 0) {
        goto out;
    }

    os_mutex_lock(&g_kws_lifecycle_lock);
    ret = -ECANCELED;
    if (va_kws_get_state() == VA_KWS_RUNNING) {
        ret = im_af_cap_subscribe(kws_data_cb, NULL);
        if (ret == IM_AF_OK) {
            g_kws_subscribed = true;
            g_kws_start_result = 0;
        }
    }
    os_mutex_unlock(&g_kws_lifecycle_lock);
    if (ret != IM_AF_OK) {
        goto out;
    }

    while (va_kws_get_state() == VA_KWS_RUNNING) {
        os_mutex_lock(&(kws_buff.mutex));
        if (ring_buffer_used_size(&(kws_buff.reader)) < sizeof(info)) {
            os_mutex_unlock(&(kws_buff.mutex));
            usleep(1 * 1000);
            continue;
        }
        ring_buffer_read(&(kws_buff.reader), &info, sizeof(info));
        os_mutex_unlock(&(kws_buff.mutex));

        if (info.bytes == 0u || info.bytes > VA_KWS_ALG_SIZE) {
            IM_LOGE("Invalid kws frame size:%lu", (unsigned long)info.bytes);
            continue;
        }

        im_time_stats_start(kws_time_stats.kws_all);

        im_time_stats_start(kws_time_stats.getframe);
        while (va_kws_get_state() == VA_KWS_RUNNING) {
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

        if (va_kws_get_state() != VA_KWS_RUNNING || bytes_read != info.bytes) {
            im_time_stats_end(kws_time_stats.kws_all);
            continue;
        }

        if ((info.output_mask & IM_AF_CAP_OUTPUT_PROCESSED_FOR_VI) != 0u &&
            info.bytes >= VA_KWS_ALG_SIZE / 2u) {
            char *p = g_kws_buf + g_kws_index * (VA_KWS_ALG_SIZE / 2u);
            memcpy(p, audio_data, VA_KWS_ALG_SIZE / 2u);
            if (g_kws_index == 1) {
                im_va_kws_handle((short *)g_kws_buf, VA_KWS_ALG_SIZE / 2);
            }
            g_kws_index++;
            g_kws_index %= 2;
        }

        /** Forward raw microphone frames to the registered application callback. */
        if ((info.output_mask & IM_AF_CAP_OUTPUT_CAP) != 0u) {
            void *backend_user;
            const ai_assistant_kws_core_ops_t *ops = im_va_kws_get_ops(&backend_user);

            if (ops != NULL && ops->on_audio_frame != NULL) {
                ops->on_audio_frame((uint8_t *)audio_data, info.bytes, backend_user);
            }
        }

        im_time_stats_end(kws_time_stats.kws_all);
    }

out:
    if (audio_data) {
        free(audio_data);
        audio_data = NULL;
    }

    va_kws_buffer_release();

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

    im_va_kws_time_stats_deinit();
    os_mutex_lock(&g_kws_lifecycle_lock);
    if (g_kws_start_result == -EINPROGRESS) {
        g_kws_start_result = ret;
    }
    va_kws_set_state(VA_KWS_IDLE);
    os_mutex_unlock(&g_kws_lifecycle_lock);
}

int im_va_kws_start(unsigned int timeout_ms)
{
    uint64_t start_us;
    int ret;

    os_mutex_lock(&g_kws_lifecycle_lock);
    if (va_kws_get_state() != VA_KWS_IDLE) {
        os_mutex_unlock(&g_kws_lifecycle_lock);
        return -EBUSY;
    }

    va_kws_buffer_init(VA_KWS_BUFFER_LEN);
    if (!kws_buff_initialized) {
        os_mutex_unlock(&g_kws_lifecycle_lock);
        return -ENOMEM;
    }
    g_kws_start_result = -EINPROGRESS;
    g_kws_index = 0;
    g_kws_last_hit_us = 0;
    va_kws_set_state(VA_KWS_RUNNING);
    im_va_kws_time_stats_init();
    if (os_thread_create(VA_KWS_TASK_NAME, 20 * 1024, im_va_kws_process, NULL) == NULL) {
        im_va_kws_time_stats_deinit();
        va_kws_buffer_release();
        va_kws_set_state(VA_KWS_IDLE);
        g_kws_start_result = -ENOMEM;
        os_mutex_unlock(&g_kws_lifecycle_lock);
        return -ENOMEM;
    }
    os_mutex_unlock(&g_kws_lifecycle_lock);

    start_us = sys_time_get_us();
    for (;;) {
        os_mutex_lock(&g_kws_lifecycle_lock);
        ret = g_kws_start_result;
        if (ret == -EINPROGRESS &&
            sys_time_get_us() - start_us >= (uint64_t)timeout_ms * 1000U) {
            /** On timeout, prevent capture subscription and let the worker release the model. */
            va_kws_set_state(VA_KWS_STOPPING);
            ret = -ETIMEDOUT;
            g_kws_start_result = ret;
        }
        os_mutex_unlock(&g_kws_lifecycle_lock);
        if (ret != -EINPROGRESS) {
            return ret;
        }
        os_msleep(5);
    }
}

int im_va_kws_stop(void)
{
    os_mutex_lock(&g_kws_lifecycle_lock);
    if (va_kws_get_state() == VA_KWS_IDLE) {
        os_mutex_unlock(&g_kws_lifecycle_lock);
        return 0;
    }

    va_kws_set_state(VA_KWS_STOPPING);
    if (g_kws_subscribed) {
        im_af_cap_unsubscribe(kws_data_cb, NULL);
        g_kws_subscribed = false;
    }
    os_mutex_unlock(&g_kws_lifecycle_lock);
    const uint64_t start_us = sys_time_get_us();
    while (va_kws_get_state() != VA_KWS_IDLE) {
        if (sys_time_get_us() - start_us >= VA_KWS_STOP_TIMEOUT_MS * 1000ULL) {
            return -ETIMEDOUT;
        }
        os_msleep(5);
    }
    return 0;
}
