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
#include "c_mmi_cmd_volume.h"

static uint8_t _log_level = UTIL_LOG_LV_DEFAULT;

// 定义一个特殊值来代表默认值
#define C_MMI_CMD_VOLUME_DEFAULT_VALUE      C_MMI_CMD_VALUE_UNDEFINED

#define C_MM_CMD_TYPE_SYSTEM_STR            "系统"
#define C_MM_CMD_TYPE_MEDIA_STR             "媒体"
#define C_MM_CMD_TYPE_CALL_STR              "通话"

static c_mmi_cmd_event_callback _volume_cb = NULL;

//共用解析函数
static int32_t _mm_parse_params(cJSON *p_cjson, c_mm_volume_param_t *out)
{
    if (p_cjson == NULL) {
        return UTIL_ERR_FAIL;
    }
    memset(out, 0, sizeof(*out));
    uint32_t param_size = cJSON_GetArraySize(p_cjson);

    for (uint32_t i = 0; i < param_size; i++) {
        cJSON *param = cJSON_GetArrayItem(p_cjson, i);

        if (cJSON_IsObject(param)) {
            cJSON *name = cJSON_GetObjectItemCaseSensitive(param, "name");
            cJSON *value = cJSON_GetObjectItemCaseSensitive(param, "normValue");
            // cJSON *normValue = cJSON_GetObjectItemCaseSensitive(param, "normValue");

            if (cJSON_IsString(name) && cJSON_IsString(value)) {
                UTIL_LOG_D("name [%s]", name->valuestring);
                UTIL_LOG_D("value [%s]", value->valuestring);

                if (strcmp(name->valuestring, "number") == 0) {
                    out->value = atoi(value->valuestring);
                } else if (strcmp(name->valuestring, "for") == 0) {
                    if (strcmp(value->valuestring, C_MM_CMD_TYPE_SYSTEM_STR) == 0) {
                        out->type = C_MM_CMD_TYPE_SYSTEM;
                    } else if (strcmp(value->valuestring, C_MM_CMD_TYPE_MEDIA_STR) == 0) {
                        out->type = C_MM_CMD_TYPE_MEDIA;
                    } else if (strcmp(value->valuestring, C_MM_CMD_TYPE_CALL_STR) == 0) {
                        out->type = C_MM_CMD_TYPE_CALL;
                    } else {
                        out->type = C_MM_CMD_TYPE_UNKNOWN;
                    }
                }
            }
        }
    }

    return UTIL_SUCCESS;
}

//工具: 判断是否包含 "to" 参数
static bool _mm_has_to_param(cJSON *p_cjson)
{
    uint32_t param_size = cJSON_GetArraySize(p_cjson);
    for (uint32_t i = 0; i < param_size; i++) {
        cJSON *param = cJSON_GetArrayItem(p_cjson, i);
        if (cJSON_IsObject(param)) {
            cJSON *name = cJSON_GetObjectItemCaseSensitive(param, "name");
            if (cJSON_IsString(name) && strcmp(name->valuestring, "to") == 0) {
                return true;
            }
        }
    }
    return false;
}

static int32_t _mm_set_volume_func(char *json_str, char *req_id)
{
    cJSON *root = cJSON_Parse(json_str);
    c_mm_volume_param_t param = { 0 };

    if (root == NULL || _mm_parse_params(root, &param) != UTIL_SUCCESS) {
        if (root) cJSON_Delete(root);
        return UTIL_ERR_FAIL;
    }

    if (_volume_cb) _volume_cb(C_MMI_CMD_VOLUME_SET, req_id, &param);
    UTIL_LOG_D("set_volume_func");
    cJSON_Delete(root);

    return UTIL_SUCCESS;
}

static int32_t _mm_increase_volume_func(char *json_str, char *req_id)
{
    cJSON *root = cJSON_Parse(json_str);
    c_mm_volume_param_t param = {0};

    if (root == NULL || _mm_parse_params(root, &param) != UTIL_SUCCESS) {
        if (root) cJSON_Delete(root);
        return UTIL_ERR_FAIL;
    }

    uint32_t evt = _mm_has_to_param(root) ? C_MMI_CMD_VOLUME_SET : C_MMI_CMD_VOLUME_INCREASE;
    if (_volume_cb) _volume_cb(evt, req_id, &param);
    UTIL_LOG_D("increase_volume_func");
    cJSON_Delete(root);

    return UTIL_SUCCESS;
}

static int32_t _mm_increase_volume_default_func(char *json_str, char *req_id)
{
    (void)json_str;
    c_mm_volume_param_t param = { C_MMI_CMD_VOLUME_DEFAULT_VALUE, C_MM_CMD_TYPE_SYSTEM };/* 特殊值表默认 */
    if (_volume_cb) _volume_cb(C_MMI_CMD_VOLUME_INCREASE, req_id, &param);
    UTIL_LOG_D("increase_volume_default_func");
    return UTIL_SUCCESS;
}

