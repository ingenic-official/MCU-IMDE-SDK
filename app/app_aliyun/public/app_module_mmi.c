/*
 * Copyright 2025 Alibaba Group Holding Ltd.

 * Licensed under the Apache License, Version 2.0 (the "License");
 * you may not use this file except in compliance with the License.
 * You may obtain a copy of the License at

 *     http: *www.apache.org/licenses/LICENSE-2.0

 * Unless required by applicable law or agreed to in writing, software
 * distributed under the License is distributed on an "AS IS" BASIS,
 * WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
 * See the License for the specific language governing permissions and
 * limitations under the License.
 */

/**
 * @file app_module_mmi.c
 * @brief Integrate the Aliyun voice SDK with WebSocket transport and audio playback.
 */

#include "c_websocket_task.h"
#include "c_ca_data.h"

#include "c_audio_player.h"
#include "c_recorder.h"

#include "c_mmi.h"

#include "app_module.h"

#include "im_net_wifi.h"

/* Shared user ID and device UUID; empty until a valid Wi-Fi STA MAC is read.
 * The SDK retains a pointer to this 12-digit hexadecimal string. */
static char s_mmi_device_id[13];

#define CONFIG_DISPLAY_ENABLE 0

#if CONFIG_DISPLAY_ENABLE
#include "c_page_emoji.h"
#endif

#if ALIYUN_DUMP_AUDIO
#include "c_dump_audio.h"
#endif

static uint8_t _log_level = UTIL_LOG_LV_DEFAULT;

#define C_MMI_CA_DATA               (char *)g_ca_global_sign_root_ca_r3

static websocket_info_t _mmi_wss;

#if !CONFIG_LICENSE_ENABLE
int32_t app_license_run(void)
{
    UTIL_LOG_E("weak!!!");
    return 0;
}
#endif

/* Written by the WebSocket task and read by other tasks; values are defined by ali_cloud_status. */
static _Atomic int g_ali_cloud_status = ALI_CLOUD_DISCONNECTED;

int im_aliyun_cloud_get_status(void)
{
    return g_ali_cloud_status;
}

extern int im_aliyun_event_handle(int cmd, void* data, int len);

static int32_t _wss_send(websocket_info_t *wss, uint32_t *send_size)
{
    uint8_t opcode;
    uint8_t *data;
    uint32_t size;

    if (wss != &_mmi_wss) {
        UTIL_LOG_E("socket err %p/%p", wss, &_mmi_wss);
        *send_size = 0;
        return UTIL_ERR_INVALID_PARAM;
    }

    // Reserve 16 bytes for the maximum WebSocket frame header size.
    data = wss->req_buf + 16;
    size = wss->req_buf_size - 16;

    size = c_mmi_get_send_data(&opcode, data, size);
    if (size) {
        size = c_websocket_frame_package(wss->req_buf, wss->req_buf_size, opcode, data, size);
    } else {
        util_msleep(10);
    }

    *send_size = size;
    return UTIL_SUCCESS;
}

static int32_t _wss_recv(websocket_info_t *wss, void *param)
{
    uint32_t *delay_time = param;

    if (wss != &_mmi_wss) {
        UTIL_LOG_E("socket err %p/%p", wss, &_mmi_wss);
        return UTIL_ERR_UNEXPECT;
    }
    *delay_time = 0;

    c_mmi_analyze_recv_data(wss->opcode, wss->rsp_buf, wss->recv_size);

    return UTIL_SUCCESS;
}

typedef struct {
    uint16_t state;
    uint32_t task_id;
}c_queue_info_t;

static c_queue_info_t mmi_queue_info = {
    .state = 0,
    .task_id = C_AUDIO_QUEUE_ID_INVALID,
};

static int32_t _mmi_play_end(void)
{
    if (mmi_queue_info.task_id != C_AUDIO_QUEUE_ID_INVALID && c_mmi_audio_recv_all()) {
        c_audio_queue_stop(mmi_queue_info.task_id);
        mmi_queue_info.state = 0;
        UTIL_LOG_I("mmi audio end");
    }
    return UTIL_SUCCESS;
}

