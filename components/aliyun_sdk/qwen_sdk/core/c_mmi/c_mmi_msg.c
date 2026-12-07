/*
 * Copyright 2025 Alibaba Group Holding Ltd.

 * Licensed under the Apache License, Version 2.0 (the "License");
 * you may not use this file except in compliance with the License.
 * You may obtain a copy of the License at

 *     http://www.apache.org/licenses/LICENSE-2.0

 * Unless required by applicable law or agreed to in writing, software
 * distributed under the License is distributed on an "AS IS" BASIS,
 * WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
 * See the License for the specific language governing permissions and
 * limitations under the License.
 */

#include "c_mmi.h"
#include "c_mmi_cmd.h"

static uint8_t _log_level = UTIL_LOG_LV_DEFAULT;
// extern uint8_t _log_level;

#define PRINT_STR_LEN   640

#define C_MMI_HEARTBEAT_TIME            (20 * 1000)
#define C_MMI_HEARTBEAT_TIMEOUT         (C_MMI_HEARTBEAT_TIME * 3 + 1000)
#define C_MMI_REQ2SPK_TIMEOUT           (10 * 1000)

#define C_MMI_MSG_STR_START             "Start"
#define C_MMI_MSG_STR_REQ2SPK           "RequestToSpeak"
#define C_MMI_MSG_STR_REQ2RSP           "RequestToRespond"
#define C_MMI_MSG_STR_SEND_SPEECH       "SendSpeech"
#define C_MMI_MSG_STR_STOP_SPEECH       "StopSpeech"
#define C_MMI_MSG_STR_STOP              "Stop"
#define C_MMI_MSG_STR_UPDATE_INFO       "UpdateInfo"
#define C_MMI_MSG_STR_RSP_START         "LocalRespondingStarted"
#define C_MMI_MSG_STR_RSP_END           "LocalRespondingEnded"
#define C_MMI_MSG_STR_HEARTBEAT         "HeartBeat"

#define C_MMI_REQ2RSP_STR_TYPE_TRANS    "transcript"
#define C_MMI_REQ2RSP_STR_TYPE_PROMPT   "prompt"

#define C_MMI_RSP_STR_HEADER_TASK_ID    "task_id"
#define C_MMI_RSP_STR_HEADER_EVENT      "event"
#define C_MMI_RSP_STR_PAYLOAD_EVENT     "event"
#define C_MMI_RSP_STR_PAYLOAD_DIALOG_ID "dialog_id"
#define C_MMI_RSP_STR_PAYLOAD_STATE     "state"
#define C_MMI_RSP_STR_PAYLOAD_TEXT      "text"
#define C_MMI_RSP_STR_PAYLOAD_SPOKEN    "spoken"
#define C_MMI_RSP_STR_PAYLOAD_FINISHED  "finished"

// header event
#define C_MMI_RSP_STR_HEADER_EVENT_START            "task-started"
#define C_MMI_RSP_STR_HEADER_EVENT_GENERATE         "result-generated"

// payload event
#define C_MMI_RSP_STR_PAYLOAD_EVENT_START           "Started"
#define C_MMI_RSP_STR_PAYLOAD_EVENT_CHANGE          "DialogStateChanged"
#define C_MMI_RSP_STR_PAYLOAD_EVENT_SPEECH_START    "SpeechStarted"
#define C_MMI_RSP_STR_PAYLOAD_EVENT_SPEECH_CONTENT  "SpeechContent"
#define C_MMI_RSP_STR_PAYLOAD_EVENT_SPEECH_END      "SpeechEnded"
#define C_MMI_RSP_STR_PAYLOAD_EVENT_RESPOND_START   "RespondingStarted"
#define C_MMI_RSP_STR_PAYLOAD_EVENT_RESPOND_CONTENT "RespondingContent"
#define C_MMI_RSP_STR_PAYLOAD_EVENT_RESPOND_END     "RespondingEnded"
#define C_MMI_RSP_STR_PAYLOAD_EVENT_REQUEST_ACCEPT  "RequestAccepted"
#define C_MMI_RSP_STR_PAYLOAD_EVENT_HEARTBEAT       "HeartBeat"
#define C_MMI_RSP_STR_PAYLOAD_EVENT_ERROR           "Error"

#define C_MMI_RSP_STR_PAYLOAD_STATE_LISTENING       "Listening"
#define C_MMI_RSP_STR_PAYLOAD_STATE_THINKING        "Thinking"
#define C_MMI_RSP_STR_PAYLOAD_STATE_RESPONDING      "Responding"

enum {
    C_MMI_HEADER_ACTION_START,
    C_MMI_HEADER_ACTION_CONTINUE,
    C_MMI_HEADER_ACTION_FINISH
};

static uint8_t _heartbeat_enable = 1;

/******************************待重载函数声明区*************************************/
__attribute__((weak)) int32_t c_mmi_cmd_analyze(cJSON *extra_info)
{
    (void)extra_info;
    UTIL_LOG_W("libc_mmi_cmd no load");
    return UTIL_ERR_NOT_FOUND;
}

/*********************************************************************************/

static cJSON *_gen_header(uint8_t *task_id, uint8_t action)
{
    cJSON *header;

    header = cJSON_CreateObject();
    if (header == NULL) {
        UTIL_LOG_E("cJSON_CreateObject failed");
        return NULL;
    }

    if (action == C_MMI_HEADER_ACTION_START) {
        cJSON_AddStringToObject(header, "action", "run-task");
    } else if (action == C_MMI_HEADER_ACTION_FINISH) {
        cJSON_AddStringToObject(header, "action", "finish-task");
    } else {
        cJSON_AddStringToObject(header, "action", "continue-task");
    }
    cJSON_AddStringToObject(header, "streaming", "duplex");
    cJSON_AddStringToObject(header, "task_id", hex_str(task_id, 16));

    return header;
}

static uint32_t _gen_cmd_common(char *data, uint32_t size, char *cmd)
{
    mmi_info_t *mmi_info = c_mmi_get_info();
    mmi_config_t *mmi_config = c_mmi_get_config();
    
    if (strlen(mmi_config->dialog_id) == 0) {
        UTIL_LOG_E("no dialog_id");
        return 0;
    }

    cJSON *root = cJSON_CreateObject();
    if (root == NULL) {
        UTIL_LOG_E("create root failed");
        return 0;
    }

    // 1 header
    cJSON *header = _gen_header(mmi_info->task_id, C_MMI_HEADER_ACTION_CONTINUE);
    if (header == NULL) {
        UTIL_LOG_E("gen header failed");
        cJSON_Delete(root);
        return 0;
    }
    cJSON_AddItemToObject(root, "header", header);

    // 2 payload
    cJSON *payload = cJSON_CreateObject();
    if (payload == NULL) {
        UTIL_LOG_E("create payload failed");
        cJSON_Delete(root);
        return 0;
    }
    cJSON_AddItemToObject(root, "payload", payload);

    // 2.1 input
    cJSON *input = cJSON_CreateObject();
    if (input == NULL) {
        UTIL_LOG_E("create input failed");
        cJSON_Delete(root);
        return 0;
    }
    cJSON_AddItemToObject(payload, "input", input);
    cJSON_AddStringToObject(input, "directive", cmd);
    cJSON_AddStringToObject(input, "dialog_id", mmi_config->dialog_id);

    char *out;
    out = cJSON_PrintUnformatted(root);
    cJSON_Delete(root);
    if (out == NULL) {
        UTIL_LOG_E("cJSON_PrintUnformatted failed");
        return 0;
    }
    UTIL_LOG_D("out [" PRI_SIZET "][%s]", strlen(out), out);
    if (size <= strlen(out)) {
        UTIL_LOG_E("data buffer err [%u/" PRI_SIZET "]", size, strlen(out));
        size = 0;
    } else {
        size = strlen(out);
        memcpy(data, out, size + 1);
    }
    cJSON_free(out);
    return size;
}

static uint32_t _gen_cmd_req2rsp(char *data, uint32_t size)
{
    mmi_info_t *mmi_info = c_mmi_get_info();
    mmi_config_t *mmi_config = c_mmi_get_config();

    if (mmi_info->req2rsp == NULL) {
        UTIL_LOG_E("no req2rsp");
        return 0;
    }

    if (strlen(mmi_config->dialog_id) == 0) {
        UTIL_LOG_E("no dialog_id");
        return 0;
    }

    cJSON *root = cJSON_CreateObject();
    if (root == NULL) {
        UTIL_LOG_E("create root failed");
        return 0;
    }

    // 1 header
    cJSON *header = _gen_header(mmi_info->task_id, C_MMI_HEADER_ACTION_CONTINUE);
    if (header == NULL) {
        UTIL_LOG_E("gen header failed");
        cJSON_Delete(root);
        return 0;
    }
    cJSON_AddItemToObject(root, "header", header);

    // 2 payload
    cJSON_AddItemToObject(root, "payload", mmi_info->req2rsp);
    mmi_info->req2rsp = NULL;

    char* out;
    out = cJSON_PrintUnformatted(root);
    cJSON_Delete(root);
    if (out == NULL) {
        UTIL_LOG_E("cJSON_PrintUnformatted failed");
        return 0;
    }
    UTIL_LOG_D("out [" PRI_SIZET "][%.*s]", strlen(out), PRINT_STR_LEN, out);
    if (size <= strlen(out)) {
        UTIL_LOG_E("data buffer err [%u/" PRI_SIZET "]", size, strlen(out));
        size = 0;
    } else {
        size = strlen(out);
        memcpy(data, out, size);
    }
    cJSON_free(out);
    return size;
}

static uint32_t _gen_cmd_update_info(char *data, uint32_t size)
{
    mmi_info_t* mmi_info = c_mmi_get_info();
    mmi_config_t *mmi_config = c_mmi_get_config();
    if (mmi_info->biz_params == NULL && mmi_info->images == NULL) {
        UTIL_LOG_E("no data to update");
        return 0;
    }

    if (strlen(mmi_config->dialog_id) == 0) {
        UTIL_LOG_E("no dialog_id");
        return 0;
    }

    cJSON *root = cJSON_CreateObject();
    if (root == NULL) {
        UTIL_LOG_E("create root failed");
        return 0;
    }

    // 1 header
    cJSON *header = _gen_header(mmi_info->task_id, C_MMI_HEADER_ACTION_CONTINUE);
    if (header == NULL) {
        UTIL_LOG_E("gen header failed");
        cJSON_Delete(root);
        return 0;
    }
    cJSON_AddItemToObject(root, "header", header);

    // 2 payload
    cJSON *payload = cJSON_AddObjectToObject(root, "payload");
    if (payload == NULL) {
        UTIL_LOG_E("create payload failed");
        cJSON_Delete(root);
        return 0;
    }

    // 2.1 input
    cJSON *input = cJSON_AddObjectToObject(payload, "input");
    if (input == NULL) {
        UTIL_LOG_E("create input failed");
        cJSON_Delete(root);
        return 0;
    }
    cJSON_AddStringToObject(input, "directive", C_MMI_MSG_STR_UPDATE_INFO);
    cJSON_AddStringToObject(input, "dialog_id", mmi_config->dialog_id);

    // 2.1 parameters
    cJSON *parameters = cJSON_AddObjectToObject(payload, "parameters");
    if (parameters == NULL) {
        UTIL_LOG_E("create parameters failed");
        cJSON_Delete(root);
        return 0;
    }
    if (mmi_info->biz_params) {
        cJSON_AddItemToObject(parameters, "biz_params", mmi_info->biz_params);
        mmi_info->biz_params = NULL;
    }
    if (mmi_info->images) {
        cJSON_AddItemToObject(parameters, "images", mmi_info->images);
        mmi_info->images = NULL;
    }

    char* out;
    out = cJSON_PrintUnformatted(root);
    cJSON_Delete(root);
    if (out == NULL) {
        UTIL_LOG_E("cJSON_PrintUnformatted failed");
        return 0;
    }
    UTIL_LOG_D("out [" PRI_SIZET "][%.*s]", strlen(out), PRINT_STR_LEN, out);
    if (size <= strlen(out)) {
        UTIL_LOG_E("data buffer err [%u/" PRI_SIZET "]", size, strlen(out));
        size = 0;
    } else {
        size = strlen(out);
        memcpy(data, out, size);
    }
    cJSON_free(out);
    return size;
}

