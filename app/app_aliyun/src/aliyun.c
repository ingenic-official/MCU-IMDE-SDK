#include "im_config.h"

#include "im_net_wifi_service.h"
#include <math.h>
#include <stdint.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>      /* free(): release method declared for the HMI text payloads */
#include <unistd.h>
#include "im_log.h"
#include "os/thread.h"
#include "aliyun.h"
#include "aliyun_config.h"
#include "hmi_service.h"
#include "c_mmi.h"
#include "c_player.h"
#include "c_mmi_msg.h"
#include <inttypes.h>
#include <systick.h>
#include "audio_kws.h"
#include "im_af_player.h"
#include "im_error.h"
#include "json_utils.h"
#include "hal_util_mutex.h"
#include "hal_recorder.h"
#include "aliyun_url_audio_service.h"
#include "app_module.h"
#include "mbedtls/version.h"
#include "mbedtls/entropy_poll.h"

/** @brief Runtime states of the Aliyun application thread. */
typedef enum {
    IM_ALIYUN_INIT = 0,
    IM_ALIYUN_STOP,
    IM_ALIYUN_RUNNING,
    IM_ALIYUN_PAUSE,
} im_aliyun_state_t;

/** @brief Minimum interval, in milliseconds, between partial LLM text updates to the UI. */
#define IM_ALI_LLM_UPDATE_INTERVAL 200
/** @brief Maximum wait for cloud TTS to start after deferring URL playback, in milliseconds. */
#define ALIYUN_URL_WAIT_TTS_TIMEOUT_MS 2000
/** @brief Polling interval for the Aliyun maintenance thread, in milliseconds. */
#define ALIYUN_THREAD_POLL_INTERVAL_MS 100
/** @brief Reconnection threshold, measured in polls while disconnected. */
#define ALIYUN_RECONNECT_CNT 50

static int g_llm_text_cnt = 0;
static int64_t g_llm_text_last_update = 0;
static int g_ali_run_status = IM_ALIYUN_INIT;
static bool g_aliyun_config_valid = false;
static bool g_aliyun_runtime_started = false;
static aliyun_private_config_t g_aliyun_cfg = { 0 };

/** @brief Synchronization state shared by voice dialog and URL playback. */
typedef struct {
    util_mutex_t *lock;
    bool dialog_blocked;
    bool delayed_url_pending;
    bool cloud_tts_end_seen;
    bool local_tts_started;
    bool local_tts_completed;
    bool wait_tts_timeout_armed;
    uint64_t wait_tts_deadline_ms;
} aliyun_dialog_sync_t;

static aliyun_dialog_sync_t g_aliyun_dialog_sync = { 0 };

static void aliyun_kws_on_wakeup_response_play_end(void *user_data);
static void aliyun_kws_on_audio_frame(uint8_t *frame, int size, void *user_data);
static void aliyun_on_local_tts_event(hal_player_tts_event_t event, void *user_data);

static im_audio_kws_core_ops_t g_aliyun_kws_ops = {
    .on_wakeup_response_play_end = aliyun_kws_on_wakeup_response_play_end,
    .on_audio_frame              = aliyun_kws_on_audio_frame,
};

static void aliyun_kws_on_wakeup_response_play_end(void *user_data)
{
    if (im_aliyun_cloud_get_status() == ALI_CLOUD_CONNECTED) {
        aliyun_url_audio_service_on_kws_interrupt();
        hal_player_interrupt();
        IM_LOGI("[aliyun_kws] start speech after kws\n");
        im_ali_start_speech();
    } else {
        IM_LOGI("[aliyun_kws] ali_cloud disconnected !\n");
    }
}

static void aliyun_kws_on_audio_frame(uint8_t *frame, int size, void *user_data)
{
    if (im_aliyun_cloud_get_status() != ALI_CLOUD_CONNECTED) {
        return;
    }

    hal_put_recorder_data(frame, size);
}

static void aliyun_dialog_lock(void)
{
    if (g_aliyun_dialog_sync.lock) {
        util_mutex_lock(g_aliyun_dialog_sync.lock, MUTEX_WAIT_FOREVER);
    }
}

static void aliyun_dialog_unlock(void)
{
    if (g_aliyun_dialog_sync.lock) {
        util_mutex_unlock(g_aliyun_dialog_sync.lock);
    }
}

