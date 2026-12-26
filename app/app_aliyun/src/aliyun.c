/**
 * @file aliyun.c
 * @brief Aliyun voice interaction, audio focus, and connection management.
 */

#include "im_config.h"

#include "im_net_wifi_service.h"
#include <errno.h>
#include <math.h>
#include <stdint.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
#include "im_log.h"
#include "os/thread.h"
#include "aliyun.h"
#include "aliyun_business.h"
#include "aliyun_config.h"
#include "hmi_service.h"
#include "c_mmi.h"
#include "c_player.h"
#include "c_mmi_msg.h"
#include <inttypes.h>
#include <systick.h>
#include "im_af_player.h"
#include "im_af_cap.h"
#include "im_error.h"
#include "json_utils.h"
#include "hal_util_mutex.h"
#include "hal_recorder.h"
#include "os/mutex.h"
#include "aliyun_url_audio_service.h"
#include "app_module.h"

/** @brief Runtime states of the Aliyun application thread. */
typedef enum {
    IM_ALIYUN_INIT = 0, /**< The background task is not running. */
    IM_ALIYUN_STOP, /**< Shutdown has been requested. */
    IM_ALIYUN_RUNNING, /**< The application is running. */
    IM_ALIYUN_PAUSE, /**< The application is paused. */
} im_aliyun_state_t;

/** @brief Minimum interval, in milliseconds, between partial LLM text updates to the UI. */
#define IM_ALI_LLM_UPDATE_INTERVAL 200
/** @brief Maximum wait for cloud TTS to start after deferring URL playback, in milliseconds. */
#define ALIYUN_URL_WAIT_TTS_TIMEOUT_MS 2000
/** @brief Polling interval for the Aliyun maintenance thread, in milliseconds. */
#define ALIYUN_THREAD_POLL_INTERVAL_MS 1000
/** @brief Reconnection threshold, measured in polls while disconnected. */
#define ALIYUN_RECONNECT_CNT 50

static int g_llm_text_cnt = 0;
static int64_t g_llm_text_last_update = 0;
static _Atomic im_aliyun_state_t g_ali_run_status = IM_ALIYUN_INIT;
static bool g_aliyun_config_valid = false; /**< True if the device configuration is valid; false otherwise. */
static bool g_aliyun_runtime_started = false; /**< True after startup until teardown; false otherwise. */
static aliyun_private_config_t g_aliyun_cfg = { 0 };

static im_aliyun_connection_status_t aliyun_connection_status(bool wifi_available, bool connected)
{
    if (g_ali_run_status != IM_ALIYUN_RUNNING) {
        return ALIYUN_CONNECTION_NOT_READY;
    }
    if (!wifi_available) {
        return ALIYUN_CONNECTION_OFFLINE;
    }
    return connected ? ALIYUN_CONNECTION_CONNECTED : ALIYUN_CONNECTION_CONNECTING;
}

im_aliyun_connection_status_t im_aliyun_get_connection_status(void)
{
    return aliyun_connection_status(im_net_wifi_service_get_status() == IM_NET_WIFI_STATUS_AVAILABLE,
                                    im_aliyun_cloud_get_status() == ALI_CLOUD_CONNECTED);
}

static DEFINE_MUTEX(g_aliyun_observer_lock);
static aliyun_business_event_cb_t g_aliyun_observer;
static uintptr_t g_aliyun_observer_cookie;

void im_aliyun_set_business_event_cb(aliyun_business_event_cb_t cb, uintptr_t cookie)
{
    os_mutex_lock(&g_aliyun_observer_lock);
    g_aliyun_observer = cb;
    g_aliyun_observer_cookie = cookie;
    os_mutex_unlock(&g_aliyun_observer_lock);
}

/** @brief Deliver the event without holding the observer registration lock. */
static void aliyun_report_business_event(aliyun_business_event_t event, int result)
{
    aliyun_business_event_cb_t cb;
    uintptr_t cookie;

    os_mutex_lock(&g_aliyun_observer_lock);
    cb = g_aliyun_observer;
    cookie = g_aliyun_observer_cookie;
    os_mutex_unlock(&g_aliyun_observer_lock);
    if (cb != NULL) {
        cb(event, result, cookie);
    }
}