static uint32_t _gen_cmd_start(char *data, uint32_t size)
{
    mmi_info_t *mmi_info = c_mmi_get_info();
    mmi_config_t *mmi_config = c_mmi_get_config();

    util_random_init((uint32_t)util_get_timestamp());
    util_random_bytes(mmi_info->task_id, C_MMI_ID_ARRAY_LEN);
    UTIL_LOG_I("task_id [%s]", hex_str(mmi_info->task_id, C_MMI_ID_ARRAY_LEN));

    cJSON *root = cJSON_CreateObject();
    if (root == NULL) {
        UTIL_LOG_E("create root failed");
        return 0;
    }

    // 1 header
    cJSON *header = _gen_header(mmi_info->task_id, C_MMI_HEADER_ACTION_START);
    if (header == NULL) {
        UTIL_LOG_E("gen header failed");
        cJSON_Delete(root);
        return 0;
    }
    cJSON_AddItemToObject(root, "header", header);

    // 2 payload
    cJSON *payload = cJSON_CreateObject();
    if (payload == NULL) {
        UTIL_LOG_E("create payload failed");
        cJSON_Delete(root);
        return 0;
    }
    cJSON_AddItemToObject(root, "payload", payload);
    cJSON_AddStringToObject(payload, "task_group", "aigc");
    cJSON_AddStringToObject(payload, "task", "multimodal-generation");
    cJSON_AddStringToObject(payload, "function", "generation");

#if CONFIG_ENV_PRE
    // 北京预发
    // cJSON_AddStringToObject(payload, "model", "pre-xspeech-proxy-pre-bj");
    // 杭州预发
    cJSON_AddStringToObject(payload, "model", "pre-xspeech-proxy-pre");
#else
    cJSON_AddStringToObject(payload, "model", "multimodal-dialog");
#endif

    // 2.1 input
    cJSON *input = cJSON_CreateObject();
    if (input == NULL) {
        UTIL_LOG_E("create input failed");
        cJSON_Delete(root);
        return 0;
    }
    cJSON_AddItemToObject(payload, "input", input);
    cJSON_AddStringToObject(input, "workspace_id", mmi_info->ws_id);
    cJSON_AddStringToObject(input, "app_id", mmi_info->app_id);
    // cJSON_AddBoolToObject(input, "sandbox", true);                        // debug
    cJSON_AddStringToObject(input, "directive", C_MMI_MSG_STR_START);
    if (strlen(mmi_config->dialog_id)) {
        cJSON_AddStringToObject(input, "dialog_id", mmi_config->dialog_id);
    }

    // 2.2 parameters
    cJSON *parameters = cJSON_CreateObject();
    if (parameters == NULL) {
        UTIL_LOG_E("create parameters failed");
        cJSON_Delete(root);
        return 0;
    }
    cJSON_AddItemToObject(payload, "parameters", parameters);

    // 2.2.1 upstream
    cJSON *upstream = cJSON_CreateObject();
    if (upstream == NULL) {
        UTIL_LOG_E("create upstream failed");
        cJSON_Delete(root);
        return 0;
    }
    cJSON_AddItemToObject(parameters, "upstream", upstream);
    if (mmi_config->user_config.us_sample_rate) {
        cJSON_AddNumberToObject(upstream, "sample_rate", mmi_config->user_config.us_sample_rate);
    }
    cJSON_AddStringToObject(upstream, "type", c_mmi_get_upstream_type_str());
    cJSON_AddStringToObject(upstream, "mode", c_mmi_get_work_mode_str());
    cJSON_AddStringToObject(upstream, "audio_format", c_mmi_get_upstream_mode_str());
    if (mmi_config->user_config.work_mode == C_MMI_MODE_TAP2TALK) {
        cJSON_AddBoolToObject(upstream, "enable_server_vad_start", false);
    }
    if (mmi_config->user_config.vocabulary_id && strlen(mmi_config->user_config.vocabulary_id)) {
        cJSON_AddStringToObject(upstream, "vocabulary_id", mmi_config->user_config.vocabulary_id);
    }

    // 2.2.2 downstream
    cJSON *downstream = cJSON_CreateObject();
    if (downstream == NULL) {
        UTIL_LOG_E("create downstream failed");
        cJSON_Delete(root);
        return 0;
    }
    cJSON_AddItemToObject(parameters, "downstream", downstream);
    cJSON_AddStringToObject(downstream, "voice", mmi_config->user_config.voice_id);
    if (mmi_config->user_config.ds_sample_rate) {
        cJSON_AddNumberToObject(downstream, "sample_rate", mmi_config->user_config.ds_sample_rate);
    }
    cJSON_AddStringToObject(downstream, "audio_format", c_mmi_get_downstream_mode_str());
    if (mmi_config->user_config.volume) {
        cJSON_AddNumberToObject(downstream, "volume", mmi_config->user_config.volume);
    }
    if (mmi_config->user_config.speech_rate) {
        cJSON_AddNumberToObject(downstream, "speech_rate", mmi_config->user_config.speech_rate);
    }
    if (mmi_config->user_config.pitch_rate) {
        cJSON_AddNumberToObject(downstream, "pitch_rate", mmi_config->user_config.pitch_rate);
    }
    cJSON_AddStringToObject(downstream, "intermediate_text", c_mmi_get_text_mode_str());
    // cJSON_AddBoolToObject(downstream, "debug", true);                          // debug
    if (mmi_config->user_config.downstream_mode == C_MMI_STREAM_MODE_OPUS_OGG ||
            mmi_config->user_config.downstream_mode == C_MMI_STREAM_MODE_OPUS_RAW) {
        if (mmi_config->user_config.frame_size) {
            cJSON_AddNumberToObject(downstream, "frame_size", mmi_config->user_config.frame_size);
        }
        if (mmi_config->user_config.bit_rate) {
            cJSON_AddNumberToObject(downstream, "bit_rate", mmi_config->user_config.bit_rate);
        }
        if (mmi_config->user_config.enable_cbr) {
            cJSON_AddBoolToObject(downstream, "enable_cbr", true);
        }
    }
    if (mmi_config->user_config.transmit_rate_limit) {
        cJSON_AddNumberToObject(downstream, "transmit_rate_limit", mmi_config->user_config.transmit_rate_limit);
    } else {
        // 根据下行参数自行确定限速
        switch (mmi_config->user_config.downstream_mode) {
            case C_MMI_STREAM_MODE_PCM:
                // PCM 默认限速为 采样率 * 2
                cJSON_AddNumberToObject(downstream, "transmit_rate_limit", mmi_config->user_config.ds_sample_rate * 2);
                break;
            case C_MMI_STREAM_MODE_MP3:
                // MP3 24k采样率是 256k bps(当前是160k bps），16k采样率的是128k bps
                if (mmi_config->user_config.ds_sample_rate == 24000) {
                    cJSON_AddNumberToObject(downstream, "transmit_rate_limit", 20000);
                } else if (mmi_config->user_config.ds_sample_rate == 16000) {
                    cJSON_AddNumberToObject(downstream, "transmit_rate_limit", 16000);
                } else {
                    UTIL_LOG_E("unsupport sample_rate in mp3 [%d]", mmi_config->user_config.ds_sample_rate);
                }
                break;
            case C_MMI_STREAM_MODE_OPUS_RAW:
            case C_MMI_STREAM_MODE_OPUS_OGG:
                // opus 配置较多，默认限速 16kB
                cJSON_AddNumberToObject(downstream, "transmit_rate_limit", 16000);
                break;
            default:
                UTIL_LOG_E("unsupport downstream mode [%d]", mmi_config->user_config.downstream_mode);
                break;
        }
    }
    if (mmi_config->user_config.incremental_response) {
        cJSON_AddBoolToObject(downstream, "incremental_response", true);
    }

    // 2.2.3 client_info
    cJSON *client_info = cJSON_CreateObject();
    if (client_info == NULL) {
        UTIL_LOG_E("create client_info failed");
        cJSON_Delete(root);
        return 0;
    }
    cJSON_AddItemToObject(parameters, "client_info", client_info);
    if (mmi_config->user_config.user_id && strlen(mmi_config->user_config.user_id)) {
        cJSON_AddStringToObject(client_info, "user_id", mmi_config->user_config.user_id);
    } else {
        cJSON_AddStringToObject(client_info, "user_id", mmi_config->device_name);
    }

    // 2.2.3.0 signature
    if (c_license_is_enable()) {
        char timestamp[14];
        char *sign_str;
        int32_t err;

        sign_str = util_malloc(200);
        if (sign_str == NULL) {
            UTIL_LOG_E("malloc sign_str failed");
            return 0;
        }
#if CONFIG_PLATFORM_EC718PM || CONFIG_PLATFORM_ASR1606
        extern int32_t util_get_timestamp_ms_str(char* timestamp_str, int length);
        util_get_timestamp_ms_str(timestamp, sizeof(timestamp));
#else
        snprintf(timestamp, sizeof(timestamp), "%" PRId64, util_get_timestamp());
#endif
        err = c_license_mmi_gen_signature(sign_str, 200, timestamp, mmi_info->task_id);
        if (err) {
            UTIL_LOG_E("get signature failed");
            util_free(sign_str);
            return 0;
        }
    
        cJSON_AddItemToObject(client_info, "signature", cJSON_Parse(sign_str));
        util_free(sign_str);
    }

    // 2.2.3.1 device
    cJSON *device = cJSON_CreateObject();
    if (device == NULL) {
        UTIL_LOG_E("create device failed");
        cJSON_Delete(root);
        return 0;
    }
    cJSON_AddItemToObject(client_info, "device", device);
    cJSON_AddStringToObject(device, "uuid", mmi_config->device_name);

    // 2.2.3.2 network
    if (strlen(mmi_info->ip)) {
        cJSON *network = cJSON_CreateObject();
        if (network == NULL) {
            UTIL_LOG_E("create network failed");
            cJSON_Delete(root);
            return 0;
        }
        cJSON_AddItemToObject(client_info, "network", network);
        cJSON_AddStringToObject(network, "ip", mmi_info->ip);
    }

    // 2.2.3.3 location
    if ((mmi_info->longitude && mmi_info->latitude) || strlen(mmi_info->city)) {
        cJSON *location = cJSON_CreateObject();
        if (location == NULL) {
            UTIL_LOG_E("create location failed");
            cJSON_Delete(root);
            return 0;
        }
        cJSON_AddItemToObject(client_info, "location", location);
        if (mmi_info->longitude && mmi_info->latitude) {
            cJSON_AddNumberToObject(location, "longitude", mmi_info->longitude);
            cJSON_AddNumberToObject(location, "latitude", mmi_info->latitude);
        } else {
            cJSON_AddStringToObject(location, "city_name", mmi_info->city);
        }
    }
    // 2.2.4 biz_params
    if (mmi_info->prompt_param || mmi_info->biz_params) {
        cJSON *biz_params;

        if (mmi_info->biz_params) {
            biz_params = mmi_info->biz_params;
            mmi_info->biz_params = NULL;
        } else {
            biz_params = cJSON_CreateObject();
        }
        if (biz_params == NULL) {
            UTIL_LOG_E("create biz_params failed");
            if (mmi_info->biz_params) cJSON_Delete(mmi_info->biz_params);
            cJSON_Delete(root);
            return 0;
        }
        cJSON_AddItemToObject(parameters, "biz_params", biz_params);
        if (mmi_info->prompt_param) {
            cJSON_AddItemToObject(biz_params, "user_prompt_params", mmi_info->prompt_param);
            mmi_info->prompt_param = NULL;
        }

        if (strlen(mmi_config->user_config.story_voice_id)) {
            cJSON *user_defined_params;
            
            user_defined_params = cJSON_GetObjectItemCaseSensitive(biz_params, "user_defined_params");
            if (user_defined_params == NULL) {
                user_defined_params = cJSON_CreateObject();
                cJSON_AddItemToObject(biz_params, "user_defined_params", user_defined_params);
            }
            if (user_defined_params == NULL) {
                UTIL_LOG_E("create user_defined_params failed");
                cJSON_Delete(root);
                return 0;
            }
            cJSON *children_story = cJSON_CreateObject();
            if (children_story == NULL) {
                UTIL_LOG_E("create children_story failed");
                cJSON_Delete(root);
                return 0;
            }
            cJSON_AddStringToObject(children_story, "speaker_1_voice", mmi_config->user_config.story_voice_id);
            cJSON_AddItemToObject(user_defined_params, "children_story", children_story);
        }
    }
    
    // cJSON_AddStringToObject(biz_params, "user_defined_tokens", "obj");
    // cJSON_AddStringToObject(biz_params, "tool_prompts", "obj");

    char *out;
    out = cJSON_PrintUnformatted(root);
    cJSON_Delete(root);
    if (out == NULL) {
        UTIL_LOG_E("cJSON_PrintUnformatted failed");
        return 0;
    }
    UTIL_LOG_I("out [" PRI_SIZET "][%s]", strlen(out), out);
    if (size <= strlen(out)) {
        UTIL_LOG_E("data buffer err [%u/" PRI_SIZET "]", size, strlen(out));
        size = 0;
    } else {
        size = strlen(out);
        memcpy(data, out, size);
    }
    cJSON_free(out);
    return size;
}

