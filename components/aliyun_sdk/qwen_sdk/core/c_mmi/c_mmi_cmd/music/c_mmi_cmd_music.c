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
#include "c_mmi_cmd_music.h"

static uint8_t _log_level = UTIL_LOG_LV_DEFAULT;

#define C_MMI_CMD_MUSIC_SORT_NEW_STR    "最新"
#define C_MMI_CMD_MUSIC_SORT_HOT_STR    "最热"

static c_mmi_cmd_event_callback _music_cb = NULL;

// 公共字段赋值函数
static void _set_param_field(const char *name, const char *value, c_mmi_cmd_music_param_t *out)
{
    if (strcmp(name, "song") == 0) {
        snprintf(out->song, C_MMI_CMD_MUSIC_PARAM_LEN, "%s", value);
    } else if (strcmp(name, "artist") == 0) {
        snprintf(out->artist, C_MMI_CMD_MUSIC_PARAM_LEN, "%s", value);
    } else if (strcmp(name, "album") == 0) {
        snprintf(out->album, C_MMI_CMD_MUSIC_PARAM_LEN, "%s", value);
    } else if (strcmp(name, "style") == 0) {
        snprintf(out->style, C_MMI_CMD_MUSIC_PARAM_LEN, "%s", value);
    } else if (strcmp(name, "language") == 0) {
        snprintf(out->language, C_MMI_CMD_MUSIC_PARAM_LEN, "%s", value);
    } else if (strcmp(name, "general_tag") == 0) {
        snprintf(out->general_tag, C_MMI_CMD_MUSIC_PARAM_LEN, "%s", value);
    } else if (strcmp(name, "era") == 0) {
        snprintf(out->era, C_MMI_CMD_MUSIC_PARAM_LEN, "%s", value);
    } else if (strcmp(name, "music_type") == 0) {
        snprintf(out->music_type, C_MMI_CMD_MUSIC_PARAM_LEN, "%s", value);
    } else if (strcmp(name, "media_name") == 0) {
        snprintf(out->media_name, C_MMI_CMD_MUSIC_PARAM_LEN, "%s", value);
    } else if (strcmp(name, "sort") == 0) {
        if (strcmp(value, C_MMI_CMD_MUSIC_SORT_NEW_STR) == 0) {
            out->sort = C_MMI_CMD_MUSIC_SORT_NEW;
        } else if (strcmp(value, C_MMI_CMD_MUSIC_SORT_HOT_STR) == 0) {
            out->sort = C_MMI_CMD_MUSIC_SORT_HOT;
        } else {
            out->sort = C_MMI_CMD_MUSIC_SORT_UNKNOWN;
        }
    }
}

// 通用参数解析函数，支持两种JSON格式：
// - JSON Array: [{name: "song", value: "xxx"}, ...] (多模态链路)
// - JSON Object: {song: "xxx", artist: "yyy"} (语音应用链路)
static int32_t _parse_params(cJSON *p_cjson, c_mmi_cmd_music_param_t *out)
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
                if (!cJSON_IsString(value)) {
                    value = cJSON_GetObjectItemCaseSensitive(param, "value");
                }
                if (cJSON_IsString(name) && cJSON_IsString(value)) {
                    UTIL_LOG_D("name [%s] value [%s]", name->valuestring, value->valuestring);
                    _set_param_field(name->valuestring, value->valuestring, out);
                }
            }
        }
    } else if (cJSON_IsObject(p_cjson)) {
        // 语音应用链路: JSON Object 格式
        static const char *field_names[] = {
            "song", "artist", "album", "style", "language",
            "general_tag", "era", "music_type", "media_name", "sort"
        };
        for (uint32_t i = 0; i < sizeof(field_names) / sizeof(field_names[0]); i++) {
            cJSON *item = cJSON_GetObjectItem(p_cjson, field_names[i]);
            if (cJSON_IsString(item)) {
                _set_param_field(field_names[i], item->valuestring, out);
            }
        }
    } else {
        return UTIL_ERR_FAIL;
    }

    return UTIL_SUCCESS;
}

// 多模态链路: play_music
static int32_t _mm_play_music_func(char *json_str, char *req_id)
{
    cJSON *root = cJSON_Parse(json_str);
    c_mmi_cmd_music_param_t param = {0};

    if (root == NULL || _parse_params(root, &param) != UTIL_SUCCESS) {
        if (root) cJSON_Delete(root);
        return UTIL_ERR_FAIL;
    }

    if (_music_cb) _music_cb(C_MMI_CMD_MUSIC_PLAY, req_id, &param);
    UTIL_LOG_D("play_music");
    cJSON_Delete(root);

    return UTIL_SUCCESS;
}

// 多模态链路: play_daily_playlist
static int32_t _mm_play_daily_playlist_func(char *json_str, char *req_id)
{
    (void)json_str;
    if (_music_cb) _music_cb(C_MMI_CMD_MUSIC_PLAY_DAILY_PLAYLIST, req_id, NULL);
    UTIL_LOG_D("play_daily_playlist");
    return UTIL_SUCCESS;
}