static int32_t mmi_queue_task_start(void)
{
    if (mmi_queue_info.task_id == C_AUDIO_QUEUE_ID_INVALID) {
        UTIL_LOG_E("mmi queue not registered");
        return UTIL_ERR_NO_INIT;
    }

    mmi_queue_info.state = 1;
    c_audio_queue_notify_reset(mmi_queue_info.task_id);
    c_audio_queue_start(mmi_queue_info.task_id, _mmi_play_end);
    return UTIL_SUCCESS;
}

/**
 * @brief Read audio from the SDK for queued playback.
 * @param[out] data Buffer for playback audio.
 * @param[in] size Buffer size in bytes.
 * @return The number of bytes read.
 */
uint32_t mmi_get_data(uint8_t* data, uint32_t size)
{
    if (!mmi_queue_info.state) {
        return 0;
    }
    uint32_t data_size = c_mmi_get_player_data(data, size);

    return data_size;

}

static int32_t _wss_event(void *wss, uint32_t event, void *param)
{
    int32_t err = UTIL_SUCCESS;

    switch (event) {
        case WS_EVENT_INIT:
            UTIL_LOG_D("WS_EVENT_INIT");
            break;
        case WS_EVENT_CONNECTED:
            UTIL_LOG_I("WS_EVENT_CONNECTED");
            g_ali_cloud_status = ALI_CLOUD_CONNECTED;
            break;
        case WS_EVENT_DATA_PREPARE:
            err = _wss_send(wss, param);
            break;
        case WS_EVENT_DATA_RECV:
            err = _wss_recv(wss, param);
            break;
        case WS_EVENT_DISCONNECTED:
            g_ali_cloud_status = ALI_CLOUD_DISCONNECTED;
            UTIL_LOG_I("wss disconnect");
            c_recorder_stop();
            c_player_stop();
            break;
        case WS_EVENT_DEINIT: {
            mmi_info_t *mmi_info = c_mmi_get_info();

            UTIL_LOG_I("wss deinit");
            c_recorder_deinit();
            c_decoder_deinit();
            /* MMI still owns prompt parameters not taken over when packaging the Start message. */
            cJSON *prompt_param = mmi_info->prompt_param;
            if (prompt_param != NULL) {
                mmi_info->prompt_param = NULL;
                cJSON_Delete(prompt_param);
            }
            err = c_mmi_deinit();
            break;
        }
        default:
            break;
    }

    return err;
}

static int32_t _wss_init(void)
{
    int32_t err;

    _mmi_wss.tag = "mmi";
    _mmi_wss.host = c_mmi_get_wss_host();
    _mmi_wss.api = c_mmi_get_wss_api();
    _mmi_wss.port = c_mmi_get_wss_port();
    _mmi_wss.update_header = c_mmi_get_wss_header();

    _mmi_wss.ca_data = C_MMI_CA_DATA;
    _mmi_wss.req_buf_size = 1024 * 240;
    _mmi_wss.rsp_buf_size = 1024 * 8;
    _mmi_wss.event_cb = _wss_event;

    err = c_websocket_task_init(&_mmi_wss);
    if (err) {
        UTIL_LOG_E("_mmi_wss create failed");
        return UTIL_ERR_FAIL;
    }

    return 0;
}

/**
 * @brief Request disconnection of the SDK WebSocket.
 * @return UTIL_SUCCESS.
 */
int32_t _wss_deinit(void)
{
    c_websocket_disconnect(&_mmi_wss);
    UTIL_LOG_D("wss deinit");
    return UTIL_SUCCESS;

}