/** @brief Synchronization state shared by voice dialog and URL playback. */
typedef struct {
    util_mutex_t *lock;
    bool dialog_blocked; /**< True while dialog holds audio focus; false otherwise. */
    bool delayed_url_pending; /**< True when a URL request is deferred; false otherwise. */
    bool cloud_tts_end_seen; /**< True after the cloud TTS end event; false until then. */
    bool local_tts_started; /**< True after local TTS playback starts; false until then. */
    bool local_tts_completed; /**< True after local TTS playback completes; false until then. */
    bool wait_tts_timeout_armed; /**< True while the TTS start timeout is active; false otherwise. */
    uint64_t wait_tts_deadline_ms; /**< TTS start deadline in milliseconds; zero when disarmed. */
} aliyun_dialog_sync_t;

static aliyun_dialog_sync_t g_aliyun_dialog_sync = { 0 };

static void aliyun_on_local_tts_event(hal_player_tts_event_t event, void *user_data);

void im_aliyun_on_wakeup_ready(void *user_data)
{
    (void)user_data;
    if (g_ali_run_status != IM_ALIYUN_RUNNING) {
        return;
    }
    if (im_aliyun_cloud_get_status() == ALI_CLOUD_CONNECTED) {
        aliyun_url_audio_service_on_kws_interrupt();
        hal_player_interrupt();
        IM_LOGI("[aliyun_kws] start speech after kws\n");
        im_ali_start_speech();
    } else {
        IM_LOGI("[aliyun_kws] ali_cloud disconnected !\n");
    }
}

void im_aliyun_on_pcm_frame(uint8_t *frame, int bytes, void *user_data)
{
    (void)user_data;
    if (g_ali_run_status != IM_ALIYUN_RUNNING ||
        im_aliyun_cloud_get_status() != ALI_CLOUD_CONNECTED) {
        return;
    }

    hal_put_recorder_data(frame, bytes);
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
            aliyun_report_business_event(ALIYUN_BUSINESS_TTS_STARTED, 0);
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
            aliyun_report_business_event(ALIYUN_BUSINESS_TTS_COMPLETED, 0);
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
            aliyun_report_business_event(ALIYUN_BUSINESS_TTS_ABORTED, 0);
            break;
        default:
            break;
    }
}

void im_ali_start_speech(void)
{
    int ret;

    aliyun_dialog_finish(true, "speech_restart");
    app_mmi_stop();
    c_player_stop();
    /* Report the request first because the SDK can deliver events synchronously. */
    aliyun_report_business_event(ALIYUN_BUSINESS_SPEECH_REQUESTED, 0);
    ret = c_mmi_speech_start();
    if (ret != 0) {
        aliyun_report_business_event(ALIYUN_BUSINESS_SPEECH_FAILED, ret);
    }

    return;
}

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

int im_aliyun_stop_url_audio(void)
{
    return aliyun_url_audio_service_stop();
}

#define ALIYUN_VOLUME_JSON_PATH "/fs/system/volume.json"
#define ALIYUN_VOLUME_MAX_PERCENT 150

static int aliyun_volume_percent(const cJSON *audio, const char *key)
{
    const cJSON *item = cJSON_GetObjectItem(audio, key);
    int vol = 100;

    if (cJSON_IsNumber(item)) {
        vol = item->valueint;
    }
    if (vol < 0) {
        vol = 0;
    } else if (vol > ALIYUN_VOLUME_MAX_PERCENT) {
        vol = ALIYUN_VOLUME_MAX_PERCENT;
    }
    return vol;
}

int im_aliyun_get_play_volume(void)
{
    cJSON *root = json_load(ALIYUN_VOLUME_JSON_PATH);
    int vol;

    if (root == NULL) {
        return -1;
    }
    vol = aliyun_volume_percent(cJSON_GetObjectItem(root, "audio"), "volume_out");
    json_release(root);
    return vol;
}

