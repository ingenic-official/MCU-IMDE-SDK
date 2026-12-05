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
#include "c_mmi_cmd_music_radio.h"

static uint8_t _log_level = UTIL_LOG_LV_DEFAULT;

static c_mmi_cmd_event_callback _music_cb = NULL;

// 通用参数解析函数
// - JSON Array: [{name: "music_info", normValue: "xxx"}, ...] (多模态链路)
static int32_t _parse_params(cJSON *p_cjson, c_mmi_cmd_music_radio_param_t *out)
{
    if (p_cjson == NULL || out == NULL) {
        return UTIL_ERR_FAIL;
    }

    memset(out, 0, sizeof(*out));

    if (cJSON_IsArray(p_cjson)) {
        // 多模态链路: JSON Array 格式
        uint32_t param_size = cJSON_GetArraySize(p_cjson);
        for (uint32_t i = 0; i < param_size; i++) {
            cJSON *param = cJSON_GetArrayItem(p_cjson, i);
            if (cJSON_IsObject(param)) {
                cJSON *name = cJSON_GetObjectItemCaseSensitive(param, "name");
                cJSON *value = cJSON_GetObjectItemCaseSensitive(param, "normValue");
                if (cJSON_IsString(value) == 0) {
                    return UTIL_ERR_FAIL;
                }
                if (cJSON_IsString(name) && cJSON_IsString(value)) {
                    UTIL_LOG_D("name [%s] value [%s]", name->valuestring, value->valuestring);
                    if (strncmp(name->valuestring, "music_info", strlen("music_info")) == 0) {
                        cJSON *normValue = cJSON_Parse(value->valuestring);
                        cJSON *songName = cJSON_GetObjectItemCaseSensitive(normValue, "songName");
                        cJSON *audios = cJSON_GetObjectItemCaseSensitive(normValue, "audios");
                        UTIL_LOG_D("cJSON [%p/%p/%p]", normValue, songName, audios);
                        if (cJSON_IsString(songName)) {
                            memcpy(out->name, songName->valuestring, min(strlen(songName->valuestring) + 1, C_MMI_CMD_MUSIC_RADIO_PARAM_LEN));
                            out->name[C_MMI_CMD_MUSIC_RADIO_PARAM_LEN - 1] = '\0';
                        } else {
                            UTIL_LOG_W("no songName");
                            out->name[0] = '\0';
                        }
                        if (cJSON_IsString(audios)) {
                            memcpy(out->url, audios->valuestring, min(strlen(audios->valuestring) + 1, C_MMI_CMD_MUSIC_RADIO_URL_LEN));
                            out->url[C_MMI_CMD_MUSIC_RADIO_URL_LEN - 1] = '\0';
                        } else {
                            UTIL_LOG_W("no audios");
                            out->url[0] = '\0';
                        }
                        cJSON_Delete(normValue);
                    }
                }
            }
        }
    } else {
        return UTIL_ERR_FAIL;
    }

    return UTIL_SUCCESS;
}

static int32_t _mm_play_music_func(char *json_str, char *req_id)
{
    cJSON *root = cJSON_Parse(json_str);
    c_mmi_cmd_music_radio_param_t param = {0};

    if (root == NULL || _parse_params(root, &param) != UTIL_SUCCESS) {
        if (root) cJSON_Delete(root);
        return UTIL_ERR_FAIL;
    }

    if (_music_cb) _music_cb(C_MMI_CMD_MUSIC_RADIO_PLAY, req_id, &param);
    UTIL_LOG_D("open_music_radio");
    cJSON_Delete(root);

    return UTIL_SUCCESS;
}

int32_t c_mmi_cmd_music_radio_register(c_mmi_cmd_event_callback cb)
{
    _music_cb = cb;

    c_mm_cmd_register(C_MM_DOMAIN_MUSIC_RADIO_STR, "play_music", _mm_play_music_func);

    UTIL_LOG_I("done");
    return UTIL_SUCCESS;
}