static int32_t _mm_decrease_volume_func(char *json_str, char *req_id)
{
    cJSON *root = cJSON_Parse(json_str);
    c_mm_volume_param_t param = {0};

    if (root == NULL || _mm_parse_params(root, &param) != UTIL_SUCCESS) {
        if (root) cJSON_Delete(root);
        return UTIL_ERR_FAIL;
    }

    uint32_t evt = _mm_has_to_param(root) ? C_MMI_CMD_VOLUME_SET : C_MMI_CMD_VOLUME_DECREASE;
    if (_volume_cb) _volume_cb(evt, req_id, &param);
    UTIL_LOG_D("decrease_volume_func");
    cJSON_Delete(root);
    return UTIL_SUCCESS;
}

static int32_t _mm_decrease_volume_default_func(char *json_str, char *req_id)
{
    (void)json_str;
    c_mm_volume_param_t param = { C_MMI_CMD_VOLUME_DEFAULT_VALUE, C_MM_CMD_TYPE_SYSTEM };/* 特殊值表默认 */
    if (_volume_cb) _volume_cb(C_MMI_CMD_VOLUME_DECREASE, req_id, &param);
    UTIL_LOG_D("decrease_volume_default_func");
    return UTIL_SUCCESS;
}

static int32_t _mm_mute_func(char *json_str, char *req_id)
{
    (void)json_str;
    if (_volume_cb) _volume_cb(C_MMI_CMD_VOLUME_MUTE, req_id, NULL);
    UTIL_LOG_D("mute_func");
    return UTIL_SUCCESS;
}

static int32_t _mm_unmute_func(char *json_str, char *req_id)
{
    (void)json_str;
    if (_volume_cb) _volume_cb(C_MMI_CMD_VOLUME_UNMUTE, req_id, NULL);
    UTIL_LOG_D("unmute_func");
    return UTIL_SUCCESS;
}

// 共用解析函数
// 获取参数值，参数类型为value
static int32_t _ao_get_value(char *param, char *name, uint32_t *value)
{
    cJSON *p_cjson = cJSON_Parse(param);

    if (p_cjson == NULL) {
        UTIL_LOG_E("cJSON_Parse failed [%s]", param);
        return UTIL_ERR_FAIL;
    }

    cJSON *value_str = cJSON_GetObjectItem(p_cjson, name);
    if (cJSON_IsString(value_str)) {
        *value = atoi(value_str->valuestring);
        cJSON_Delete(p_cjson);
        return UTIL_SUCCESS;
    }

    UTIL_LOG_E("get %s failed", name);
    cJSON_Delete(p_cjson);
    return UTIL_ERR_FAIL;
}

static int32_t _ao_get_volume(char *param, uint32_t *volume)
{
    return _ao_get_value(param, "volume", volume);
}

static int32_t _ao_get_amount(char *param, uint32_t *value)
{
    return _ao_get_value(param, "amount", value);
}

//工具: 判断是否包含 "to" 参数
static int32_t _ao_get_to(char *param, uint32_t *value)
{
    return _ao_get_value(param, "to", value);
}

static int32_t _ao_set_volume_func(char *param, char *req_id)   
{
    c_mm_volume_param_t vol_param = { .type = C_MM_CMD_TYPE_SYSTEM };
    int32_t err;

    err = _ao_get_volume(param, &vol_param.value);
    if (err) {
        UTIL_LOG_E("parse_params failed");
        return UTIL_ERR_FAIL;
    }
    UTIL_LOG_D("set_volume [%d]", vol_param.value);
    if (_volume_cb) _volume_cb(C_MMI_CMD_VOLUME_SET, req_id, &vol_param);

    UTIL_LOG_D("set_volume_func");

    return UTIL_SUCCESS;
}

static int32_t _ao_increase_volume_func(char *param, char *req_id)
{
    c_mm_volume_param_t vol_param = { .type = C_MM_CMD_TYPE_SYSTEM };
    int32_t err;

    err = _ao_get_amount(param, &vol_param.value);
    if (err) {
        UTIL_LOG_D("no amount");
        err = _ao_get_to(param, &vol_param.value);
        if (err) {
            UTIL_LOG_E("parse_params failed");
            return UTIL_ERR_FAIL;
        }

        UTIL_LOG_D("set_volume [%d]", vol_param.value);
        if (_volume_cb) _volume_cb(C_MMI_CMD_VOLUME_SET, req_id, &vol_param);
        return UTIL_SUCCESS;
    }

    UTIL_LOG_D("increase [%d]", vol_param.value);
    if (_volume_cb) _volume_cb(C_MMI_CMD_VOLUME_INCREASE, req_id, &vol_param);
    return UTIL_SUCCESS;
}