static int32_t _mmi_event_callback(uint32_t event, void *param)
{
    char *text;
    c_mmi_prompt_pram_t prompt[] = {
        {"name", "阿云"},
        {"skill", "唱歌"},
    };

    text = param;
    UTIL_LOG_D("event %d", event);
    switch (event) {
        case C_MMI_EVENT_USER_CONFIG:
            c_mmi_get_config()->user_config.user_id = s_mmi_device_id;
            // Configure the prompt variables.
            c_mmi_data_set_prompt_param(prompt, ARRAY_SIZE(prompt));

            break;
        case C_MMI_EVENT_DATA_INIT:
            // Connect to the network once the MMI data is ready.
            _wss_init();
            break;
        case C_MMI_EVENT_DATA_DEINIT:
            UTIL_LOG_W("will disconnect");
            app_mmi_disconnect();
            break;
        case C_MMI_EVENT_SPEECH_PREPARE:
        {
            uint8_t work = *(uint8_t *)param;
            UTIL_LOG_I("speech prepare, work %d", work);
            if (c_mmi_get_work_mode() == C_MMI_MODE_TAP2TALK) {
                while (c_player_is_work()) {
                    UTIL_LOG_W("wait player finish");
                    util_msleep(100);
                }
                mmi_info_t* mmi_info = c_mmi_get_info();
                UTIL_LOG_D("speech prepare: state=%u flag=0x%lx last_cmd=0x%lx",
                           (unsigned int)mmi_info->state,
                           (unsigned long)mmi_info->cmd_flag,
                           (unsigned long)mmi_info->last_cmd);
                // In tap-to-talk mode, start the next turn if there is no req2rsp data to send.
                // SDK example: the automatic next turn is disabled in this app.
                if (mmi_info->last_cmd != C_MMI_MSG_REQ2RESPOND_FLAG) {
                    //c_mmi_speech_start();
                }
            }
#if CONFIG_DISPLAY_ENABLE
            c_page_emoji_set(EMOJI_INDEX_MOE);
#endif
            break;
        }
        case C_MMI_EVENT_SPEECH_START:
            if (c_mmi_get_work_mode() == C_MMI_MODE_DUPLEX) {
                // In duplex mode, receiving the listening notification triggers this event.
                UTIL_LOG_D("disable player && enable recorder when listening");
                c_recorder_start();
            } else {
                // In other modes, sending speech triggers this event.
                UTIL_LOG_I("enable recorder when send speech");
#if CONFIG_PLATFORM_MAC
                c_player_file_mp3_start("/Users/lancelot/Desktop/code/esp32_v3/data/audio/ring.mp3", c_recorder_start);
#endif
                c_recorder_start();

                // SDK examples: optional agent parameters (not active in this app).
                // cJSON *biz = cJSON_CreateObject();
                // cJSON *user_defined_params = cJSON_AddObjectToObject(biz, "user_defined_params");
                // cJSON *agent = cJSON_AddObjectToObject(user_defined_params, "children_story");
                // cJSON_AddStringToObject(agent, "speaker_1_voice", "longlaotie_v2");
                // Image generation demo
                // cJSON *biz = cJSON_CreateObject();
                // cJSON *commands = cJSON_AddArrayToObject(biz, "commands");
                // cJSON *command = cJSON_CreateObject();
                // cJSON *exec_params = cJSON_AddObjectToObject(command, "exec_params");
                // cJSON_AddStringToObject(exec_params, "app_id", "image_to_image");
                // cJSON_AddStringToObject(exec_params, "intent", "open_image_to_image");
                // cJSON *slots = cJSON_AddArrayToObject(exec_params, "slots");
                // cJSON *s_function = cJSON_CreateObject();
                // cJSON *s_size = cJSON_CreateObject();
                // cJSON_AddStringToObject(s_function, "name", "function");
                // cJSON_AddStringToObject(s_function, "norm_value", "textToImage");
                // cJSON_AddStringToObject(s_size, "name", "size");
                // cJSON_AddStringToObject(s_size, "norm_value", "768*768");
                // cJSON_AddItemToArray(slots, s_function);
                // cJSON_AddItemToArray(slots, s_size);
                // cJSON_AddStringToObject(command, "name", "agent_command");
                // cJSON_AddItemToArray(commands, command);
                // cJSON *user_defined_params = cJSON_AddObjectToObject(biz, "user_defined_params");
                // cJSON *image_to_image = cJSON_AddObjectToObject(user_defined_params, "image_to_image");
                // cJSON *user_prompt_params = cJSON_AddObjectToObject(image_to_image, "user_prompt_params");
                // cJSON *positive = cJSON_AddObjectToObject(user_prompt_params, "positive");
                // cJSON_AddStringToObject(positive, "query", "");
                // c_mmi_update_biz_params(biz);
            }
#if CONFIG_DISPLAY_ENABLE
            c_page_emoji_set(EMOJI_INDEX_STAR);
#endif
            break;
        case C_MMI_EVENT_SPEECH_RESTART:
            UTIL_LOG_D("C_MMI_EVENT_SPEECH_RESTART");
            c_decoder_stop();
            c_player_stop();
            break;
        case C_MMI_EVENT_ASR_START:
            UTIL_LOG_I("event [C_MMI_EVENT_ASR_START]");
            {
                static uint8_t once = 0;
                if (once == 0) {
                    once = 1;
                }
            }
            break;
        case C_MMI_EVENT_ASR_INCOMPLETE:
            UTIL_LOG_D("ASR [%s]", text);
            break;
        case C_MMI_EVENT_ASR_COMPLETE:
            if (text) {
                UTIL_LOG_D("ASR C [%s]", text);
            } else {
                UTIL_LOG_D("ASR C [NULL]");
            }
#if CONFIG_DISPLAY_ENABLE
            c_page_emoji_set(EMOJI_INDEX_THINK);
#endif
            break;
        case C_MMI_EVENT_ASR_END:
            if (c_mmi_get_work_mode() == C_MMI_MODE_DUPLEX) {
                // Turn off the microphone first without AEC; normal full-duplex operation does not require this.
                /* This app keeps the microphone active in duplex mode. */
            } else {
                // Make sure the microphone is off.
                UTIL_LOG_D("disable record when ASR complete");
                c_recorder_stop();
            }
            break;
        case C_MMI_EVENT_LLM_INCOMPLETE:
            UTIL_LOG_D("LLM [%s]", text);
            break;
        case C_MMI_EVENT_LLM_COMPLETE:
            UTIL_LOG_D("LLM C [%s]", text);
            break;
        case C_MMI_EVENT_TTS_START:
            if (c_mmi_get_work_mode() != C_MMI_MODE_DUPLEX) {
                c_recorder_stop();
            }
            UTIL_LOG_I("enable player when dialog start");
            mmi_queue_task_start();
#if CONFIG_DISPLAY_ENABLE
            c_page_emoji_set(EMOJI_INDEX_SURPRISE);
#endif
            break;
        case C_MMI_EVENT_TTS_END:
            UTIL_LOG_I("TTS end");
            c_mmi_speech_set(0);
            break;
        case C_MMI_EVENT_HEARTBEAT:
            UTIL_LOG_D("heartbeat");
            break;
        default:
            break;
    }

    im_aliyun_event_handle(event, text, strlen(text));

    return UTIL_SUCCESS;
}