static int32_t _cancel_req2rsp(void)
{
    mmi_info_t *mmi_info = c_mmi_get_info();

    if (mmi_info->cmd_flag & C_MMI_MSG_REQ2RESPOND_FLAG) {
        mmi_info->cmd_flag &= ~C_MMI_MSG_REQ2RESPOND_FLAG;
        if (mmi_info->req2rsp) {
            cJSON_Delete(mmi_info->req2rsp);
            mmi_info->req2rsp = NULL;
        }
        UTIL_LOG_D("cancel req2rsp");
    }
    return UTIL_SUCCESS;
}

static int32_t _cancel_update_info(void)
{
    mmi_info_t *mmi_info = c_mmi_get_info();
    if (mmi_info->cmd_flag & C_MMI_MSG_UPDATE_INFO_FLAG) {
        mmi_info->cmd_flag &= ~C_MMI_MSG_UPDATE_INFO_FLAG;
        if (mmi_info->biz_params) {
            cJSON_Delete(mmi_info->biz_params);
            mmi_info->biz_params = NULL;
        }
        UTIL_LOG_D("cancel biz_params");
    }
    return UTIL_SUCCESS;
}

static uint32_t _send_cmd_stop(char *data, uint32_t size)
{
    mmi_info_t *mmi_info = c_mmi_get_info();
    uint32_t send_size = 0;

    switch (mmi_info->state) {
        case C_MMI_STATE_NO_INIT:
            mmi_info->cmd_flag &= ~C_MMI_MSG_STOP_FLAG;
            UTIL_LOG_E("no init %d", mmi_info->state);
            break;
        case C_MMI_STATE_INIT:
        case C_MMI_STATE_WAIT_START:
        case C_MMI_STATE_STARTED:
        case C_MMI_STATE_LISTEN_PREPARE:
        case C_MMI_STATE_WAIT_RESTART:
            UTIL_LOG_D("wait %d", mmi_info->state);
            break;
        case C_MMI_STATE_WAIT_STOP:
        case C_MMI_STATE_WAIT_DEINIT:
            mmi_info->cmd_flag &= ~C_MMI_MSG_STOP_FLAG;
            UTIL_LOG_I("stop already [%d-%d]", mmi_info->speech_work, mmi_info->state);
            break;
        default:
            mmi_info->cmd_flag &= ~C_MMI_MSG_STOP_FLAG;
            send_size = _gen_cmd_common(data, size, C_MMI_MSG_STR_STOP);
            mmi_info->state = C_MMI_STATE_WAIT_STOP;
            mmi_info->last_cmd = C_MMI_MSG_STOP_FLAG;
            UTIL_LOG_I("send [Stop] [%d-%d] [%x]", mmi_info->speech_work, mmi_info->state, mmi_info->cmd_flag);
            break;
    }

    return send_size;
}

static uint32_t _send_cmd_start(char *data, uint32_t size)
{
    mmi_info_t *mmi_info = c_mmi_get_info();
    uint32_t send_size = 0;

    mmi_info->cmd_flag &= ~C_MMI_MSG_START_FLAG;
    switch (mmi_info->state) {
        case C_MMI_STATE_INIT:
            send_size = _gen_cmd_start(data, size);
            mmi_info->state = C_MMI_STATE_WAIT_START;
            mmi_info->last_cmd = C_MMI_MSG_START_FLAG;
            UTIL_LOG_I("send [run-task] [%d-%d] [%x]", mmi_info->speech_work, mmi_info->state, mmi_info->cmd_flag);
            break;
        default:
            UTIL_LOG_E("state err %d ,flag %x", mmi_info->state, mmi_info->cmd_flag);
            break;
    }

    return send_size;
}

static uint32_t _send_cmd_req2spk(char *data, uint32_t size)
{
    mmi_info_t *mmi_info = c_mmi_get_info();
    mmi_config_t *mmi_config = c_mmi_get_config();
    uint32_t send_size = 0;
    // static int64_t last_send_time = 0;

    switch (mmi_info->state) {
        case C_MMI_STATE_NO_INIT:
            mmi_info->cmd_flag &= ~C_MMI_MSG_REQ2SPK_FLAG;
            UTIL_LOG_E("no init %d", mmi_info->state);
            break;
        case C_MMI_STATE_INIT:
        case C_MMI_STATE_WAIT_START:
            UTIL_LOG_D("wait %d", mmi_info->state);
            util_msleep(10);
            break;
        case C_MMI_STATE_STARTED:
            if (mmi_info->cmd_flag & C_MMI_RESTART_FLAG && mmi_info->cmd_flag & C_MMI_MSG_REQ2SPK_FLAG) {
                mmi_info->cmd_flag &= ~C_MMI_RESTART_FLAG;
                mmi_info->cmd_flag &= ~C_MMI_MSG_REQ2SPK_FLAG;
                UTIL_LOG_W("clean restart & req2spk flag");
            }
            break;
        case C_MMI_STATE_WAIT_RESTART:
            mmi_info->cmd_flag &= ~C_MMI_MSG_REQ2SPK_FLAG;
            UTIL_LOG_D("already send");
            break;
        case C_MMI_STATE_WAIT_STOP:
        case C_MMI_STATE_WAIT_DEINIT:
            mmi_info->cmd_flag &= ~C_MMI_MSG_REQ2SPK_FLAG;
            UTIL_LOG_I("stop already [%d-%d]", mmi_info->speech_work, mmi_info->state);
            break;
        case C_MMI_STATE_LISTEN_PREPARE:
            mmi_info->cmd_flag &= ~C_MMI_MSG_REQ2SPK_FLAG;
            UTIL_LOG_I("ready to send [%d-%d]", mmi_info->speech_work, mmi_info->state);
            if (mmi_config->user_config.work_mode != C_MMI_MODE_DUPLEX) {
                mmi_info->cmd_flag |= C_MMI_MSG_SEND_SPEECH_FLAG;
            }
            break;
        case C_MMI_STATE_LISTENING:
            mmi_info->cmd_flag &= ~C_MMI_MSG_REQ2SPK_FLAG;
            // if (last_send_time && (util_now_ms() - last_send_time < C_MMI_REQ2SPK_TIMEOUT)) {
            //     UTIL_LOG_I("already listening [%d-%d]", mmi_info->speech_work, mmi_info->state);
            // } else {
            //     UTIL_LOG_I("last req is timeout [%d-%d]", mmi_info->speech_work, mmi_info->state);
            //     send_size = _gen_cmd_common(data, size, C_MMI_MSG_STR_REQ2SPK);
            //     last_send_time = util_now_ms();
            //     UTIL_LOG_I("send [RequestToSpeak] again [%d-%d] [%x]", mmi_info->speech_work, mmi_info->state, mmi_info->cmd_flag);
            // }
            mmi_info->cmd_flag |= C_MMI_MSG_STOP_SPEECH_FLAG;
            mmi_info->cmd_flag |= C_MMI_RESTART_FLAG;
            c_mmi_speech_set(0);
            UTIL_LOG_I("already listening, restart [%d-%d] [%x]", mmi_info->speech_work, mmi_info->state, mmi_info->cmd_flag);
            mmi_config->user_config.evt_cb(C_MMI_EVENT_SPEECH_RESTART, NULL);
            break;
        default:
            mmi_info->cmd_flag &= ~C_MMI_MSG_REQ2SPK_FLAG;
            send_size = _gen_cmd_common(data, size, C_MMI_MSG_STR_REQ2SPK);
            mmi_info->state = C_MMI_STATE_WAIT_RESTART;
            mmi_info->last_cmd = C_MMI_MSG_REQ2SPK_FLAG;
            // last_send_time = util_now_ms();
            UTIL_LOG_I("send [RequestToSpeak] [%d-%d] [%x]", mmi_info->speech_work, mmi_info->state, mmi_info->cmd_flag);
            break;
    }

    return send_size;
}

static uint32_t _send_cmd_speech(char *data, uint32_t size)
{
    mmi_info_t *mmi_info = c_mmi_get_info();
    mmi_config_t *mmi_config = c_mmi_get_config();
    uint32_t send_size = 0;

    mmi_info->cmd_flag &= ~C_MMI_MSG_SEND_SPEECH_FLAG;
    switch (mmi_info->state) {
        case C_MMI_STATE_LISTEN_PREPARE:
            send_size = _gen_cmd_common(data, size, C_MMI_MSG_STR_SEND_SPEECH);
            mmi_info->state = C_MMI_STATE_LISTENING;
            UTIL_LOG_I("send [SendSpeech] [%d-%d] [%x]", mmi_info->speech_work, mmi_info->state, mmi_info->cmd_flag);
            mmi_config->user_config.evt_cb(C_MMI_EVENT_SPEECH_START, NULL);
            break;
        default:
            UTIL_LOG_E("state err %d ,flag %x", mmi_info->state, mmi_info->cmd_flag);
            break;
    }

    return send_size;
}