static int32_t _ao_increase_volume_default_func(char *param, char *req_id)
{
    c_mm_volume_param_t vol_param = {
        .type = C_MM_CMD_TYPE_SYSTEM,
        .value = C_MMI_CMD_VOLUME_DEFAULT_VALUE,
    };
    (void)param;

    UTIL_LOG_D("increase default");
    if (_volume_cb) _volume_cb(C_MMI_CMD_VOLUME_INCREASE, req_id, &vol_param);
    return UTIL_SUCCESS;
}

static int32_t _ao_decrease_volume_func(char *param, char *req_id)
{
    c_mm_volume_param_t vol_param = { .type = C_MM_CMD_TYPE_SYSTEM };
    int32_t err;

    err = _ao_get_amount(param, &vol_param.value);
    if (err) {
        UTIL_LOG_D("no amount");
        err = _ao_get_to(param, &vol_param.value);
        if (err) {
            UTIL_LOG_E("parse_params failed");
            return UTIL_ERR_FAIL;
        }

        UTIL_LOG_D("set_volume [%d]", vol_param.value);
        if (_volume_cb) _volume_cb(C_MMI_CMD_VOLUME_SET, req_id, &vol_param);
        return UTIL_SUCCESS;
    }

    UTIL_LOG_D("decrease [%d]", vol_param.value);
    if (_volume_cb) _volume_cb(C_MMI_CMD_VOLUME_DECREASE, req_id, &vol_param);
    return UTIL_SUCCESS;}

static int32_t _ao_decrease_volume_default_func(char *param, char *req_id)
{
    c_mm_volume_param_t vol_param = {
        .type = C_MM_CMD_TYPE_SYSTEM,
        .value = C_MMI_CMD_VOLUME_DEFAULT_VALUE,
    };
    (void)param;

    UTIL_LOG_D("decrease default");
    if (_volume_cb) _volume_cb(C_MMI_CMD_VOLUME_DECREASE, req_id, &vol_param);
    return UTIL_SUCCESS;
}

static int32_t _ao_mute_func(char *param, char *req_id)
{
    (void)param;
    UTIL_LOG_D("mute");
    if (_volume_cb) _volume_cb(C_MMI_CMD_VOLUME_MUTE, req_id, NULL);
    return UTIL_SUCCESS;
}

static int32_t _ao_unmute_func(char *param, char *req_id)
{
    (void)param;
    UTIL_LOG_D("unmute");
    if (_volume_cb) _volume_cb(C_MMI_CMD_VOLUME_UNMUTE, req_id, NULL);
    return UTIL_SUCCESS;
}

int32_t c_mmi_cmd_volume_register(c_mmi_cmd_event_callback cb)
{
    _volume_cb = cb;

    c_mm_cmd_register(C_MM_DOMAIN_GEN_CMD_STR, "set_volume",                _mm_set_volume_func);
    c_mm_cmd_register(C_MM_DOMAIN_GEN_CMD_STR, "increase_volume",           _mm_increase_volume_func);
    c_mm_cmd_register(C_MM_DOMAIN_GEN_CMD_STR, "increase_volume_default",   _mm_increase_volume_default_func);
    c_mm_cmd_register(C_MM_DOMAIN_GEN_CMD_STR, "decrease_volume",           _mm_decrease_volume_func);
    c_mm_cmd_register(C_MM_DOMAIN_GEN_CMD_STR, "decrease_volume_default",   _mm_decrease_volume_default_func);          
    c_mm_cmd_register(C_MM_DOMAIN_GEN_CMD_STR, "mute",                      _mm_mute_func);
    c_mm_cmd_register(C_MM_DOMAIN_GEN_CMD_STR, "unmute",                    _mm_unmute_func);

    c_ao_cmd_register("CHANGE_volume",           _ao_set_volume_func);
    c_ao_cmd_register("PLUS_volume",             _ao_increase_volume_func);
    c_ao_cmd_register("INCREASE_DEFAULT_volume", _ao_increase_volume_default_func);
    c_ao_cmd_register("MINUS_volume",            _ao_decrease_volume_func);
    c_ao_cmd_register("DECREASE_DEFAULT_volume", _ao_decrease_volume_default_func);          
    c_ao_cmd_register("MUTE_volume",             _ao_mute_func);
    c_ao_cmd_register("UNMUTE_volume",           _ao_unmute_func);

    UTIL_LOG_I("done");
    return UTIL_SUCCESS;
}
