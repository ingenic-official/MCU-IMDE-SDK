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
#include "c_mmi_cmd_multimedia.h"

static uint8_t _log_level = UTIL_LOG_LV_DEFAULT;

static c_mmi_cmd_event_callback _multimedia_cb = NULL;

// 多模态链路解析函数
static int32_t _mm_parse_params(cJSON *p_cjson, c_mmi_cmd_multimedia_param_t *out)
{
    if (p_cjson == NULL || out == NULL) {
        return UTIL_ERR_FAIL;
    }
    memset(out, 0, sizeof(*out));
    uint32_t param_size = cJSON_GetArraySize(p_cjson);

    for (uint32_t i = 0; i < param_size; i++) {
        cJSON *param = cJSON_GetArrayItem(p_cjson, i);
        if (!cJSON_IsObject(param)) continue;

        cJSON *name = cJSON_GetObjectItemCaseSensitive(param, "name");
        cJSON *value = cJSON_GetObjectItemCaseSensitive(param, "normValue");
        if (!cJSON_IsString(value)) {
            value = cJSON_GetObjectItemCaseSensitive(param, "value");
        }

        if (cJSON_IsString(name) && cJSON_IsString(value)) {
            UTIL_LOG_D("name [%s] value [%s]", name->valuestring, value->valuestring);
            if (strcmp(name->valuestring, "unit") == 0) {
                snprintf(out->unit, C_MMI_CMD_MULTIMEDIA_PARAM_LEN, "%s", value->valuestring);
            }
        }
    }
    return UTIL_SUCCESS;
}

// 多模态链路: play
static int32_t _mm_play_func(char *json_str, char *req_id)
{
    (void)json_str;
    if (_multimedia_cb) _multimedia_cb(C_MMI_CMD_MULTIMEDIA_PLAY, req_id, NULL);
    UTIL_LOG_D("play_func");
    return UTIL_SUCCESS;
}

// 多模态链路: start_over
static int32_t _mm_start_over_func(char *json_str, char *req_id)
{
    (void)json_str;
    if (_multimedia_cb) _multimedia_cb(C_MMI_CMD_MULTIMEDIA_START_OVER, req_id, NULL);
    UTIL_LOG_D("start_over_func");
    return UTIL_SUCCESS;
}

// 多模态链路: stop
static int32_t _mm_stop_func(char *json_str, char *req_id)
{
    (void)json_str;
    if (_multimedia_cb) _multimedia_cb(C_MMI_CMD_MULTIMEDIA_STOP, req_id, NULL);
    UTIL_LOG_D("stop_func");
    return UTIL_SUCCESS;
}

// 多模态链路: resume_play
static int32_t _mm_resume_play_func(char *json_str, char *req_id)
{
    (void)json_str;
    if (_multimedia_cb) _multimedia_cb(C_MMI_CMD_MULTIMEDIA_RESUME_PLAY, req_id, NULL);
    UTIL_LOG_D("resume_play_func");
    return UTIL_SUCCESS;
}

// 多模态链路: next
static int32_t _mm_next_func(char *json_str, char *req_id)
{
    cJSON *root = cJSON_Parse(json_str);
    c_mmi_cmd_multimedia_param_t param = {0};

    if (root == NULL || _mm_parse_params(root, &param) != UTIL_SUCCESS) {
        if (root) cJSON_Delete(root);
        return UTIL_ERR_FAIL;
    }

    if (_multimedia_cb) _multimedia_cb(C_MMI_CMD_MULTIMEDIA_NEXT, req_id, &param);
    UTIL_LOG_D("next_func unit=%s", param.unit);
    cJSON_Delete(root);
    return UTIL_SUCCESS;
}