static uint32_t _send_cmd_stop_speech(char *data, uint32_t size)
{
    mmi_info_t *mmi_info = c_mmi_get_info();
    uint32_t send_size = 0;

    switch (mmi_info->state) {
        case C_MMI_STATE_NO_INIT:
            mmi_info->cmd_flag &= ~C_MMI_MSG_STOP_SPEECH_FLAG;
            UTIL_LOG_E("no init %d", mmi_info->state);
            break;
        case C_MMI_STATE_INIT:
        case C_MMI_STATE_WAIT_START:
        case C_MMI_STATE_STARTED:
        case C_MMI_STATE_LISTEN_PREPARE:
        case C_MMI_STATE_WAIT_RESTART:
            // UTIL_LOG_D("wait %d", mmi_info->state);
            util_msleep(10);
            break;
        case C_MMI_STATE_WAIT_STOP:
        case C_MMI_STATE_WAIT_DEINIT:
            mmi_info->cmd_flag &= ~C_MMI_MSG_STOP_SPEECH_FLAG;
            UTIL_LOG_I("stop already [%d-%d]", mmi_info->speech_work, mmi_info->state);
            break;
        default:
            mmi_info->cmd_flag &= ~C_MMI_MSG_STOP_SPEECH_FLAG;
            send_size = _gen_cmd_common(data, size, C_MMI_MSG_STR_STOP_SPEECH);
            mmi_info->last_cmd = C_MMI_MSG_STOP_SPEECH_FLAG;
            UTIL_LOG_I("send [StopSpeech] [%d-%d] [%x]", mmi_info->speech_work, mmi_info->state, mmi_info->cmd_flag);
            break;
    }

    return send_size;
}

static uint32_t _send_cmd_req2rsp(char* data, uint32_t size)
{
    mmi_info_t* mmi_info = c_mmi_get_info();
    mmi_config_t *mmi_config = c_mmi_get_config();
    uint32_t send_size = 0;

    switch (mmi_info->state) {
        case C_MMI_STATE_NO_INIT:
            UTIL_LOG_E("no init %d", mmi_info->state);
            break;
        case C_MMI_STATE_INIT:
        case C_MMI_STATE_WAIT_START:
            UTIL_LOG_D("wait %d", mmi_info->state);
            break;
        case C_MMI_STATE_WAIT_STOP:
        case C_MMI_STATE_WAIT_DEINIT:
            UTIL_LOG_I("stop already [%d-%d]", mmi_info->speech_work, mmi_info->state);
            break;
        case C_MMI_STATE_LISTEN_PREPARE:
        case C_MMI_STATE_LISTENING:
        case C_MMI_STATE_IDLE:
        {
            mmi_info->cmd_flag &= ~C_MMI_MSG_REQ2RESPOND_FLAG;
            send_size = _gen_cmd_req2rsp(data, size);
            mmi_info->state = C_MMI_STATE_WAIT_THINK;
            mmi_info->last_cmd = C_MMI_MSG_REQ2RESPOND_FLAG;
            if (mmi_config->user_config.work_mode != C_MMI_MODE_DUPLEX) {
                c_mmi_speech_set(1);
                mmi_config->user_config.evt_cb(C_MMI_EVENT_ASR_END, NULL);
            }
            UTIL_LOG_I("send [RequestToRespond] [%d-%d] [%x]", mmi_info->speech_work, mmi_info->state, mmi_info->cmd_flag);
            return send_size;
        }
        case C_MMI_STATE_THINKING:
        case C_MMI_STATE_RESPONDING:
            UTIL_LOG_D("wait");
            // mmi_info->cmd_flag |= C_MMI_MSG_REQ2RESPOND_FLAG;
            return 0;
        default:
            UTIL_LOG_E("state err %d", mmi_info->state);
            break;
    }

    UTIL_LOG_D("cancel req2rsp in state %d", mmi_info->state);
    _cancel_req2rsp();
    return send_size;
}

static uint32_t _send_cmd_update_info(char* data, uint32_t size)
{
    mmi_info_t *mmi_info = c_mmi_get_info();
    uint32_t send_size = 0;

    switch (mmi_info->state) {
        case C_MMI_STATE_NO_INIT:
            UTIL_LOG_E("no init %d", mmi_info->state);
            break;
        case C_MMI_STATE_INIT:
        case C_MMI_STATE_WAIT_START:
            UTIL_LOG_D("wait %d", mmi_info->state);
            return 0;
        case C_MMI_STATE_WAIT_STOP:
        case C_MMI_STATE_WAIT_DEINIT:
            UTIL_LOG_I("stop already [%d-%d]", mmi_info->speech_work, mmi_info->state);
            break;
        case C_MMI_STATE_LISTEN_PREPARE:
        case C_MMI_STATE_LISTENING:
        case C_MMI_STATE_THINKING:
        case C_MMI_STATE_WAIT_THINK:
        case C_MMI_STATE_PLAYING:
        case C_MMI_STATE_RESPONDING:
        case C_MMI_STATE_WAIT_RESTART:
        case C_MMI_STATE_IDLE:
            {
            mmi_info->cmd_flag &= ~C_MMI_MSG_UPDATE_INFO_FLAG;
            send_size = _gen_cmd_update_info(data, size);
            UTIL_LOG_I("send [Update Info] [%d-%d] [%x]", mmi_info->speech_work, mmi_info->state, mmi_info->cmd_flag);
            return send_size;
        }
        default:
            UTIL_LOG_E("state err %d", mmi_info->state);
            break;
    }

    UTIL_LOG_D("cancel update info in state %d", mmi_info->state);
    _cancel_update_info();
    return send_size;
}

static uint32_t _send_evt_rsp_start(char *data, uint32_t size)
{
    mmi_info_t *mmi_info = c_mmi_get_info();
    uint32_t send_size = 0;

    mmi_info->cmd_flag &= ~C_MMI_MSG_RSP_START_FLAG;
    switch (mmi_info->state) {
        case C_MMI_STATE_NO_INIT:
            UTIL_LOG_E("no init %d", mmi_info->state);
            break;
        case C_MMI_STATE_INIT:
        case C_MMI_STATE_WAIT_START:
            UTIL_LOG_D("wait %d", mmi_info->state);
            break;
        case C_MMI_STATE_WAIT_STOP:
        case C_MMI_STATE_WAIT_DEINIT:
            UTIL_LOG_I("stop already [%d-%d]", mmi_info->speech_work, mmi_info->state);
            break;
        default:
            send_size = _gen_cmd_common(data, size, C_MMI_MSG_STR_RSP_START);
            UTIL_LOG_I("send [RspStart] [%d-%d] [%x]", mmi_info->speech_work, mmi_info->state, mmi_info->cmd_flag);
            break;
    }

    return send_size;
}

static uint32_t _send_evt_rsp_end(char *data, uint32_t size)
{
    mmi_info_t *mmi_info = c_mmi_get_info();
    uint32_t send_size = 0;

    mmi_info->cmd_flag &= ~C_MMI_MSG_RSP_END_FLAG;
    switch (mmi_info->state) {
        case C_MMI_STATE_NO_INIT:
            UTIL_LOG_E("no init %d", mmi_info->state);
            break;
        case C_MMI_STATE_INIT:
        case C_MMI_STATE_WAIT_START:
            UTIL_LOG_D("wait %d", mmi_info->state);
            break;
        case C_MMI_STATE_WAIT_STOP:
        case C_MMI_STATE_WAIT_DEINIT:
            UTIL_LOG_I("stop already [%d-%d]", mmi_info->speech_work, mmi_info->state);
            break;
        default:
            send_size = _gen_cmd_common(data, size, C_MMI_MSG_STR_RSP_END);
            UTIL_LOG_I("send [RspEnd] [%d-%d] [%x]", mmi_info->speech_work, mmi_info->state, mmi_info->cmd_flag);
            break;
    }
    // 一轮交互已经完整，复位状态，清除除restart以外的所有flag
    mmi_info->last_cmd = 0;
    mmi_info->cmd_flag &= ~C_MMI_RESTART_FLAG;

    return send_size;
}

static uint32_t _send_cmd_heartbeat(char *data, uint32_t size)
{
    mmi_info_t *mmi_info = c_mmi_get_info();
    uint32_t send_size = 0;

    mmi_info->cmd_flag &= ~C_MMI_MSG_HEARTBEAT_FLAG;
    switch (mmi_info->state) {
        case C_MMI_STATE_NO_INIT:
            UTIL_LOG_E("no init %d", mmi_info->state);
            break;
        case C_MMI_STATE_INIT:
        case C_MMI_STATE_WAIT_START:
            UTIL_LOG_D("wait %d", mmi_info->state);
            break;
        case C_MMI_STATE_WAIT_STOP:
        case C_MMI_STATE_WAIT_DEINIT:
            UTIL_LOG_I("stop already [%d-%d]", mmi_info->speech_work, mmi_info->state);
            break;
        default:
            send_size = _gen_cmd_common(data, size, C_MMI_MSG_STR_HEARTBEAT);
            UTIL_LOG_I("send [Heartbeat] [%d-%d] [%x]", mmi_info->speech_work, mmi_info->state, mmi_info->cmd_flag);
            break;
    }

    return send_size;
}

static int32_t _check_dialog_id(cJSON *output)
{
    mmi_config_t *mmi_config = c_mmi_get_config();

    if (strlen(mmi_config->dialog_id) == 0) {
        UTIL_LOG_E("local dialog_id is null");
        return UTIL_ERR_UNEXPECT;
    }

    cJSON *dialog_id = cJSON_GetObjectItemCaseSensitive(output, "dialog_id");
    if (cJSON_IsString(dialog_id) == 0 || strlen(dialog_id->valuestring) > C_MMI_DIALOG_ID_LEN) {
        UTIL_LOG_E("get dialog_id error");
        return UTIL_ERR_FAIL;
    }
    if (strcmp(dialog_id->valuestring, mmi_config->dialog_id)) {
        UTIL_LOG_E("dialog_id changed");
        return UTIL_ERR_UNEXPECT;
    }

    return UTIL_SUCCESS;
}

static int32_t _on_payload_event_start(cJSON *output)
{
    mmi_info_t *mmi_info = c_mmi_get_info();
    mmi_config_t *mmi_config = c_mmi_get_config();

    if (mmi_info->state != C_MMI_STATE_WAIT_START) {
        UTIL_LOG_E("state err %d", mmi_info->state);
        return UTIL_ERR_UNEXPECT;
    }

    // recv started, get dialog id
    if (strlen(mmi_config->dialog_id) == 0) {
        cJSON *dialog_id = cJSON_GetObjectItemCaseSensitive(output, "dialog_id");
        if (cJSON_IsString(dialog_id) == 0 || strlen(dialog_id->valuestring) > C_MMI_DIALOG_ID_LEN) {
            UTIL_LOG_E("get dialog_id error");
            return UTIL_ERR_FAIL;
        }

        memcpy(mmi_config->dialog_id, dialog_id->valuestring, strlen(dialog_id->valuestring) + 1);
        UTIL_LOG_I("get dialog_id[%s]", mmi_config->dialog_id);
        c_mmi_storage_set_dialog_id(mmi_config->dialog_id);
        c_mmi_storage_save();
    }

    mmi_info->state = C_MMI_STATE_STARTED;
    UTIL_LOG_I("recv [Started] [%d-%d]", mmi_info->speech_work, mmi_info->state);
    mmi_config->user_config.evt_cb(C_MMI_EVENT_SPEECH_READY, NULL);

    return UTIL_SUCCESS;
}