static void aliyun_dialog_reset_tts_state_locked(void)
{
    g_aliyun_dialog_sync.cloud_tts_end_seen = false;
    g_aliyun_dialog_sync.local_tts_started = false;
    g_aliyun_dialog_sync.local_tts_completed = false;
    g_aliyun_dialog_sync.wait_tts_timeout_armed = false;
    g_aliyun_dialog_sync.wait_tts_deadline_ms = 0;
}

static void aliyun_dialog_finish(bool cancel_pending, const char *reason)
{
    bool do_stop;
    bool do_unblock;

    aliyun_dialog_lock();
    do_stop = cancel_pending && g_aliyun_dialog_sync.delayed_url_pending;
    do_unblock = g_aliyun_dialog_sync.dialog_blocked;
    g_aliyun_dialog_sync.dialog_blocked = false;
    g_aliyun_dialog_sync.delayed_url_pending = false;
    aliyun_dialog_reset_tts_state_locked();
    aliyun_dialog_unlock();

    if (do_stop) {
        aliyun_url_audio_service_stop();
    }
    if (do_unblock) {
        aliyun_url_audio_service_unblock_dialog();
    }
    IM_LOGI(
                "[aliyun_url] dialog finish reason:%s stop:%d unblock:%d\n",
                reason,
                do_stop ? 1 : 0,
                do_unblock ? 1 : 0);
}

static bool aliyun_should_delay_url_start(void)
{
    mmi_info_t *mmi_info = c_mmi_get_info();
    bool delay = false;
    uint8_t state = C_MMI_STATE_NO_INIT;

    aliyun_dialog_lock();
    delay = g_aliyun_dialog_sync.dialog_blocked ||
            (g_aliyun_dialog_sync.local_tts_started &&
             !g_aliyun_dialog_sync.local_tts_completed);
    aliyun_dialog_unlock();
    if (delay) {
        return true;
    }

    if (mmi_info != NULL) {
        state = mmi_info->state;
    }

    switch (state) {
        case C_MMI_STATE_WAIT_THINK:
        case C_MMI_STATE_THINKING:
        case C_MMI_STATE_RESPONDING:
        case C_MMI_STATE_PLAYING:
            return true;
        default:
            return false;
    }
}

static void aliyun_dialog_check_wait_tts_timeout(void)
{
    bool should_finish = false;
    uint64_t now_ms = systick_get_time_ms();

    aliyun_dialog_lock();
    if (g_aliyun_dialog_sync.wait_tts_timeout_armed &&
        g_aliyun_dialog_sync.dialog_blocked &&
        g_aliyun_dialog_sync.delayed_url_pending &&
        !g_aliyun_dialog_sync.cloud_tts_end_seen &&
        !g_aliyun_dialog_sync.local_tts_started &&
        now_ms >= g_aliyun_dialog_sync.wait_tts_deadline_ms) {
        g_aliyun_dialog_sync.wait_tts_timeout_armed = false;
        g_aliyun_dialog_sync.wait_tts_deadline_ms = 0;
        should_finish = true;
    }
    aliyun_dialog_unlock();

    if (should_finish) {
        IM_LOGI(
                    "[aliyun_url] wait tts timeout, release pending url\n");
        aliyun_dialog_finish(false, "wait_tts_timeout");
    }
}