// 多模态链路: previous
static int32_t _mm_previous_func(char *json_str, char *req_id)
{
    cJSON *root = cJSON_Parse(json_str);
    c_mmi_cmd_multimedia_param_t param = {0};

    if (root == NULL || _mm_parse_params(root, &param) != UTIL_SUCCESS) {
        if (root) cJSON_Delete(root);
        return UTIL_ERR_FAIL;
    }

    if (_multimedia_cb) _multimedia_cb(C_MMI_CMD_MULTIMEDIA_PREVIOUS, req_id, &param);
    UTIL_LOG_D("previous_func unit=%s", param.unit);
    cJSON_Delete(root);
    return UTIL_SUCCESS;
}

// 多模态链路: change
static int32_t _mm_change_func(char *json_str, char *req_id)
{
    cJSON *root = cJSON_Parse(json_str);
    c_mmi_cmd_multimedia_param_t param = {0};

    if (root == NULL || _mm_parse_params(root, &param) != UTIL_SUCCESS) {
        if (root) cJSON_Delete(root);
        return UTIL_ERR_FAIL;
    }

    if (_multimedia_cb) _multimedia_cb(C_MMI_CMD_MULTIMEDIA_CHANGE, req_id, &param);
    UTIL_LOG_D("change_func unit=%s", param.unit);
    cJSON_Delete(root);
    return UTIL_SUCCESS;
}

// 语音应用链路: 获取字符串参数
// static int32_t _ao_get_str(char *param, const char *name, char *out, uint32_t out_len)
// {
//     cJSON *p_cjson = cJSON_Parse(param);
//     if (p_cjson == NULL) {
//         return UTIL_ERR_FAIL;
//     }
//     cJSON *item = cJSON_GetObjectItem(p_cjson, name);
//     if (cJSON_IsString(item)) {
//         snprintf(out, out_len, "%s", item->valuestring);
//         cJSON_Delete(p_cjson);
//         return UTIL_SUCCESS;
//     }
//     cJSON_Delete(p_cjson);
//     return UTIL_ERR_FAIL;
// }

// 语音应用链路解析
static int32_t _ao_parse_params(char *param, c_mmi_cmd_multimedia_param_t *out)
{
    if (param == NULL || out == NULL) {
        return UTIL_ERR_FAIL;
    }

    cJSON *p_cjson = cJSON_Parse(param);
    if (p_cjson == NULL) {
        UTIL_LOG_E("cJSON_Parse failed [%s]", param);
        return UTIL_ERR_FAIL;
    }

    memset(out, 0, sizeof(*out));
    cJSON *item;

    static const struct {
        const char *name;
        size_t offset;
    } fields[] = {
        {"device_name",    offsetof(c_mmi_cmd_multimedia_param_t, device_name)},
        {"operation_type", offsetof(c_mmi_cmd_multimedia_param_t, operation_type)},
        {"resource_type",  offsetof(c_mmi_cmd_multimedia_param_t, resource_type)},
        {"player",         offsetof(c_mmi_cmd_multimedia_param_t, player)},
        {"name",           offsetof(c_mmi_cmd_multimedia_param_t, name)},
    };

    for (uint32_t i = 0; i < sizeof(fields) / sizeof(fields[0]); i++) {
        item = cJSON_GetObjectItem(p_cjson, fields[i].name);
        if (cJSON_IsString(item)) {
            snprintf((char *)out + fields[i].offset, C_MMI_CMD_MULTIMEDIA_PARAM_LEN, "%s", item->valuestring);
        }
    }

    cJSON_Delete(p_cjson);
    return UTIL_SUCCESS;
}

// 语音应用链路: RESUME_operation_on_device
static int32_t _ao_resume_operation_func(char *param, char *req_id)
{
    c_mmi_cmd_multimedia_param_t mm_param = {0};
    _ao_parse_params(param, &mm_param);
    if (_multimedia_cb) _multimedia_cb(C_MMI_CMD_MULTIMEDIA_RESUME_PLAY, req_id, &mm_param);
    UTIL_LOG_D("RESUME_operation_on_device");
    return UTIL_SUCCESS;
}