static int32_t _on_payload_event_state_change(cJSON *output)
{
    mmi_info_t *mmi_info = c_mmi_get_info();
    mmi_config_t *mmi_config = c_mmi_get_config();
    int32_t err;

    err = _check_dialog_id(output);
    if (err) return err;

    cJSON *state = cJSON_GetObjectItemCaseSensitive(output, "state");
    if (cJSON_IsString(state) == 0) {
        UTIL_LOG_E("get state error");
        return UTIL_ERR_FAIL;
    }

    if (strcmp(state->valuestring, C_MMI_RSP_STR_PAYLOAD_STATE_LISTENING) == 0) {
        switch (mmi_info->state) {
            case C_MMI_STATE_STARTED:
            case C_MMI_STATE_THINKING:
            case C_MMI_STATE_IDLE:
                break;
            case C_MMI_STATE_LISTENING:
                UTIL_LOG_D("Listening already");
                break;
            default:
                UTIL_LOG_W("recv [Listening], but state unexcept %d ,flag %x", mmi_info->state, mmi_info->cmd_flag);
        }
        
        if (mmi_config->user_config.work_mode == C_MMI_MODE_DUPLEX) {
            mmi_config->user_config.evt_cb(C_MMI_EVENT_SPEECH_PREPARE, &mmi_info->speech_work);
            // duplex模式下不用发send speech，直接发音频数据
            mmi_info->state = C_MMI_STATE_LISTENING;
            UTIL_LOG_I("recv [Listening][D] [%d-%d]", mmi_info->speech_work, mmi_info->state);
            mmi_config->user_config.evt_cb(C_MMI_EVENT_SPEECH_START, NULL);
        } else{
            mmi_info->state = C_MMI_STATE_LISTEN_PREPARE;
            mmi_config->user_config.evt_cb(C_MMI_EVENT_SPEECH_PREPARE, &mmi_info->speech_work);
            UTIL_LOG_I("recv [Listening] [%d-%d]", mmi_info->speech_work, mmi_info->state);

            if (mmi_info->cmd_flag & C_MMI_RESTART_FLAG) {
                UTIL_LOG_D("restart");
                c_mmi_speech_set(1);
                mmi_info->cmd_flag &= ~C_MMI_RESTART_FLAG;
            }

            if (mmi_info->speech_work) {
                mmi_info->cmd_flag |= C_MMI_MSG_SEND_SPEECH_FLAG;
            }
        }
    } else if (strcmp(state->valuestring, C_MMI_RSP_STR_PAYLOAD_STATE_THINKING) == 0) {
        if (mmi_info->state != C_MMI_STATE_WAIT_THINK) {
            if (mmi_info->state == C_MMI_STATE_WAIT_RESTART) {
                UTIL_LOG_D("wait restart");
                return UTIL_SUCCESS;
            }
            mmi_info->audio_recv_all = 0;
            UTIL_LOG_W("recv [Thinking], but state err %d ,flag %x", mmi_info->state, mmi_info->cmd_flag);
        }

        mmi_info->state = C_MMI_STATE_THINKING;
        UTIL_LOG_I("recv [Thinking] [%d-%d]", mmi_info->speech_work, mmi_info->state);
        if (mmi_info->speech_work == 0 && mmi_info->last_cmd != C_MMI_MSG_REQ2RESPOND_FLAG) {
            mmi_info->cmd_flag |= C_MMI_MSG_REQ2SPK_FLAG;
            UTIL_LOG_I("restart speech immediately [%d-%d] [%x]", mmi_info->speech_work, mmi_info->state, mmi_info->cmd_flag);
        } else {
            if (mmi_info->last_cmd == C_MMI_MSG_REQ2RESPOND_FLAG) {
                mmi_info->speech_work = 1;
                UTIL_LOG_D("wait req2rsp finish");
            }
            c_mmi_ringbuffer_reset(mmi_info->player_rb);
            UTIL_LOG_D("prepare player rb");
            mmi_info->audio_recv_data_size = 0;
        }
    } else if (strcmp(state->valuestring, C_MMI_RSP_STR_PAYLOAD_STATE_RESPONDING) == 0) {
        if (mmi_info->state != C_MMI_STATE_THINKING && mmi_info->state != C_MMI_STATE_RESPONDING) {
            if (mmi_info->state == C_MMI_STATE_WAIT_RESTART) {
                UTIL_LOG_D("wait restart");
                return UTIL_SUCCESS;
            }
            UTIL_LOG_W("recv [Responding], but state unexcept %d ,flag %x", mmi_info->state, mmi_info->cmd_flag);
            // 强制使能，以适配如TTS播报、新闻电台、翻译等场景
            c_mmi_speech_set(1);
        }

        mmi_info->state = C_MMI_STATE_RESPONDING;
        UTIL_LOG_I("recv [Responding][Audio Start] [%d-%d]", mmi_info->speech_work, mmi_info->state);

        // c_mmi_speech_set(1);
        mmi_config->user_config.evt_cb(C_MMI_EVENT_TTS_START, NULL);
    } else {
        UTIL_LOG_I("recv str unknown state [%s]", state->valuestring);
        return UTIL_ERR_FAIL;
    }

    return UTIL_SUCCESS;
}

static int32_t _on_payload_event_speech_start(cJSON *output)
{
    mmi_info_t *mmi_info = c_mmi_get_info();
    mmi_config_t *mmi_config = c_mmi_get_config();
    int32_t err;

    err = _check_dialog_id(output);
    if (err) return err;

    switch (mmi_info->state) {
        case C_MMI_STATE_NO_INIT:
        case C_MMI_STATE_INIT:
        case C_MMI_STATE_WAIT_START:
            UTIL_LOG_E("no start %d", mmi_info->state);
            return UTIL_ERR_UNEXPECT;
        case C_MMI_STATE_STARTED:
            UTIL_LOG_E("no support %d", mmi_info->state);
            return UTIL_ERR_UNSUPPORT;
        case C_MMI_STATE_LISTEN_PREPARE:
            if (mmi_config->user_config.work_mode == C_MMI_MODE_DUPLEX) {
                mmi_info->state = C_MMI_STATE_LISTENING;
                // listening continue 
            } else {
                UTIL_LOG_E("state err %d", mmi_info->state);
                return UTIL_ERR_UNEXPECT;
            }
        case C_MMI_STATE_WAIT_RESTART:
            UTIL_LOG_D("wait restart");
            return UTIL_SUCCESS;
        // case C_MMI_STATE_WAIT_THINK:
        // case C_MMI_STATE_THINKING:
        // case C_MMI_STATE_RESPONDING:
        // case C_MMI_STATE_PLAYING:
        // case C_MMI_STATE_IDLE:
        case C_MMI_STATE_LISTENING:
            UTIL_LOG_I("recv [SpeechStarted][ASR Start] [%d-%d]", mmi_info->speech_work, mmi_info->state);
            _cancel_req2rsp();
            if (mmi_info->speech_work) {
                mmi_config->user_config.evt_cb(C_MMI_EVENT_ASR_START, NULL);
            }
            return UTIL_SUCCESS;
        case C_MMI_STATE_WAIT_STOP:
        case C_MMI_STATE_WAIT_DEINIT:
            UTIL_LOG_E("dialog stop %d", mmi_info->state);
            return UTIL_ERR_FAIL;
        default:
            UTIL_LOG_E("state err %d", mmi_info->state);
            return UTIL_ERR_UNEXPECT;
    }
}

static int32_t _on_payload_event_speech_content(cJSON *output)
{
    mmi_info_t *mmi_info = c_mmi_get_info();
    mmi_config_t *mmi_config = c_mmi_get_config();
    int32_t err;

    err = _check_dialog_id(output);
    if (err) return err;

    if (mmi_info->state != C_MMI_STATE_LISTENING) {
        if (mmi_info->state == C_MMI_STATE_WAIT_RESTART) {
            UTIL_LOG_D("wait restart");
            return UTIL_SUCCESS;
        }
        if (mmi_info->takeover_mode == 0) {
            UTIL_LOG_W("state unexcept %d", mmi_info->state);
            // return UTIL_ERR_UNEXPECT;
        }
    }

    if (mmi_info->speech_work) {
        cJSON *text = cJSON_GetObjectItemCaseSensitive(output, C_MMI_RSP_STR_PAYLOAD_TEXT);
        cJSON *finished = cJSON_GetObjectItemCaseSensitive(output, C_MMI_RSP_STR_PAYLOAD_FINISHED);
        if (cJSON_IsBool(finished) == 0) {
            UTIL_LOG_E("analyze speech_content error");
            return UTIL_ERR_FAIL;
        }

        UTIL_LOG_D("recv [SpeechContent][ASR Text] [%d-%d]", mmi_info->speech_work, mmi_info->state);
        if (cJSON_IsTrue(finished)) {
            if (cJSON_IsString(text)) {
                mmi_config->user_config.evt_cb(C_MMI_EVENT_ASR_COMPLETE, text->valuestring);
            } else {
                mmi_config->user_config.evt_cb(C_MMI_EVENT_ASR_COMPLETE, NULL);
            }
        } else {
            if (cJSON_IsString(text)) {
                mmi_config->user_config.evt_cb(C_MMI_EVENT_ASR_INCOMPLETE, text->valuestring);
            } else {
                UTIL_LOG_E("analyze payload error");
                return UTIL_ERR_FAIL;
            }
        }
    }

    return UTIL_SUCCESS;
}

static int32_t _on_payload_event_speech_end(cJSON *output)
{
    mmi_info_t *mmi_info = c_mmi_get_info();
    mmi_config_t *mmi_config = c_mmi_get_config();
    int32_t err;

    err = _check_dialog_id(output);
    if (err) return err;

    // agent沉浸模式下会处于C_MMI_STATE_RESPONDING
    if (mmi_info->state != C_MMI_STATE_LISTENING && mmi_info->state != C_MMI_STATE_RESPONDING) {
        if (mmi_info->state == C_MMI_STATE_WAIT_RESTART) {
            UTIL_LOG_D("wait restart");
            return UTIL_SUCCESS;
        }
        UTIL_LOG_E("state err %d", mmi_info->state);
        return UTIL_ERR_UNEXPECT;
    }

    mmi_info->state = C_MMI_STATE_WAIT_THINK;
    UTIL_LOG_I("recv [SpeechEnded][ASR End] [%d-%d]", mmi_info->speech_work, mmi_info->state);

    if (mmi_info->speech_work) {
        mmi_config->user_config.evt_cb(C_MMI_EVENT_ASR_END, NULL);
    }

    return UTIL_SUCCESS;
}

static int32_t _on_payload_event_respond_start(cJSON *output)
{
    mmi_info_t *mmi_info = c_mmi_get_info();
    int32_t err;

    err = _check_dialog_id(output);
    if (err) return err;

    switch (mmi_info->state) {
        case C_MMI_STATE_WAIT_RESTART:
            UTIL_LOG_D("wait restart");
            return UTIL_SUCCESS;
        case C_MMI_STATE_THINKING:
        case C_MMI_STATE_RESPONDING:
            UTIL_LOG_I("recv [RespondingStarted][Audio Start] [%d-%d]", mmi_info->speech_work, mmi_info->state);
            mmi_info->cmd_flag |= C_MMI_MSG_RSP_START_FLAG;
            return UTIL_SUCCESS;
        default:
            UTIL_LOG_E("state err %d", mmi_info->state);
            return UTIL_ERR_UNEXPECT;
    }
}