static void aliyun_on_local_tts_event(hal_player_tts_event_t event, void *user_data)
{
    bool should_finish = false;
    bool cancel_pending = false;

    (void)user_data;

    switch (event) {
        case HAL_PLAYER_TTS_EVENT_START:
            aliyun_dialog_lock();
            g_aliyun_dialog_sync.local_tts_started = true;
            g_aliyun_dialog_sync.local_tts_completed = false;
            aliyun_dialog_unlock();
            IM_LOGI("[aliyun_tts] local playback start\n");
            break;
        case HAL_PLAYER_TTS_EVENT_COMPLETE:
            aliyun_dialog_lock();
            if (g_aliyun_dialog_sync.local_tts_started) {
                g_aliyun_dialog_sync.local_tts_completed = true;
                should_finish = g_aliyun_dialog_sync.dialog_blocked &&
                                g_aliyun_dialog_sync.cloud_tts_end_seen;
            }
            aliyun_dialog_unlock();
            IM_LOGI(
                        "[aliyun_tts] local playback complete finish:%d\n",
                        should_finish ? 1 : 0);
            if (should_finish) {
                aliyun_dialog_finish(false, "local_tts_complete");
            }
            break;
        case HAL_PLAYER_TTS_EVENT_ABORT:
            aliyun_dialog_lock();
            if (g_aliyun_dialog_sync.local_tts_started) {
                cancel_pending = g_aliyun_dialog_sync.delayed_url_pending &&
                                 !g_aliyun_dialog_sync.cloud_tts_end_seen;
                should_finish = g_aliyun_dialog_sync.dialog_blocked ||
                                cancel_pending;
            }
            aliyun_dialog_unlock();
            IM_LOGI(
                        "[aliyun_tts] local playback abort finish:%d cancel:%d\n",
                        should_finish ? 1 : 0,
                        cancel_pending ? 1 : 0);
            if (should_finish) {
                aliyun_dialog_finish(cancel_pending, "local_tts_abort");
            }
            break;
        default:
            break;
    }
}

/* Stop any conflicting audio before starting a new voice interaction. */
void im_ali_start_speech(void)
{
    // Reserved call: c_mmi_agent_takeover(0);
    aliyun_dialog_finish(true, "speech_restart");
    app_mmi_stop();
    c_player_stop();
    c_mmi_speech_start();

    return;
}

/* Submit URL audio and defer playback if the dialog holds audio focus. */
int im_aliyun_play_url(const char *url)
{
    int ret;
    bool delayed = false;

    if (aliyun_should_delay_url_start()) {
        uint64_t now_ms = systick_get_time_ms();

        aliyun_dialog_lock();
        g_aliyun_dialog_sync.dialog_blocked = true;
        g_aliyun_dialog_sync.delayed_url_pending = true;
        g_aliyun_dialog_sync.wait_tts_timeout_armed = true;
        g_aliyun_dialog_sync.wait_tts_deadline_ms =
            now_ms + ALIYUN_URL_WAIT_TTS_TIMEOUT_MS;
        aliyun_dialog_unlock();
        IM_LOGI(
                    "[aliyun_url] delay url until local tts drain timeout:%dms\n",
                    ALIYUN_URL_WAIT_TTS_TIMEOUT_MS);
        aliyun_url_audio_service_block_dialog();
        delayed = true;
    }

    ret = aliyun_url_audio_service_submit(url,
                                          ALIYUN_URL_AUDIO_SCENE_MUSIC,
                                          ALIYUN_URL_AUDIO_INTERRUPT_STOP);
    if (ret != 0 && delayed) {
        aliyun_dialog_finish(true, "url_submit_failed");
    }

    return ret;
}

/* Stop the URL audio request managed by the application layer. */
int im_aliyun_stop_url_audio(void)
{
    return aliyun_url_audio_service_stop();
}

#define ALIYUN_VOLUME_JSON_PATH "/fs/system/volume.json"
#define ALIYUN_VOLUME_MAX_PERCENT 150

/* Cloud requests for relative volume changes use the saved playback volume as their baseline. */
int im_aliyun_get_play_volume(void)
{
    cJSON *root = json_load(ALIYUN_VOLUME_JSON_PATH);
    const cJSON *item;
    int vol;

    if (root == NULL) {
        return -1;
    }
    item = cJSON_GetObjectItem(cJSON_GetObjectItem(root, "audio"), "volume_out");
    vol = cJSON_IsNumber(item) ? item->valueint : 100;
    if (vol < 0) {
        vol = 0;
    } else if (vol > ALIYUN_VOLUME_MAX_PERCENT) {
        vol = ALIYUN_VOLUME_MAX_PERCENT;
    }
    json_release(root);
    return vol;
}

static int aliyun_save_play_volume(int vol)
{
    cJSON *root = json_load(ALIYUN_VOLUME_JSON_PATH);
    cJSON *audio;
    int ret = IM_ERR_NO_MEMORY;

    if (root == NULL) {
        return ret;
    }
    audio = cJSON_GetObjectItem(root, "audio");
    if (!cJSON_IsObject(audio)) {
        cJSON_DeleteItemFromObject(root, "audio");
        audio = cJSON_AddObjectToObject(root, "audio");
    }
    if (audio != NULL) {
        cJSON_DeleteItemFromObject(audio, "volume_out");
        if (cJSON_AddNumberToObject(audio, "volume_out", vol) != NULL) {
            ret = json_save(ALIYUN_VOLUME_JSON_PATH, root) == 0 ? IM_OK : IM_ERR_IO;
        }
    }
    json_release(root);
    return ret;
}