int32_t app_mmi_init(void)
{
    util_set_log_level(UTIL_LOG_LV_WARN);
    // Initialize the SDK.
    c_mmi_sdk_init();

    mmi_user_config_t mmi_config = C_MMI_CONFIG_DEFAULT();
    // Set evt_cb; the SDK does not work correctly without it.
    mmi_config.evt_cb = _mmi_event_callback;
    // Configure the operating mode.
    mmi_config.work_mode = C_MMI_MODE_TAP2TALK;
    mmi_config.text_mode = C_MMI_TEXT_MODE_BOTH;
    mmi_config.incremental_response = 0;
    mmi_config.response_text = 1;
    // Configure the upstream and downstream audio formats.
    mmi_config.upstream_mode = C_MMI_STREAM_MODE_PCM;
    mmi_config.downstream_mode = C_MMI_STREAM_MODE_PCM;
    // Configure the buffer sizes.
    mmi_config.recorder_rb_size = 12 * 1024;
    mmi_config.player_rb_size = 16 * 1024;
    mmi_config.transmit_rate_limit = 0;
    mmi_config.us_sample_rate = 16000;
    mmi_config.ds_sample_rate = 16000;
    mmi_config.transmit_rate_limit = 32000;

    c_mmi_config(&mmi_config);
    // Set the voice after calling c_mmi_config.
    c_mmi_set_voice_id("longxiaochun_v2");
#if CONFIG_PLATFORM_MAC
    // Load the JSON configuration to override the c_mmi_config settings.
    app_json_config_update();
#endif

    // Original SDK examples only. This app loads its credentials from its private configuration.
    // Configure the device credential triplet.
    if (c_license_is_enable()) {
        // Fully managed mode
        // c_mmi_storage_set_app_id_str("");
        // c_license_set_app_secret_str("");
        // c_mmi_storage_set_api_key("");
        // c_mmi_set_device_name("");

        // Fully managed test mode
        // c_mmi_storage_set_app_id_str("");
        // c_license_set_app_secret_str("");
        // c_mmi_storage_set_api_key("");
        // c_mmi_set_device_name("");

        // Partially managed mode
        // c_mmi_storage_set_app_id_str("");
        // c_license_set_app_secret_str("");
        // c_mmi_set_device_name("");
    } else {
        // Postpaid mode
        // c_mmi_storage_set_app_id_str("");
        // c_mmi_storage_set_ws_id("");
        // c_mmi_storage_set_api_key("");
        // c_mmi_set_device_name("qwen_demo");
    }

    // Example of passing parameters to an agent
    // cJSON *biz = cJSON_CreateObject();
    // cJSON *user_defined_params = cJSON_AddObjectToObject(biz, "user_defined_params");
    // cJSON *agent = cJSON_AddObjectToObject(user_defined_params, "news_radio");
    // cJSON_AddStringToObject(agent, "podcast_channel", "technology");
    // c_mmi_set_biz_params(biz);

    // Load the command module.
    app_cmd_init();

#if CONFIG_VISUAL_ENABLE
    // Load the visual module.
    app_visual_init();
#endif

#if ALIYUN_DUMP_AUDIO
    c_dump_audio_init();
#endif

    c_recorder_init();

    c_decoder_format_t format = {
        .sample_rate = 16000,
        .bit_width = 16,
        .channels = 1,
    };
    c_audio_queue_func_t func = {
        .get_data = mmi_get_data,
        .is_finish = c_mmi_audio_recv_all,
    };

    if (mmi_queue_info.task_id == C_AUDIO_QUEUE_ID_INVALID) {
        switch (c_mmi_get_downstream_mode()) {
            case C_MMI_STREAM_MODE_PCM:
                UTIL_LOG_I("C_MMI_STREAM_MODE_PCM");
                mmi_queue_info.task_id = c_audio_queue_register(C_AUDIO_QUEUE_PRIO_MID, C_DECODER_TYPE_PCM, &format, &func);
                break;
            case C_MMI_STREAM_MODE_OPUS_OGG:
                UTIL_LOG_E("unsupport yet!!!");
                break;
            case C_MMI_STREAM_MODE_OPUS_RAW:
                mmi_queue_info.task_id = c_audio_queue_register(C_AUDIO_QUEUE_PRIO_MID, C_DECODER_TYPE_OPUS, &format, &func);
                break;
            case C_MMI_STREAM_MODE_MP3:
                mmi_queue_info.task_id = c_audio_queue_register(C_AUDIO_QUEUE_PRIO_MID, C_DECODER_TYPE_MP3, &format, &func);
                break;
            default:
                UTIL_LOG_E("unsupport mode %d", c_mmi_get_downstream_mode());
                break;
        }

        if (mmi_queue_info.task_id == C_AUDIO_QUEUE_ID_INVALID) {
            UTIL_LOG_E("mmi queue register failed");
            return UTIL_ERR_FAIL;
        }
    } else {
        UTIL_LOG_I("mmi queue already registered id [%lu]", mmi_queue_info.task_id);
    }

    return UTIL_SUCCESS;
}