static int32_t _on_payload_event_respond_content(cJSON *output)
{
    mmi_info_t *mmi_info = c_mmi_get_info();
    mmi_config_t *mmi_config = c_mmi_get_config();
    int32_t err;

    err = _check_dialog_id(output);
    if (err) return err;

    switch (mmi_info->state) {
        case C_MMI_STATE_WAIT_RESTART:
            UTIL_LOG_D("wait restart");
            return UTIL_SUCCESS;
        case C_MMI_STATE_LISTEN_PREPARE:
            if (mmi_info->last_cmd == C_MMI_MSG_STOP_SPEECH_FLAG) {
                UTIL_LOG_W("play continue");
                c_mmi_speech_set(1);
                mmi_info->state = C_MMI_STATE_RESPONDING;
            }
        case C_MMI_STATE_THINKING:
        case C_MMI_STATE_RESPONDING:
        case C_MMI_STATE_LISTENING:     // for vqa request
        case C_MMI_STATE_WAIT_THINK:    // 部分agent在进入仅下发一次 listening 和 thinking，请求tts合成也会是这个状态
            if (mmi_info->speech_work) {
                cJSON *response;
#if CONFIG_PLATFORM_EC718PM || CONFIG_PLATFORM_ASR1606
                response = cJSON_GetObjectItemCaseSensitive(output, C_MMI_RSP_STR_PAYLOAD_TEXT);
#else
                if (mmi_config->user_config.response_text) {
                    response = cJSON_GetObjectItemCaseSensitive(output, C_MMI_RSP_STR_PAYLOAD_TEXT);
                } else {
                    response = cJSON_GetObjectItemCaseSensitive(output, C_MMI_RSP_STR_PAYLOAD_SPOKEN);
                }
#endif
                cJSON *finished = cJSON_GetObjectItemCaseSensitive(output, C_MMI_RSP_STR_PAYLOAD_FINISHED);
                if (cJSON_IsString(response) == 0 || cJSON_IsBool(finished) == 0) {
                    UTIL_LOG_E("analyze rsp_content error");
                    return UTIL_ERR_FAIL;
                }

                UTIL_LOG_D("recv [RespondingContent][LLM Text] [%d-%d]", mmi_info->speech_work, mmi_info->state);
                if (cJSON_IsTrue(finished)) {
                    mmi_config->user_config.evt_cb(C_MMI_EVENT_LLM_COMPLETE, response->valuestring);
                } else {
                    mmi_config->user_config.evt_cb(C_MMI_EVENT_LLM_INCOMPLETE, response->valuestring);
                }

#if !CONFIG_PLATFORM_AIW626X
                cJSON *extra_info = cJSON_GetObjectItemCaseSensitive(output, "extra_info");
                if (cJSON_IsObject(extra_info)) {
                    c_mmi_cmd_analyze(extra_info);
                }
#endif

                // 如LLM返回指令中不包含TTS内容，关闭音频
                if (cJSON_IsTrue(finished) && strlen(response->valuestring) == 0 && mmi_config->user_config.work_mode != C_MMI_MODE_DUPLEX) {
                     UTIL_LOG_I("disable speech when no response");
                     c_mmi_speech_set(0);
                 }
            }
            return UTIL_SUCCESS;
        default:
            UTIL_LOG_E("state err %d", mmi_info->state);
            return UTIL_ERR_UNEXPECT;
    }
}

static int32_t _on_payload_event_respond_end(cJSON *output)
{
    mmi_info_t *mmi_info = c_mmi_get_info();
    mmi_config_t *mmi_config = c_mmi_get_config();
    int32_t err;

    err = _check_dialog_id(output);
    if (err) return err;

    if (mmi_info->state != C_MMI_STATE_RESPONDING) {
        if (mmi_info->state == C_MMI_STATE_WAIT_RESTART) {
            UTIL_LOG_D("wait restart");
            return UTIL_SUCCESS;
        }
        UTIL_LOG_E("state err %d", mmi_info->state);
        return UTIL_ERR_UNEXPECT;
    }

    mmi_info->state = C_MMI_STATE_PLAYING;
    mmi_info->audio_recv_all = 1;
    UTIL_LOG_I("recv [RespondingEnded][Audio End] [%d-%d]", mmi_info->speech_work, mmi_info->state);
    UTIL_LOG_D("recv audio data size [%d]", mmi_info->audio_recv_data_size);
    mmi_info->audio_recv_data_size = 0;
    mmi_config->user_config.evt_cb(C_MMI_EVENT_TTS_END, NULL);

    return UTIL_SUCCESS;
}

static int32_t _on_payload_event_request_accept(cJSON *output)
{
    mmi_info_t *mmi_info = c_mmi_get_info();
    mmi_config_t *mmi_config = c_mmi_get_config();
    int32_t err;

    err = _check_dialog_id(output);
    if (err) return err;

    switch (mmi_info->state) {
        case C_MMI_STATE_NO_INIT:
        case C_MMI_STATE_INIT:
        case C_MMI_STATE_WAIT_START:
            UTIL_LOG_E("no start %d", mmi_info->state);
            return UTIL_ERR_UNEXPECT;
        case C_MMI_STATE_STARTED:
            UTIL_LOG_E("no support %d", mmi_info->state);
            return UTIL_ERR_UNSUPPORT;
        case C_MMI_STATE_LISTEN_PREPARE:
        case C_MMI_STATE_LISTENING:
        case C_MMI_STATE_WAIT_THINK:
        case C_MMI_STATE_RESPONDING:
        case C_MMI_STATE_PLAYING:
        case C_MMI_STATE_IDLE:
            if (mmi_config->user_config.work_mode != C_MMI_MODE_DUPLEX) {
                UTIL_LOG_E("state err %d", mmi_info->state);
                return UTIL_ERR_UNEXPECT;
            }
        case C_MMI_STATE_THINKING:
            UTIL_LOG_I("recv [RequestAccepted] in req2rsp [%d-%d]", mmi_info->speech_work, mmi_info->state);
            return UTIL_SUCCESS;
        case C_MMI_STATE_WAIT_RESTART:
            mmi_info->state = C_MMI_STATE_STARTED;
            UTIL_LOG_I("recv [RequestAccepted] [%d-%d]", mmi_info->speech_work, mmi_info->state);
            return UTIL_SUCCESS;
        case C_MMI_STATE_WAIT_STOP:
        case C_MMI_STATE_WAIT_DEINIT:
            UTIL_LOG_E("dialog stop %d", mmi_info->state);
            return UTIL_ERR_FAIL;
        default:
            UTIL_LOG_E("state err %d", mmi_info->state);
            return UTIL_ERR_UNEXPECT;
    }
}

static int32_t _on_payload_event_heartbeat(cJSON *output)
{
    mmi_info_t *mmi_info = c_mmi_get_info();
    mmi_config_t *mmi_config = c_mmi_get_config();
    int32_t err;

    err = _check_dialog_id(output);
    if (err) return err;

    UTIL_LOG_I("recv [HeartBeat] [%d-%d]", mmi_info->speech_work, mmi_info->state);
    c_mmi_heartbeat_update(util_now_ms());
    mmi_config->user_config.evt_cb(C_MMI_EVENT_HEARTBEAT, NULL);

    return UTIL_SUCCESS;
}

static int32_t _on_payload_event_error(cJSON *output)
{
    mmi_info_t *mmi_info = c_mmi_get_info();
    mmi_config_t *mmi_config = c_mmi_get_config();
    int32_t err;

    err = _check_dialog_id(output);
    if (err) return err;

    UTIL_LOG_E("recv [Error] [%d-%d]", mmi_info->speech_work, mmi_info->state);
    cJSON *error_code = cJSON_GetObjectItemCaseSensitive(output, "error_code");
    if (mmi_config->user_config.work_mode == C_MMI_MODE_PUSH2TALK && error_code->valueint == 451 && mmi_info->state > C_MMI_STATE_LISTEN_PREPARE) {
        mmi_config->user_config.evt_cb(C_MMI_EVENT_ASR_END, NULL);
        c_mmi_speech_set(0);
        // mmi_info->state = C_MMI_STATE_LISTEN_PREPARE;
        UTIL_LOG_W("no asr in tap2talk [%d-%d]", mmi_info->speech_work, mmi_info->state);
    } else if (mmi_config->user_config.work_mode == C_MMI_MODE_TAP2TALK && error_code->valueint == 451 && mmi_info->state > C_MMI_STATE_LISTEN_PREPARE) {
        mmi_config->user_config.evt_cb(C_MMI_EVENT_ASR_END, NULL);
        c_mmi_speech_set(0);
    } else {
        UTIL_LOG_E("Error Code [%d], Error Name [%.*s], Error Message [%.*s]", cJSON_GetObjectItemCaseSensitive(output, "error_code")->valueint, PRINT_STR_LEN, \
            cJSON_GetObjectItemCaseSensitive(output, "error_name")->valuestring, PRINT_STR_LEN, cJSON_GetObjectItemCaseSensitive(output, "error_message")->valuestring);
        return UTIL_ERR_UNEXPECT;
    }

    return UTIL_SUCCESS;
}

static int32_t _analyze_payload(cJSON *payload)
{
    int32_t err;

    // analyze payload event
    cJSON *output = cJSON_GetObjectItemCaseSensitive(payload, "output");
    cJSON *event = cJSON_GetObjectItemCaseSensitive(output, C_MMI_RSP_STR_PAYLOAD_EVENT);
    if (cJSON_IsString(event) == 0) {
        UTIL_LOG_E("get payload event error");
        return UTIL_ERR_FAIL;
    }

    if (strcmp(event->valuestring, C_MMI_RSP_STR_PAYLOAD_EVENT_START) == 0) {
        err = _on_payload_event_start(output);
    } else if (strcmp(event->valuestring, C_MMI_RSP_STR_PAYLOAD_EVENT_CHANGE) == 0) {
        err = _on_payload_event_state_change(output);
    } else if (strcmp(event->valuestring, C_MMI_RSP_STR_PAYLOAD_EVENT_SPEECH_START) == 0) {
        err = _on_payload_event_speech_start(output);
    } else if (strcmp(event->valuestring, C_MMI_RSP_STR_PAYLOAD_EVENT_SPEECH_CONTENT) == 0) {
        err = _on_payload_event_speech_content(output);
    } else if (strcmp(event->valuestring, C_MMI_RSP_STR_PAYLOAD_EVENT_SPEECH_END) == 0) {
        err = _on_payload_event_speech_end(output);
    } else if (strcmp(event->valuestring, C_MMI_RSP_STR_PAYLOAD_EVENT_RESPOND_START) == 0) {
        err = _on_payload_event_respond_start(output);
    } else if (strcmp(event->valuestring, C_MMI_RSP_STR_PAYLOAD_EVENT_RESPOND_CONTENT) == 0) {
        err = _on_payload_event_respond_content(output);
    } else if (strcmp(event->valuestring, C_MMI_RSP_STR_PAYLOAD_EVENT_RESPOND_END) == 0) {
        err = _on_payload_event_respond_end(output);
    } else if (strcmp(event->valuestring, C_MMI_RSP_STR_PAYLOAD_EVENT_REQUEST_ACCEPT) == 0) {
        err = _on_payload_event_request_accept(output);
    } else if (strcmp(event->valuestring, C_MMI_RSP_STR_PAYLOAD_EVENT_HEARTBEAT) == 0) {
        err = _on_payload_event_heartbeat(output);
    } else if (strcmp(event->valuestring, C_MMI_RSP_STR_PAYLOAD_EVENT_ERROR) == 0) {
        err = _on_payload_event_error(output);
    } else{
        err = UTIL_ERR_UNEXPECT;
    }

    return err;
}

static char* _req2rsp_type_str(uint8_t req2rsp_type) {
    switch (req2rsp_type) {
        case C_MMI_REQ2RSP_PROMPT:
            return "prompt";
        case C_MMI_REQ2RSP_TRANSCRIPT:
            return "transcript";
        default:
            return "prompt";
    }
}

static int32_t _heartbeat_check(int64_t cur_time)
{
    mmi_info_t *mmi_info = c_mmi_get_info();
    mmi_config_t *mmi_config = c_mmi_get_config();

    if (_heartbeat_enable == 0) {
        UTIL_LOG_D("hb disable");
        return UTIL_SUCCESS;
    }

    if (mmi_info->last_hb_recv_time) {
        if (cur_time - mmi_info->last_hb_recv_time > C_MMI_HEARTBEAT_TIMEOUT) {
            UTIL_LOG_E("hb timeout, deinit");
            mmi_config->user_config.evt_cb(C_MMI_EVENT_DATA_DEINIT, NULL);
            c_mmi_deinit();
            return UTIL_ERR_TIMEOUT;
        }
    } else {
        c_mmi_heartbeat_update(cur_time);
    }

    if (mmi_info->last_hb_time == 0) {
        mmi_info->last_hb_time = cur_time;
    }

    return UTIL_SUCCESS;
}