int im_aliyun_set_play_volume(int vol)
{
    int ret;

    if (vol < 0) {
        vol = 0;
    }
    if (vol > ALIYUN_VOLUME_MAX_PERCENT) {
        vol = ALIYUN_VOLUME_MAX_PERCENT;
    }
    ret = im_af_player_set_volume((uint32_t)vol);
    if (ret != IM_AF_OK) {
        return ret;
    }
    return aliyun_save_play_volume(vol);
}

/** @brief Convert MMI events into UI messages and coordinate URL playback with TTS. */
int im_aliyun_event_handle(int cmd, void* data, int len)
{
    int ret = 0;
    im_hmi_msg_t msg;
    memset(&msg, 0, sizeof(im_hmi_msg_t));
    msg.msg_type = IM_HMI_CMD_AUDIO;
    /* The text payloads below are malloc'ed here, so HMI is told to release them with
     * free() after the UI handler returns (or when the queue send fails). The UI handler
     * no longer frees them: exactly one side owns a payload. */
    msg.free_cb = free;

    switch (cmd) {
        case C_MMI_EVENT_SPEECH_PREPARE:
            msg.cmd = ALI_CMD_SPEECH_PREPARE;
            msg.data = NULL;
            msg.len = 0;
            ret = im_send_message_to_ui(msg);
            break;
        case C_MMI_EVENT_SPEECH_START:
            break;
        case C_MMI_EVENT_ASR_START: {
                IM_LOGD("C_MMI_EVENT_ASR_START\n");
                msg.cmd = ALI_CMD_ASR_START;
                if (len > 0)
                {
                    msg.data = malloc(len + 1);
                    memset(msg.data, 0, len + 1);
                    memcpy(msg.data, data, len);
                    msg.len = len;
                } else {
                    msg.data = NULL;
                    msg.len = 0;
                }
                ret = im_send_message_to_ui(msg);
                break;
            }
        case C_MMI_EVENT_ASR_INCOMPLETE: {
                IM_LOGD("C_MMI_EVENT_ASR_INCOMPLETE\n");
                msg.cmd = ALI_CMD_ASR_INCOMPLETE;
                if (len > 0)
                {
                    msg.data = malloc(len + 1);
                    memset(msg.data, 0, len + 1);
                    memcpy(msg.data, data, len);
                    msg.len = len;
                } else {
                    msg.data = NULL;
                    msg.len = 0;
                }
                ret = im_send_message_to_ui(msg);
                break;
            }
        case C_MMI_EVENT_ASR_COMPLETE: {
                IM_LOGD("C_MMI_EVENT_ASR_COMPLETE, data:%s\n", data);
                msg.cmd = ALI_CMD_ASR_COMPLETE;
                if (len > 0)
                {
                    msg.data = malloc(len + 1);
                    memset(msg.data, 0, len + 1);
                    memcpy(msg.data, data, len);
                    msg.len = len;
                } else {
                    msg.data = NULL;
                    msg.len = 0;
                }
                ret = im_send_message_to_ui(msg);
                break;
            }
        case C_MMI_EVENT_ASR_END: {
                IM_LOGI("C_MMI_EVENT_ASR_END, msg:%s \n", data);
                msg.cmd = ALI_CMD_ASR_END;
                if (len > 0)
                {
                    msg.data = malloc(len+1);
                    memset(msg.data, 0, len+1);
                    memcpy(msg.data, data, len);
                    msg.len = len;
                } else {
                    msg.data = NULL;
                    msg.len = 0;
                }
                ret = im_send_message_to_ui(msg);
                break;
            }
        case C_MMI_EVENT_LLM_INCOMPLETE: {
                //IM_LOGI("C_MMI_EVENT_LLM_INCOMPLETE g_llm_text_cnt:%d\n", g_llm_text_cnt);
                uint64_t now_time = systick_get_time_ms();
                if ((now_time - g_llm_text_last_update) >= IM_ALI_LLM_UPDATE_INTERVAL) {
                    msg.cmd = ALI_CMD_LLM_INCOMPLETE;
                    if (len > 0)
                    {
                        msg.data = malloc(len + 1);
                        memset(msg.data, 0, len + 1);
                        memcpy(msg.data, data, len);
                        msg.len = len;
                    } else {
                        msg.data = NULL;
                        msg.len = 0;
                    }
                    ret = im_send_message_to_ui(msg);
                    if (ret > 0) {
                        g_llm_text_cnt++;
                        g_llm_text_last_update = systick_get_time_ms();
                    }
                }
                break;
            }
        case C_MMI_EVENT_LLM_COMPLETE:{
                IM_LOGD("C_MMI_EVENT_LLM_COMPLETE, msg:%s\n", data);
                msg.cmd = ALI_CMD_LLM_COMPLETE;
                if (len > 0)
                {
                    msg.data = malloc(len + 1);
                    memset(msg.data, 0, len + 1);
                    memcpy(msg.data, data, len);
                    msg.len = len;
                } else {
                    msg.data = NULL;
                    msg.len = 0;
                }
                ret = im_send_message_to_ui(msg);
                g_llm_text_cnt = 0;
                g_llm_text_last_update = 0;
                break;
            }
        case C_MMI_EVENT_TTS_START:
            aliyun_dialog_lock();
            g_aliyun_dialog_sync.dialog_blocked = true;
            g_aliyun_dialog_sync.cloud_tts_end_seen = false;
            g_aliyun_dialog_sync.local_tts_started = false;
            g_aliyun_dialog_sync.local_tts_completed = false;
            g_aliyun_dialog_sync.wait_tts_timeout_armed = false;
            g_aliyun_dialog_sync.wait_tts_deadline_ms = 0;
            aliyun_dialog_unlock();
            IM_LOGI(
                        "[aliyun_tts] cloud tts start, cancel url timeout\n");
            aliyun_url_audio_service_on_tts_start();
            break;
        case C_MMI_EVENT_TTS_END:
        {
            bool should_finish;
            bool local_started;
            bool local_completed;

            aliyun_dialog_lock();
            g_aliyun_dialog_sync.cloud_tts_end_seen = true;
            local_started = g_aliyun_dialog_sync.local_tts_started;
            local_completed = g_aliyun_dialog_sync.local_tts_completed;
            should_finish = g_aliyun_dialog_sync.dialog_blocked &&
                            (!local_started || local_completed);
            aliyun_dialog_unlock();

            IM_LOGI( "[aliyun_tts] cloud tts end finish:%d local_started:%d local_completed:%d\n",
                        should_finish ? 1 : 0,
                        local_started ? 1 : 0,
                        local_completed ? 1 : 0);
            if (should_finish) {
                aliyun_dialog_finish(false, "cloud_tts_end");
            }
            break;
        }
        default:
            IM_LOGD("not support,cmd:0x%X\n", cmd);
            break;
    }

    return 0;
}