// 语音应用链路: PAUSE_operation_on_device
static int32_t _ao_pause_operation_func(char *param, char *req_id)
{
    c_mmi_cmd_multimedia_param_t mm_param = {0};
    _ao_parse_params(param, &mm_param);
    if (_multimedia_cb) _multimedia_cb(C_MMI_CMD_MULTIMEDIA_STOP, req_id, &mm_param);
    UTIL_LOG_D("PAUSE_operation_on_device");
    return UTIL_SUCCESS;
}

// 语音应用链路: NEXT_resource
static int32_t _ao_next_resource_func(char *param, char *req_id)
{
    c_mmi_cmd_multimedia_param_t mm_param = {0};
    _ao_parse_params(param, &mm_param);
    if (_multimedia_cb) _multimedia_cb(C_MMI_CMD_MULTIMEDIA_NEXT, req_id, &mm_param);
    UTIL_LOG_D("NEXT_resource");
    return UTIL_SUCCESS;
}

// 语音应用链路: REPLAY_resource
static int32_t _ao_replay_resource_func(char *param, char *req_id)
{
    c_mmi_cmd_multimedia_param_t mm_param = {0};
    _ao_parse_params(param, &mm_param);
    if (_multimedia_cb) _multimedia_cb(C_MMI_CMD_MULTIMEDIA_START_OVER, req_id, &mm_param);
    UTIL_LOG_D("REPLAY_resource");
    return UTIL_SUCCESS;
}

// 语音应用链路: PREVIOUS_resource
static int32_t _ao_previous_resource_func(char *param, char *req_id)
{
    c_mmi_cmd_multimedia_param_t mm_param = {0};
    _ao_parse_params(param, &mm_param);
    if (_multimedia_cb) _multimedia_cb(C_MMI_CMD_MULTIMEDIA_PREVIOUS, req_id, &mm_param);
    UTIL_LOG_D("PREVIOUS_resource");
    return UTIL_SUCCESS;
}

// 语音应用链路: CHANGE_resource
static int32_t _ao_change_resource_func(char *param, char *req_id)
{
    c_mmi_cmd_multimedia_param_t mm_param = {0};
    _ao_parse_params(param, &mm_param);
    if (_multimedia_cb) _multimedia_cb(C_MMI_CMD_MULTIMEDIA_CHANGE, req_id, &mm_param);
    UTIL_LOG_D("CHANGE_resource");
    return UTIL_SUCCESS;
}

int32_t c_mmi_cmd_multimedia_register(c_mmi_cmd_event_callback cb)
{
    _multimedia_cb = cb;

    // 多模态链路
    c_mm_cmd_register(C_MM_DOMAIN_GEN_CMD_STR, "play",        _mm_play_func);
    c_mm_cmd_register(C_MM_DOMAIN_GEN_CMD_STR, "start_over",  _mm_start_over_func);
    c_mm_cmd_register(C_MM_DOMAIN_GEN_CMD_STR, "stop",        _mm_stop_func);
    c_mm_cmd_register(C_MM_DOMAIN_GEN_CMD_STR, "resume_play", _mm_resume_play_func);
    c_mm_cmd_register(C_MM_DOMAIN_GEN_CMD_STR, "next",        _mm_next_func);
    c_mm_cmd_register(C_MM_DOMAIN_GEN_CMD_STR, "previous",    _mm_previous_func);
    c_mm_cmd_register(C_MM_DOMAIN_GEN_CMD_STR, "change",      _mm_change_func);

    // 语音应用链路
    c_ao_cmd_register("RESUME_operation_on_device", _ao_resume_operation_func);
    c_ao_cmd_register("PAUSE_operation_on_device",  _ao_pause_operation_func);
    c_ao_cmd_register("NEXT_resource",              _ao_next_resource_func);
    c_ao_cmd_register("REPLAY_resource",            _ao_replay_resource_func);
    c_ao_cmd_register("PREVIOUS_resource",          _ao_previous_resource_func);
    c_ao_cmd_register("CHANGE_resource",            _ao_change_resource_func);

    UTIL_LOG_I("done");
    return UTIL_SUCCESS;
}