static int32_t _heartbeat_sync(void)
{
    mmi_info_t *mmi_info = c_mmi_get_info();
    int64_t cur_time = util_now_ms();

    if (_heartbeat_enable == 0) {
        UTIL_LOG_D("hb disable");
        return UTIL_SUCCESS;
    }

    _heartbeat_check(cur_time);

    if (cur_time - mmi_info->last_hb_time > C_MMI_HEARTBEAT_TIME) {
        mmi_info->cmd_flag |= C_MMI_MSG_HEARTBEAT_FLAG;
        mmi_info->last_hb_time = cur_time;
        UTIL_LOG_I("send heartbeat [%d-%d] [%x]", mmi_info->speech_work, mmi_info->state, mmi_info->cmd_flag);
    }

    return UTIL_SUCCESS;
}

uint32_t c_mmi_get_send_data(uint8_t *opcode, uint8_t *data, uint32_t size)
{
    mmi_info_t *mmi_info = c_mmi_get_info();
    mmi_config_t *mmi_config = c_mmi_get_config();

    if (mmi_info->sdk_enable == 0) {
        UTIL_LOG_E("sdk not enable");
        return 0;
    }

    if (mmi_info->state == C_MMI_STATE_WAIT_DEINIT) {
        UTIL_LOG_D("wait deinit, send nothing");
        return 0;
    }

    // UTIL_LOG_D("flag %08x", mmi_info->cmd_flag);
    if (mmi_info->cmd_flag) {
        *opcode = WEBSOCKET_OPCODE_TEXT;

        if (mmi_info->cmd_flag & C_MMI_MSG_STOP_FLAG) {
            size = _send_cmd_stop((char *)data, size);
        } else if (mmi_info->cmd_flag & C_MMI_MSG_START_FLAG) {
            size = _send_cmd_start((char *)data, size);
        } else if (mmi_info->cmd_flag & C_MMI_MSG_STOP_SPEECH_FLAG) {
            size = _send_cmd_stop_speech((char *)data, size);
        } else if (mmi_info->cmd_flag & C_MMI_MSG_REQ2SPK_FLAG) {
            size = _send_cmd_req2spk((char *)data, size);
        } else if (mmi_info->cmd_flag & C_MMI_MSG_REQ2RESPOND_FLAG) {
            size = _send_cmd_req2rsp((char *)data, size);
        } else if (mmi_info->cmd_flag & C_MMI_MSG_SEND_SPEECH_FLAG) {
            size = _send_cmd_speech((char *)data, size);
        } else if (mmi_info->cmd_flag & C_MMI_MSG_UPDATE_INFO_FLAG) {
            size = _send_cmd_update_info((char *)data, size);
        } else if (mmi_info->cmd_flag & C_MMI_MSG_RSP_START_FLAG) {
            size = _send_evt_rsp_start((char *)data, size);
        } else if (mmi_info->cmd_flag & C_MMI_MSG_RSP_END_FLAG) {
            size = _send_evt_rsp_end((char *)data, size);
        } else if (mmi_info->cmd_flag & C_MMI_MSG_HEARTBEAT_FLAG) {
            size = _send_cmd_heartbeat((char *)data, size);
        } else if (mmi_info->cmd_flag & C_MMI_RESTART_FLAG) {
            // do nothing
            size = 0;
        } else {
            UTIL_LOG_E("unknown cmd flag [%x][%d]", mmi_info->cmd_flag, mmi_info->state);
            size = 0;
        }

        if (size) {
            // UTIL_LOG_D("send[%d][%s]", size, data);
        }
    } else {
        *opcode = WEBSOCKET_OPCODE_BINARY;

        if (mmi_config->user_config.work_mode == C_MMI_MODE_DUPLEX) {
            size = c_mmi_ringbuffer_get(mmi_info->recorder_rb, data, size);
        } else {
            if (mmi_info->state == C_MMI_STATE_LISTENING) {
                size = c_mmi_ringbuffer_get(mmi_info->recorder_rb, data, size);
            } else {
                size = 0;
            }
        }

        if (size) {
            static uint32_t send_audio_size = 0;
            send_audio_size += size;
            if (send_audio_size > 32000 * 5) {
                send_audio_size -= 32000 * 5;
                UTIL_LOG_D("send audio data, 32000 B * 5");
            }
            // UTIL_LOG_D("send[%d]", size);
            // UTIL_LOG_H("send", size, data);
        }
    }
    _heartbeat_sync();

    return size;
}

// typedef struct _ogg_header_t {
//     uint32_t capture_pattern;
//     uint8_t version;
//     uint8_t header_type;
//     uint64_t granule_position;
//     uint32_t bitstream_serial_number;
//     uint32_t page_sequence_number;
//     uint32_t crc;
//     uint8_t page_segments;
//     uint8_t segment_table[];
// } __attribute__((packed)) ogg_header_t;

// static bool _mmi_ogg_drop(uint8_t *src, uint32_t len)
// {
//     if (len < 8) return false;
//     if (memcmp((char *)src, "OpusHead", 8) == 0) return true;
//     if (memcmp((char *)src, "OpusTags", 8) == 0) return true;
//     return false;
// }

// static uint32_t _mmi_ogg_analyze(uint8_t *data, uint32_t size)
// {
//     ogg_header_t *ogg_header = (ogg_header_t *)data;
//     uint32_t offset_read = 0;
//     uint32_t offset_write = 0;
//     uint8_t drop_flag = 0;

//     if (ogg_header->capture_pattern != 0x5367674F) {
//         UTIL_LOG_E("invalid ogg header [%08X]", ogg_header->capture_pattern);
//         return 0;
//     }
//     if (ogg_header->version != 0) {
//         UTIL_LOG_E("invalid ogg version [%02X]", ogg_header->version);
//         return 0;
//     }
//     // UTIL_LOG_D("header_type [%02X]", ogg_header->header_type);
//     if (ogg_header->header_type == 0x02) {
//         drop_flag = 1;
//     }

//     while (offset_read < size) {
//         uint32_t page_size;
//         uint8_t i = 0;
//         uint8_t segment_size[4];    // 使用N字节存储page_segments对应的size，不使用malloc减少内存碎片化

//         // UTIL_LOG_W("offset_read [%d]", offset_read);
//         ogg_header = (ogg_header_t *) (data + offset_read);
//         page_size = ogg_header->page_segments;

//         if (ogg_header->page_segments > sizeof(segment_size)) {
//             UTIL_LOG_E("page_segments [%d] > %d", ogg_header->page_segments, sizeof(segment_size));
//             return 0;
//         }
//         memcpy(segment_size, ogg_header->segment_table, ogg_header->page_segments);

//         offset_read += sizeof(ogg_header_t) + ogg_header->page_segments;
//         while (i < page_size) {
//             if (drop_flag && _mmi_ogg_drop(data + offset_read, size - offset_read)) {
//                 char drop_name[9] = { 0 };
//                 memcpy(drop_name, data + offset_read, 8);
//                 UTIL_LOG_D("drop page [%s]", drop_name);
//             } else {
//                 memcpy(data + offset_write, data + offset_read, segment_size[i]);
//                 offset_write += segment_size[i];
//                 // UTIL_LOG_W("write [%d/%d] %d", segment_size[i], offset_write, drop_flag);
//             }
//             offset_read += segment_size[i];
//             i++;
//             // UTIL_LOG_D("[%d][%d/%d]", i, offset_read, size);
//         }
//     }

//     // UTIL_LOG_W("offset_write [%d]", offset_write);
//     return offset_write;
// }

uint32_t c_mmi_analyze_recv_data(uint8_t opcode, uint8_t *data, uint32_t size)
{
    mmi_info_t *mmi_info = c_mmi_get_info();
    cJSON *root = NULL;
    int32_t err = UTIL_SUCCESS;

    if (mmi_info->sdk_enable == 0 || size == 0) {
        return 0;
    }

    if (mmi_info->state == C_MMI_STATE_WAIT_DEINIT) {
        UTIL_LOG_W("wait deinit, ignore recv");
        return 0;
    }

    if (opcode == WEBSOCKET_OPCODE_TEXT) {
        UTIL_LOG_D("recv[%d][%s]", size, (char *)data);

        root = cJSON_Parse((char *)data);
        if (root == NULL) {
            UTIL_LOG_E("parse wss text failed");
            return 0;
        }
        cJSON *header = cJSON_GetObjectItemCaseSensitive(root, "header");
        cJSON *payload = cJSON_GetObjectItemCaseSensitive(root, "payload");
        if (header == NULL || payload == NULL) {
            UTIL_LOG_E("parse wss json failed");
            return 0;
        }

        // check task id
        cJSON *task_id = cJSON_GetObjectItemCaseSensitive(header, C_MMI_RSP_STR_HEADER_TASK_ID);
        if (cJSON_IsString(task_id) == 0) {
            UTIL_LOG_E("parse task_id error");
            return 0;
        }
        if (strcmp(task_id->valuestring, hex_str(mmi_info->task_id, C_MMI_ID_ARRAY_LEN))) {
            UTIL_LOG_E("task error [%s/%s]", task_id->valuestring, hex_str(mmi_info->task_id, C_MMI_ID_ARRAY_LEN));
            return 0;
        }
        
        // header event
        cJSON *event = cJSON_GetObjectItemCaseSensitive(header, C_MMI_RSP_STR_HEADER_EVENT);
        if (cJSON_IsString(event) == 0) {
            UTIL_LOG_E("parse header event error");
            return 0;
        }
        if (strcmp(event->valuestring, C_MMI_RSP_STR_HEADER_EVENT_START) == 0) {
            if (mmi_info->state == C_MMI_STATE_WAIT_START) {
                UTIL_LOG_I("recv [task-started] [%d-%d]", mmi_info->speech_work, mmi_info->state);
                err = UTIL_SUCCESS;
            } else {
                UTIL_LOG_E("state err %d", mmi_info->state);
                err = UTIL_ERR_UNEXPECT;
            }
        } else if (strcmp(event->valuestring, C_MMI_RSP_STR_HEADER_EVENT_GENERATE) == 0) {
            err = _analyze_payload(payload);
        }
    } else if (opcode == WEBSOCKET_OPCODE_BINARY) {
        if (mmi_info->speech_work == 0) {
            UTIL_LOG_D("drop[%d] in silent mode, [%d]", size, mmi_info->state);
        } else {
            if (mmi_info->state == C_MMI_STATE_RESPONDING || mmi_info->state == C_MMI_STATE_WAIT_THINK || mmi_info->state == C_MMI_STATE_THINKING) {
                // recv player data
                if (mmi_info->state == C_MMI_STATE_WAIT_THINK || mmi_info->state == C_MMI_STATE_THINKING) {
                    UTIL_LOG_W("recv [%d] in [%d], goto C_MMI_STATE_RESPONDING", size, mmi_info->state);
                    mmi_info->state = C_MMI_STATE_RESPONDING;
                }
                if (mmi_info->cmd_flag & C_MMI_MSG_REQ2SPK_FLAG) {
                    UTIL_LOG_W("wait to send req2spk, drop [%d]", size);
                } else {
                    // UTIL_LOG_D("rb info [%d]", mmi_info->player_rb->rb->remain_size);
                    size = c_mmi_ringbuffer_put(mmi_info->player_rb, data, size, true);
                    if (size == 0) {
                        UTIL_LOG_W("put zero!!!");
                    }
                    mmi_info->audio_recv_data_size += size;

                    static int64_t time = 0;
                    if (time == 0) {
                        time = util_now_ms();
                        UTIL_LOG_I("recv audio [%d]", size);
                    } else if (util_now_ms() - time > 1000) {
                        time = util_now_ms();
                        UTIL_LOG_D("recv audio [%d]", size);
                    }
                }
            } else if (mmi_info->state == C_MMI_STATE_WAIT_RESTART) {
                UTIL_LOG_D("wait restart, drop[%d]", size);
            } else {
                UTIL_LOG_W("drop[%d], state err %d", size, mmi_info->state);
            }
        }
    }
    _heartbeat_check(util_now_ms());

    if (root) cJSON_Delete(root);
    if (err) {
        if (mmi_info->cmd_flag & C_MMI_RESTART_FLAG) {
            UTIL_LOG_W("wait restart, ignore err");
        } else {
            mmi_info->state = C_MMI_STATE_IDLE;
            UTIL_LOG_E("analyze error[%d], [%d][%s]", err, size, (char *)data);
            if (c_mmi_get_work_mode() != C_MMI_MODE_DUPLEX) {
                UTIL_LOG_I("disable speech in push2talk/tap2talk");
                c_mmi_speech_set(0);
            }
        }
        return 0;
    } else {
        return size;
    }
}