int im_aliyun_apply_volume(void)
{
    /* Convert the configured capture percentage to a hardware gain step. */
    static const uint32_t capture_gain[] = { 0u, 70u, 71u, 72u, 74u, 75u, 76u, 77u, 79u, 80u, 81u };
    cJSON *root = json_load(ALIYUN_VOLUME_JSON_PATH);
    const cJSON *audio = cJSON_GetObjectItem(root, "audio");
    unsigned int level = (unsigned int)aliyun_volume_percent(audio, "volume_in") / 10U;
    uint32_t output = (uint32_t)aliyun_volume_percent(audio, "volume_out");
    int player_ret;
    int cap_ret;

    json_release(root);
    if (level >= sizeof(capture_gain) / sizeof(capture_gain[0])) {
        level = sizeof(capture_gain) / sizeof(capture_gain[0]) - 1U;
    }
    player_ret = im_af_player_set_volume(output);
    cap_ret = im_af_cap_set_volume(capture_gain[level]);
    if (player_ret != IM_AF_OK && player_ret != IM_AF_ERR_BAD_STATE) {
        IM_LOGE("set player volume failed: %d", player_ret);
    }
    if (cap_ret != IM_AF_OK && cap_ret != IM_AF_ERR_INVALID_PARAM) {
        IM_LOGE("set cap volume failed: %d", cap_ret);
    }
    if (player_ret != IM_AF_OK && player_ret != IM_AF_ERR_BAD_STATE) {
        return player_ret;
    }
    if (cap_ret != IM_AF_OK && cap_ret != IM_AF_ERR_INVALID_PARAM) {
        return cap_ret;
    }
    return 0;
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

/**
 * @brief Convert SDK voice events to UI notifications and coordinate playback.
 * @param[in] cmd SDK event code.
 * @param[in] data Event payload, if any.
 * @param[in] len Event payload size in bytes.
 * @return The UI notification result, or zero if no notification was sent.
 */
int im_aliyun_event_handle(int cmd, void* data, int len)
{
    int ret = 0;
    im_hmi_msg_t msg;
    memset(&msg, 0, sizeof(im_hmi_msg_t));
    msg.msg_type = IM_HMI_TYPE_VOICE_ASSISTANT;
    /* HMI releases the allocated text after delivery or if queueing fails.
     * The UI handler must not release it separately. */
    msg.free_cb = free;

    switch (cmd) {
        case C_MMI_EVENT_SPEECH_PREPARE:
            msg.cmd = ALI_CMD_SPEECH_PREPARE;
            msg.data = NULL;
            msg.len = 0;
            ret = im_send_message_to_ui(msg);
            break;
        case C_MMI_EVENT_SPEECH_START:
            aliyun_report_business_event(ALIYUN_BUSINESS_SPEECH_STARTED, 0);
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
                aliyun_report_business_event(ALIYUN_BUSINESS_ASR_ENDED, 0);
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
                IM_LOGD("C_MMI_EVENT_LLM_INCOMPLETE g_llm_text_cnt:%d\n", g_llm_text_cnt);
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

/**
 * @brief Maintain the Aliyun connection and handle dialog timeouts.
 * @param[in] user_data Unused task argument.
 */
void im_aliyun_thread(void *user_data)
{
    bool need_do = false;
    int disconnect_cnt = 0;
    bool first_connect = true;
    bool was_connected = false;
    bool was_wifi_available = false;
    /* Last state queued for the UI; start at NOT_READY so the first running state is sent. */
    im_aliyun_connection_status_t notified_status = ALIYUN_CONNECTION_NOT_READY;
    /* True = retry a notification that was not queued; false = no retry pending. */
    bool notify_pending = false;

    /* Shutdown waits for the detached task to signal that cleanup is complete. */
    os_thread_detach(NULL);

    while (g_ali_run_status) {
        int cloud_status;
        bool connected;
        bool wifi_available;

        if (g_ali_run_status == IM_ALIYUN_STOP) {
            break;
        }

        aliyun_dialog_check_wait_tts_timeout();

        cloud_status = im_aliyun_cloud_get_status();
        connected = cloud_status == ALI_CLOUD_CONNECTED;
        wifi_available = im_net_wifi_service_get_status() == IM_NET_WIFI_STATUS_AVAILABLE;
        im_aliyun_connection_status_t status = aliyun_connection_status(wifi_available, connected);

        /* Retry on the next poll if HMI is not ready or its queue is full. */
        if (notify_pending || status != notified_status) {
            notify_pending = !im_try_send_ui_notification(IM_HMI_TYPE_VOICE_ASSISTANT,
                                                         ALI_CMD_CONNECTION_CHANGED);
            if (!notify_pending) {
                notified_status = status;
            }
        }

        if (was_connected && cloud_status == ALI_CLOUD_DISCONNECTED) {
            aliyun_report_business_event(ALIYUN_BUSINESS_DISCONNECTED, 0);
        }
        if (was_wifi_available != wifi_available || was_connected != connected) {
            aliyun_report_business_event(ALIYUN_BUSINESS_CONNECTION_CHANGED, 0);
            was_wifi_available = wifi_available;
            was_connected = connected;
        }

        if (cloud_status == ALI_CLOUD_DISCONNECTED) {
            if (wifi_available) {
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
            IM_LOGI("aliyun init !!! \n");
            app_mmi_run();
            need_do = false;
            disconnect_cnt = 0;
        }

        os_msleep(ALIYUN_THREAD_POLL_INTERVAL_MS);
    }

    /* Shutdown is already NOT_READY; do not delay teardown for a full UI queue. */
    if (notify_pending || notified_status != ALIYUN_CONNECTION_NOT_READY) {
        (void)im_try_send_ui_notification(IM_HMI_TYPE_VOICE_ASSISTANT, ALI_CMD_CONNECTION_CHANGED);
    }
    ali_mmi_deinit();
    while (ALI_CLOUD_DISCONNECTED != im_aliyun_cloud_get_status()) {
        IM_LOGI("wait for aliyun exit over! \n");
        os_msleep(10);
    }
    g_aliyun_config_valid = false;
    g_ali_run_status = IM_ALIYUN_INIT;
    IM_LOGI("im_aliyun_thread exit \n");
}

int im_aliyun_init_with_status(void)
{
    int ret;

    if (g_ali_run_status != IM_ALIYUN_INIT) {
        IM_LOGI("aliyun is running!!!!\n");
        return ALIYUN_INIT_ALREADY_ACTIVE;
    }

    memset(&g_aliyun_cfg, 0, sizeof(g_aliyun_cfg));
    g_aliyun_config_valid = false;
    g_aliyun_runtime_started = false;

    ret = aliyun_private_config_load(&g_aliyun_cfg);
    if (ret != UTIL_SUCCESS || !g_aliyun_cfg.valid) {
        IM_LOGD("aliyun disabled: invalid /fs/aliyun/config.json\n");
        return ALIYUN_INIT_DISABLED;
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
    aliyun_url_audio_service_init();

    g_ali_run_status = IM_ALIYUN_RUNNING;
    g_aliyun_runtime_started = true;
    if (os_thread_create("aliyun", 32 * 1024, im_aliyun_thread, NULL) == NULL) {
        g_ali_run_status = IM_ALIYUN_INIT;
        g_aliyun_runtime_started = false;
        g_aliyun_config_valid = false;
        hal_player_register_tts_event_cb(NULL, NULL);
        aliyun_url_audio_service_deinit();
        util_mutex_delete(g_aliyun_dialog_sync.lock);
        g_aliyun_dialog_sync.lock = NULL;
        ali_mmi_deinit();
        return -ENOMEM;
    }

    return ALIYUN_INIT_OK;
}

int im_aliyun_init(void)
{
    int ret = im_aliyun_init_with_status();

    if (ret == ALIYUN_INIT_DISABLED) {
        return 0;
    }
    return ret;
}

int im_aliyun_uninit(void)
{
    int cnt = 0;

    if (!g_aliyun_runtime_started) {
        return 0;
    }

    if (g_ali_run_status != IM_ALIYUN_INIT) {
        hal_player_register_tts_event_cb(NULL, NULL);
        g_ali_run_status = IM_ALIYUN_STOP;
    }

    while (g_ali_run_status != IM_ALIYUN_INIT) {
        if (++cnt > 400) {
            IM_LOGE("aliyun: thread stop timed out, state=%d", (int)g_ali_run_status);
            return -ETIMEDOUT;
        }
        os_msleep(5);
    }

    aliyun_dialog_finish(true, "aliyun_uninit");
    hal_player_deinit();
    aliyun_url_audio_service_deinit();
    if (g_aliyun_dialog_sync.lock) {
        util_mutex_delete(g_aliyun_dialog_sync.lock);
        g_aliyun_dialog_sync.lock = NULL;
    }
    g_aliyun_runtime_started = false;
    return 0;
}