int32_t app_mmi_run(void)
{
    char app_id[C_MMI_APP_ID_STR_LEN + 1] = { 0 };
    char device_name[C_LICENSE_DN_STR_MAX + 1] = { 0 };
    char api_key[C_MMI_API_KEY_LEN + 1] = { 0 };
    int32_t err;

    /* Wait for a usable STA identity before opening the cloud session. */
    if (s_mmi_device_id[0] == '\0') {
        static const uint8_t fallback_mac[6] = { 0x02U, 0U, 0U, 0U, 0U, 0x01U };
        static const uint8_t zero_mac[6] = { 0 };
        uint8_t mac[6];

        if (im_net_wifi_mac_addr_get(mac, sizeof(mac)) != IM_OK ||
            (mac[0] & 1U) != 0U || memcmp(mac, zero_mac, sizeof(mac)) == 0 ||
            memcmp(mac, fallback_mac, sizeof(mac)) == 0) {
            UTIL_LOG_W("wait for a valid Wi-Fi STA MAC for Aliyun device identity");
            goto wait_config;
        }
        snprintf(s_mmi_device_id, sizeof(s_mmi_device_id), "%02X%02X%02X%02X%02X%02X",
                 (unsigned)mac[0], (unsigned)mac[1], (unsigned)mac[2],
                 (unsigned)mac[3], (unsigned)mac[4], (unsigned)mac[5]);
    }

    /* The SDK setter updates both the runtime UUID and the stored device name. */
    err = c_mmi_set_device_name(s_mmi_device_id);
    if (err != UTIL_SUCCESS) {
        UTIL_LOG_W("set Aliyun device name failed: %d", (int)err);
        goto wait_config;
    }

    err = c_mmi_storage_get_app_id_str(app_id);
    if (err) {
        UTIL_LOG_W("wait app_id[%s]", app_id);
        goto wait_config;
    }
    err = c_mmi_storage_get_device_name(device_name);
    if (err != UTIL_SUCCESS || strcmp(device_name, s_mmi_device_id) != 0) {
        UTIL_LOG_W("Aliyun device name does not match the STA identity");
        goto wait_config;
    }

    err = c_mmi_storage_get_api_key(api_key);
    if (err) {
        UTIL_LOG_W("wait api_key [%s]", api_key);
        goto wait_config;
    }

    if (c_license_is_enable()) {
        uint8_t app_secret[C_LICENSE_APP_SECRET_LEN];
        err = c_license_get_app_secret((uint8_t *)app_secret);
        if (err) {
            UTIL_LOG_W("wait app secret");
            goto wait_config;
        }
        app_license_run();
    } else {
        char ws_id[C_MMI_WORKSPACE_ID_LEN + 1] = { 0 };
        err = c_mmi_storage_get_ws_id(ws_id);
        if (err) {
            UTIL_LOG_W("wait ws_id [%s]", ws_id);
            goto wait_config;
        }
        c_mmi_init(ws_id, app_id, api_key);
    }

    return UTIL_SUCCESS;

wait_config:
    util_msleep(50);
    return UTIL_ERR_UNDEFINE;
}

/**
 * @brief Check whether the SDK is working.
 * @return The SDK working-state value.
 */
uint8_t app_is_run(void)
{
    return c_mmi_is_working();
}

int32_t app_mmi_stop(void)
{
    if (mmi_queue_info.task_id != C_AUDIO_QUEUE_ID_INVALID) {
        c_audio_queue_stop(mmi_queue_info.task_id);
    }
    mmi_queue_info.state = 0;
    return UTIL_SUCCESS;
}

int32_t app_mmi_disconnect(void)
{
    c_websocket_disconnect(&_mmi_wss);
    UTIL_LOG_D("wss deinit");
    return UTIL_SUCCESS;
}

int32_t ali_mmi_deinit(void)
{
    _wss_deinit();
    app_mmi_stop();
    if (mmi_queue_info.task_id != C_AUDIO_QUEUE_ID_INVALID) {
        c_audio_queue_unregister(mmi_queue_info.task_id);
        mmi_queue_info.task_id = C_AUDIO_QUEUE_ID_INVALID;
    }

    return 0;
}