uint8_t c_mmi_audio_recv_all(void)
{
    mmi_info_t *mmi_info = c_mmi_get_info();

    if (mmi_info->audio_recv_all && (mmi_info->state == C_MMI_STATE_IDLE || mmi_info->state == C_MMI_STATE_PLAYING || mmi_info->state == C_MMI_STATE_LISTEN_PREPARE || mmi_info->state == C_MMI_STATE_LISTENING)) {
        mmi_info->audio_recv_all = 0;
        mmi_info->cmd_flag |= C_MMI_MSG_RSP_END_FLAG;
        return 1;
    }
    return 0;
}

int32_t c_mmi_set_param_req2rsp(uint8_t type, char* text, cJSON* parameters)
{
    mmi_info_t *mmi_info = c_mmi_get_info();
    mmi_config_t *mmi_config = c_mmi_get_config();

    if (mmi_info->req2rsp) {
        UTIL_LOG_D("req2rsp exist, cannot set params");
        return UTIL_ERR_UNEXPECT;
    }

    mmi_info->req2rsp = cJSON_CreateObject();

    // 2.1 input
    cJSON *input = cJSON_CreateObject();
    if (input == NULL) {
        UTIL_LOG_E("create input failed");
        cJSON_Delete(mmi_info->req2rsp);
        cJSON_Delete(parameters);
        mmi_info->req2rsp = NULL;
        return UTIL_ERR_UNEXPECT;
    }
    cJSON_AddItemToObject(mmi_info->req2rsp, "input", input);
    cJSON_AddStringToObject(input, "directive", C_MMI_MSG_STR_REQ2RSP);
    cJSON_AddStringToObject(input, "dialog_id", mmi_config->dialog_id);
    cJSON_AddStringToObject(input, "type", _req2rsp_type_str(type));
    if (text) {
        cJSON_AddStringToObject(input, "text", text);
    }
    if (cJSON_IsObject(parameters)) {
        cJSON_AddItemToObject(mmi_info->req2rsp, "parameters", parameters);
    }
    // UTIL_LOG_D("state [%d]", mmi_info->state);
    if (mmi_info->state == C_MMI_STATE_LISTENING) {
        mmi_info->cmd_flag |= C_MMI_MSG_STOP_SPEECH_FLAG;
        UTIL_LOG_D("cmd_flag [%x]", mmi_info->cmd_flag);
    }
    mmi_info->cmd_flag |= C_MMI_MSG_REQ2RESPOND_FLAG;
    if (text) UTIL_LOG_D("text [%s]", text);
    return UTIL_SUCCESS;
}

int32_t c_mmi_update_images(cJSON* images)
{
    mmi_info_t* mmi_info = c_mmi_get_info();

    if (mmi_info->images) {
        UTIL_LOG_D("images exist, cannot set again");
        return UTIL_ERR_UNEXPECT;
    }

    mmi_info->images = images;
    mmi_info->cmd_flag |= C_MMI_MSG_UPDATE_INFO_FLAG;

    // UTIL_LOG_D("done");
    return UTIL_SUCCESS;
}

int32_t c_mmi_set_biz_params(cJSON* biz_params)
{
    mmi_info_t* mmi_info = c_mmi_get_info();

    if (mmi_info->biz_params) {
        UTIL_LOG_E("biz_params exist, cannot set again");
        return UTIL_ERR_UNEXPECT;
    }

    mmi_info->biz_params = biz_params;
    UTIL_LOG_I("done");
    return UTIL_SUCCESS;
}

int32_t c_mmi_update_biz_params(cJSON* biz_params)
{
    mmi_info_t* mmi_info = c_mmi_get_info();

    if (mmi_info->biz_params) {
        UTIL_LOG_E("biz_params exist, cannot set again");
        return UTIL_ERR_UNEXPECT;
    }

    mmi_info->biz_params = biz_params;
    mmi_info->cmd_flag |= C_MMI_MSG_UPDATE_INFO_FLAG;

    UTIL_LOG_I("done");
    return UTIL_SUCCESS;
}


int32_t c_mmi_question(char* text)
{
    return c_mmi_set_param_req2rsp(C_MMI_REQ2RSP_PROMPT, text, NULL);
}

int32_t c_mmi_tts(char* text)
{
    return c_mmi_set_param_req2rsp(C_MMI_REQ2RSP_TRANSCRIPT, text, NULL);
}

int32_t c_mmi_tool_call(char* text, char* json_str)
{
    if (text == NULL || strlen(text) == 0) {
        UTIL_LOG_E("text is NULL");
        return UTIL_ERR_INVALID_PARAM;
    }
    if (json_str == NULL) {
        UTIL_LOG_E("json_str is NULL");
        return UTIL_ERR_INVALID_PARAM;
    }

    cJSON *user_defined_params = cJSON_Parse(json_str);
    if (user_defined_params == NULL) {
        UTIL_LOG_E("json parse failed");
        return UTIL_ERR_FAIL;
    }

    cJSON* biz_params = cJSON_CreateObject();
    if (biz_params == NULL) {
        UTIL_LOG_E("biz_params create failed");
        return UTIL_ERR_FAIL;
    }
    cJSON_AddItemToObject(biz_params, "user_defined_params", user_defined_params);
    cJSON* parameters = cJSON_CreateObject();
    if (parameters == NULL) {
        UTIL_LOG_E("parameters create failed");
        cJSON_Delete(biz_params);
        return UTIL_ERR_FAIL;
    }
    cJSON_AddItemToObject(parameters, "biz_params", biz_params);
    return  c_mmi_set_param_req2rsp(C_MMI_REQ2RSP_PROMPT, text, parameters);
}

int32_t c_mmi_heartbeat_suspend(void)
{
    _heartbeat_enable = 0;
    UTIL_LOG_I("");
    return UTIL_SUCCESS;
}

int32_t c_mmi_heartbeat_resume(void)
{
    _heartbeat_enable = 1;
    UTIL_LOG_I("");
    return UTIL_SUCCESS;
}

static int64_t _last_speech_time = 0;
int32_t c_mmi_speech_start(void)
{
    mmi_info_t *mmi_info = c_mmi_get_info();
    mmi_config_t *mmi_config = c_mmi_get_config();
    int64_t cur_time = util_now_ms();

    if (mmi_config->user_config.work_mode == C_MMI_MODE_DUPLEX) {
        UTIL_LOG_E("unsupport in duplex");
        return UTIL_ERR_FAIL;
    }

    if (_last_speech_time && cur_time > _last_speech_time && cur_time - _last_speech_time < 1000) {
        UTIL_LOG_W("drop start speech");
        return UTIL_ERR_BUSY;
    }

    if (mmi_info->last_cmd == C_MMI_MSG_REQ2RESPOND_FLAG) {
        UTIL_LOG_I("wait last request finish");
        //return UTIL_ERR_BUSY;   //add by dsf
    }

    if (mmi_info->takeover_mode) {
        UTIL_LOG_W("ignore start speech");
        return UTIL_ERR_UNSUPPORT;
    }
    _last_speech_time = cur_time;

    c_mmi_ringbuffer_reset(mmi_info->recorder_rb);
    c_mmi_ringbuffer_reset(mmi_info->player_rb);
    mmi_info->cmd_flag |= C_MMI_MSG_REQ2SPK_FLAG;
    mmi_info->cmd_flag &= ~C_MMI_MSG_STOP_SPEECH_FLAG;
    c_mmi_speech_set(1);
    UTIL_LOG_I("done [%d-%d] [%x]", mmi_info->speech_work, mmi_info->state, mmi_info->cmd_flag);
    return UTIL_SUCCESS;
}

int32_t c_mmi_speech_end(void)
{
    mmi_info_t *mmi_info = c_mmi_get_info();
    mmi_config_t *mmi_config = c_mmi_get_config();

    if (mmi_config->user_config.work_mode == C_MMI_MODE_DUPLEX) {
        UTIL_LOG_E("unsupport in duplex");
        return UTIL_ERR_FAIL;
    }

    if (c_mmi_get_work_mode() != C_MMI_MODE_PUSH2TALK) {
        UTIL_LOG_E("not push2talk mode, unsupported");
        return UTIL_ERR_UNSUPPORT;
    }

    mmi_info->cmd_flag &= ~C_MMI_RESTART_FLAG;
    if ((mmi_info->state == C_MMI_STATE_WAIT_RESTART) && (mmi_info->cmd_flag & C_MMI_MSG_REQ2SPK_FLAG)) {
        mmi_info->cmd_flag &= ~C_MMI_MSG_REQ2SPK_FLAG;
        mmi_info->cmd_flag &= ~C_MMI_MSG_STOP_SPEECH_FLAG;
    } else {
        mmi_info->cmd_flag |= C_MMI_MSG_STOP_SPEECH_FLAG;
    }

    UTIL_LOG_I("done [%d-%d] [%x]", mmi_info->speech_work, mmi_info->state, mmi_info->cmd_flag);
    return UTIL_SUCCESS;
}

int32_t c_mmi_speech_pause(void)
{
    mmi_info_t *mmi_info = c_mmi_get_info();
    mmi_config_t *mmi_config = c_mmi_get_config();
    int64_t cur_time = util_now_ms();

    if (mmi_config->user_config.work_mode == C_MMI_MODE_DUPLEX) {
        UTIL_LOG_E("unsupport in duplex");
        return UTIL_ERR_FAIL;
    }

    if (_last_speech_time && cur_time > _last_speech_time && cur_time - _last_speech_time < 1000) {
        UTIL_LOG_W("wait");
        util_msleep(cur_time - _last_speech_time + 200);
    }
    _last_speech_time = util_now_ms();

    if ((mmi_info->state == C_MMI_STATE_WAIT_RESTART) && (mmi_info->cmd_flag & C_MMI_MSG_REQ2SPK_FLAG)) {
        mmi_info->cmd_flag &= ~C_MMI_MSG_REQ2SPK_FLAG;
        mmi_info->cmd_flag &= ~C_MMI_MSG_STOP_SPEECH_FLAG;
    } else {
        if (mmi_info->speech_work) {
            mmi_info->cmd_flag |= C_MMI_MSG_STOP_SPEECH_FLAG;
        } else {
            UTIL_LOG_I("speech not work");
        }
    }
    c_mmi_speech_set(0);

    UTIL_LOG_I("done [%d-%d] [%x]", mmi_info->speech_work, mmi_info->state, mmi_info->cmd_flag);
    return UTIL_SUCCESS;
}

int32_t c_mmi_start_speech(void)
{
    return c_mmi_speech_start();
}

int32_t c_mmi_stop_speech(void)
{
    return c_mmi_speech_end();
}

int32_t c_mmi_pause_task(void)
{
    return c_mmi_speech_pause();
}