// 多模态链路: play_my_collection
static int32_t _mm_play_my_collection_func(char *json_str, char *req_id)
{
    (void)json_str;
    if (_music_cb) _music_cb(C_MMI_CMD_MUSIC_PLAY_MY_COLLECTION, req_id, NULL);
    UTIL_LOG_D("play_my_collection");
    return UTIL_SUCCESS;
}

// 多模态链路: play_randomly
static int32_t _mm_play_randomly_func(char *json_str, char *req_id)
{
    (void)json_str;
    if (_music_cb) _music_cb(C_MMI_CMD_MUSIC_PLAY_RANDOMLY, req_id, NULL);
    UTIL_LOG_D("play_randomly");
    return UTIL_SUCCESS;
}

// 多模态链路: like
static int32_t _mm_like_func(char *json_str, char *req_id)
{
    (void)json_str;
    if (_music_cb) _music_cb(C_MMI_CMD_MUSIC_LIKE, req_id, NULL);
    UTIL_LOG_D("like");
    return UTIL_SUCCESS;
}

// 语音应用链路: PLAY_music
static int32_t _ao_play_music_func(char *param, char *req_id)
{
    cJSON *root = cJSON_Parse(param);
    c_mmi_cmd_music_param_t music_param = {0};

    if (root == NULL) {
        UTIL_LOG_E("cJSON_Parse failed [%s]", param);
        return UTIL_ERR_FAIL;
    }

    if (_parse_params(root, &music_param) != UTIL_SUCCESS) {
        cJSON_Delete(root);
        UTIL_LOG_E("parse_params failed");
        return UTIL_ERR_FAIL;
    }

    if (_music_cb) _music_cb(C_MMI_CMD_MUSIC_PLAY, req_id, &music_param);
    UTIL_LOG_D("PLAY_music");
    cJSON_Delete(root);

    return UTIL_SUCCESS;
}

// 语音应用链路: PLAY_DAILYLIST_music
static int32_t _ao_play_dailylist_func(char *param, char *req_id)
{
    (void)param;
    if (_music_cb) _music_cb(C_MMI_CMD_MUSIC_PLAY_DAILY_PLAYLIST, req_id, NULL);
    UTIL_LOG_D("PLAY_DAILYLIST_music");
    return UTIL_SUCCESS;
}

// 语音应用链路: PLAY_COLLECTION_music
static int32_t _ao_play_collection_func(char *param, char *req_id)
{
    (void)param;
    if (_music_cb) _music_cb(C_MMI_CMD_MUSIC_PLAY_MY_COLLECTION, req_id, NULL);
    UTIL_LOG_D("PLAY_COLLECTION_music");
    return UTIL_SUCCESS;
}

// 语音应用链路: PLAY_RANDOM_music
static int32_t _ao_play_random_func(char *param, char *req_id)
{
    (void)param;
    if (_music_cb) _music_cb(C_MMI_CMD_MUSIC_PLAY_RANDOMLY, req_id, NULL);
    UTIL_LOG_D("PLAY_RANDOM_music");
    return UTIL_SUCCESS;
}

// 语音应用链路: LIKE_music
static int32_t _ao_like_func(char *param, char *req_id)
{
    (void)param;
    if (_music_cb) _music_cb(C_MMI_CMD_MUSIC_LIKE, req_id, NULL);
    UTIL_LOG_D("LIKE_music");
    return UTIL_SUCCESS;
}

int32_t c_mmi_cmd_music_register(c_mmi_cmd_event_callback cb)
{
    _music_cb = cb;

    // 多模态链路
    c_mm_cmd_register(C_MM_DOMAIN_MUSIC_STR, "play_music",           _mm_play_music_func);
    c_mm_cmd_register(C_MM_DOMAIN_MUSIC_STR, "play_daily_playlist",  _mm_play_daily_playlist_func);
    c_mm_cmd_register(C_MM_DOMAIN_MUSIC_STR, "play_my_collection",   _mm_play_my_collection_func);
    c_mm_cmd_register(C_MM_DOMAIN_MUSIC_STR, "play_randomly",        _mm_play_randomly_func);
    c_mm_cmd_register(C_MM_DOMAIN_MUSIC_STR, "like",                 _mm_like_func);

    // 语音应用链路
    c_ao_cmd_register("PLAY_music",             _ao_play_music_func);
    c_ao_cmd_register("PLAY_DAILYLIST_music",   _ao_play_dailylist_func);
    c_ao_cmd_register("PLAY_COLLECTION_music",  _ao_play_collection_func);
    c_ao_cmd_register("PLAY_RANDOM_music",      _ao_play_random_func);
    c_ao_cmd_register("LIKE_music",             _ao_like_func);

    UTIL_LOG_I("done");
    return UTIL_SUCCESS;
}
