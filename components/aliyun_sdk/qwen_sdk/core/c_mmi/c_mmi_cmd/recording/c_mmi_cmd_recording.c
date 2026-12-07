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

#include "c_mmi_cmd.h"
#include "c_mmi_cmd_recording.h"

static uint8_t _log_level = UTIL_LOG_LV_DEFAULT;

#define C_MMI_CMD_AUDIO_TYPE_INTERNAL_STR   "内部"
#define C_MMI_CMD_AUDIO_TYPE_EXTERNAL_STR   "外部"
#define C_MMI_CMD_AUDIO_TYPE_CALL_STR       "通话"

static c_mmi_cmd_event_callback _recording_cb = NULL;

// 多模态链路: audio_recording 参数解析
static int32_t _mm_parse_audio_recording_params(cJSON *p_cjson, c_mmi_cmd_recording_param_t *out)
{
    if (p_cjson == NULL || out == NULL) {
        return UTIL_ERR_FAIL;
    }
    memset(out, 0, sizeof(*out));
    out->audio_type = C_MMI_CMD_AUDIO_TYPE_UNKNOWN;
    uint32_t param_size = cJSON_GetArraySize(p_cjson);

    for (uint32_t i = 0; i < param_size; i++) {
        cJSON *param = cJSON_GetArrayItem(p_cjson, i);
        if (cJSON_IsObject(param)) {
            cJSON *name = cJSON_GetObjectItemCaseSensitive(param, "name");
            cJSON *value = cJSON_GetObjectItemCaseSensitive(param, "normValue");
            if (!cJSON_IsString(value)) {
                value = cJSON_GetObjectItemCaseSensitive(param, "value");
            }

            if (cJSON_IsString(name) && cJSON_IsString(value)) {
                UTIL_LOG_D("name [%s] value [%s]", name->valuestring, value->valuestring);
                if (strcmp(name->valuestring, "audio_type") == 0) {
                    if (strcmp(value->valuestring, C_MMI_CMD_AUDIO_TYPE_INTERNAL_STR) == 0) {
                        out->audio_type = C_MMI_CMD_AUDIO_TYPE_INTERNAL;
                    } else if (strcmp(value->valuestring, C_MMI_CMD_AUDIO_TYPE_EXTERNAL_STR) == 0) {
                        out->audio_type = C_MMI_CMD_AUDIO_TYPE_EXTERNAL;
                    } else if (strcmp(value->valuestring, C_MMI_CMD_AUDIO_TYPE_CALL_STR) == 0) {
                        out->audio_type = C_MMI_CMD_AUDIO_TYPE_CALL;
                    }
                }
            }
        }
    }
    return UTIL_SUCCESS;
}

// 多模态链路: audio_recording
static int32_t _mm_audio_recording_func(char *json_str, char *req_id)
{
    cJSON *root = cJSON_Parse(json_str);

    if (root == NULL || cJSON_GetArraySize(root) == 0) {
        if (_recording_cb) _recording_cb(C_MMI_CMD_RECORDING_AUDIO, req_id, NULL);
        UTIL_LOG_D("audio_recording_func (no params)");
        if (root) cJSON_Delete(root);
        return UTIL_SUCCESS;
    }

    c_mmi_cmd_recording_param_t param = {0};
    if (_mm_parse_audio_recording_params(root, &param) != UTIL_SUCCESS) {
        cJSON_Delete(root);
        return UTIL_ERR_FAIL;
    }
    if (_recording_cb) _recording_cb(C_MMI_CMD_RECORDING_AUDIO, req_id, &param);
    UTIL_LOG_D("audio_recording_func type=%u", param.audio_type);
    cJSON_Delete(root);
    return UTIL_SUCCESS;
}

// 多模态链路: quit_audio_recording
static int32_t _mm_quit_audio_recording_func(char *json_str, char *req_id)
{
    (void)json_str;
    if (_recording_cb) _recording_cb(C_MMI_CMD_RECORDING_QUIT_AUDIO, req_id, NULL);
    UTIL_LOG_D("quit_audio_recording_func");
    return UTIL_SUCCESS;
}

// 多模态链路: stop_audio_recording
static int32_t _mm_stop_audio_recording_func(char *json_str, char *req_id)
{
    (void)json_str;
    if (_recording_cb) _recording_cb(C_MMI_CMD_RECORDING_STOP_AUDIO, req_id, NULL);
    UTIL_LOG_D("stop_audio_recording_func");
    return UTIL_SUCCESS;
}

// 语音应用链路: AUDIO_recording
static int32_t _ao_audio_recording_func(char *param, char *req_id)
{
    (void)param;
    if (_recording_cb) _recording_cb(C_MMI_CMD_RECORDING_AUDIO, req_id, NULL);
    UTIL_LOG_D("AUDIO_recording");
    return UTIL_SUCCESS;
}

// 语音应用链路: STOP_AUDIO_recording
static int32_t _ao_stop_audio_recording_func(char *param, char *req_id)
{
    (void)param;
    if (_recording_cb) _recording_cb(C_MMI_CMD_RECORDING_STOP_AUDIO, req_id, NULL);
    UTIL_LOG_D("STOP_AUDIO_recording");
    return UTIL_SUCCESS;
}

int32_t c_mmi_cmd_recording_register(c_mmi_cmd_event_callback cb)
{
    _recording_cb = cb;

    // 多模态链路
    c_mm_cmd_register(C_MM_DOMAIN_GEN_CMD_STR, "audio_recording",      _mm_audio_recording_func);
    c_mm_cmd_register(C_MM_DOMAIN_GEN_CMD_STR, "quit_audio_recording", _mm_quit_audio_recording_func);
    c_mm_cmd_register(C_MM_DOMAIN_GEN_CMD_STR, "stop_audio_recording", _mm_stop_audio_recording_func);

    // 语音应用链路
    c_ao_cmd_register("AUDIO_recording",      _ao_audio_recording_func);
    c_ao_cmd_register("STOP_AUDIO_recording", _ao_stop_audio_recording_func);

    UTIL_LOG_I("done");
    return UTIL_SUCCESS;
}