/** @brief Maintain the Aliyun connection and handle dialog timeouts in the background. */
void im_aliyun_thread(void *user_data)
{
    bool need_do = false;
    int disconnect_cnt = 0;
    bool first_connect = true;

    while (g_ali_run_status) {
        if (g_ali_run_status == IM_ALIYUN_STOP) {
            break;
        }

        aliyun_dialog_check_wait_tts_timeout();

        if (ALI_CLOUD_DISCONNECTED == im_aliyun_cloud_get_status()) {
            if (im_net_wifi_service_get_status() == IM_NET_WIFI_STATUS_AVAILABLE) {
                if ((first_connect == true) ||
                   (disconnect_cnt > ALIYUN_RECONNECT_CNT)) {
                    need_do = true;
                    first_connect = false;
                }
                disconnect_cnt++;
            }
        } else {
            disconnect_cnt = 0;
        }

        if (need_do)
        {
            unsigned char probe[8];
            size_t probe_len = 0U;

            (void)mbedtls_platform_entropy_poll(NULL, probe, sizeof(probe), &probe_len);
            IM_LOGI("mbedtls: %s, entropy_poll=%u bytes\n",
                    MBEDTLS_VERSION_STRING_FULL, (unsigned)probe_len);
            IM_LOGI("aliyun init !!! \n");
            app_mmi_run();
            need_do = false;
            disconnect_cnt = 0;
        }

        os_msleep(ALIYUN_THREAD_POLL_INTERVAL_MS);
    }

    ali_mmi_deinit();
    while (ALI_CLOUD_DISCONNECTED != im_aliyun_cloud_get_status()) {
        IM_LOGI("wait for aliyun exit over! \n");
        os_msleep(10);
    }
    g_aliyun_runtime_started = false;
    g_aliyun_config_valid = false;
    g_ali_run_status = IM_ALIYUN_INIT;
    IM_LOGI("im_aliyun_thread exit \n");
}

/* Initialize the Aliyun application layer, KWS hooks, and URL audio adapter. */
int im_aliyun_init(void)
{
    int ret;
    thread_ptr_t thread;

    if (g_ali_run_status != IM_ALIYUN_INIT) {
        IM_LOGI("aliyun is running!!!!\n");
        return 1;
    }

    memset(&g_aliyun_cfg, 0, sizeof(g_aliyun_cfg));
    g_aliyun_config_valid = false;
    g_aliyun_runtime_started = false;

    ret = aliyun_private_config_load(&g_aliyun_cfg);
    if (ret != UTIL_SUCCESS || !g_aliyun_cfg.valid) {
        IM_LOGD("aliyun disabled: invalid /fs/aliyun/config.json\n");
        return 0;
    }

    g_aliyun_config_valid = true;

    ret = app_mmi_init();
    if (ret) {
        IM_LOGE("app_mmi_init failed:%d\n", ret);
        ali_mmi_deinit();
        g_aliyun_config_valid = false;
        return -1;
    }

    ret = aliyun_private_config_apply(&g_aliyun_cfg);
    if (ret) {
        IM_LOGE("aliyun config apply failed:%d\n", ret);
        ali_mmi_deinit();
        g_aliyun_config_valid = false;
        return -1;
    }

    memset(&g_aliyun_dialog_sync, 0, sizeof(g_aliyun_dialog_sync));
    g_aliyun_dialog_sync.lock = util_mutex_create();
    if (g_aliyun_dialog_sync.lock == NULL) {
        IM_LOGE("aliyun dialog mutex create failed\n");
        ali_mmi_deinit();
        g_aliyun_config_valid = false;
        return -1;
    }

    hal_player_register_tts_event_cb(aliyun_on_local_tts_event, NULL);
    im_audio_kws_core_register_ops(&g_aliyun_kws_ops, NULL);
    aliyun_url_audio_service_init();

    g_ali_run_status = IM_ALIYUN_RUNNING;
    g_aliyun_runtime_started = true;
    thread = os_thread_create("aliyun", 32 * 1024, im_aliyun_thread, NULL);
    if (thread != NULL) {
        os_thread_detach(thread);
    }

    return 0;
}

/* Shut down the Aliyun application layer and wait for the background thread to exit. */
int im_aliyun_uninit(void)
{
    int cnt = 0;

    if (!g_aliyun_runtime_started) {
        return 0;
    }

    g_ali_run_status = IM_ALIYUN_STOP;
    hal_player_register_tts_event_cb(NULL, NULL);
    aliyun_dialog_finish(true, "aliyun_uninit");
    hal_player_deinit();
    aliyun_url_audio_service_deinit();
    im_audio_kws_core_unregister_ops(&g_aliyun_kws_ops);

    while (1)
    {
        if (g_ali_run_status == IM_ALIYUN_INIT) {
            break;
        }

        cnt++;
        if (cnt < 2) {
            IM_LOGI("aliyun uninit timeout, g_ali_run_status:%d !!!!\n", g_ali_run_status);
        }

        if (cnt > 400) {
            IM_LOGE("aliyun uninit timeout(3s), exit!!! g_ali_run_status:%d !!!!\n",
                    g_ali_run_status);
            break;
        }
        os_msleep(5);
    }
    if (g_aliyun_dialog_sync.lock) {
        util_mutex_delete(g_aliyun_dialog_sync.lock);
        g_aliyun_dialog_sync.lock = NULL;
    }
    g_aliyun_runtime_started = false;
    return 0;
}
