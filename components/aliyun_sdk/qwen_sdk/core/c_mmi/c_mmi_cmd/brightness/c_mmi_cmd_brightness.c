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
#include "c_mmi_cmd_brightness.h"

static uint8_t _log_level = UTIL_LOG_LV_DEFAULT;

// 定义一个特殊值来代表默认值
#define C_MMI_CMD_BRIGHTNESS_DEFAULT_VALUE      C_MMI_CMD_VALUE_UNDEFINED

static c_mmi_cmd_event_callback _brightness_cb = NULL;

// 多模态链路解析函数
static int32_t _mm_parse_params(cJSON *p_cjson, c_mmi_cmd_brightness_param_t *out)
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

            if (cJSON_IsString(name) && cJSON_IsString(value)) {
                UTIL_LOG_D("name [%s] value [%s]", name->valuestring, value->valuestring);

                if (strcmp(name->valuestring, "number") == 0) {
                    out->value = atoi(value->valuestring);
                }
            }
        }
    }

    return UTIL_SUCCESS;
}

// 多模态链路: 判断是否包含 "to" 参数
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

// 多模态链路: set_brightness
static int32_t _mm_set_brightness_func(char *json_str, char *req_id)
{
    cJSON *root = cJSON_Parse(json_str);
    c_mmi_cmd_brightness_param_t param = {0};

    if (root == NULL || _mm_parse_params(root, &param) != UTIL_SUCCESS) {
        if (root) cJSON_Delete(root);
        return UTIL_ERR_FAIL;
    }

    if (_brightness_cb) _brightness_cb(C_MMI_CMD_BRIGHTNESS_SET, req_id, &param);
    UTIL_LOG_D("set_brightness_func");
    cJSON_Delete(root);

    return UTIL_SUCCESS;
}

// 多模态链路: increase_brightness
static int32_t _mm_increase_brightness_func(char *json_str, char *req_id)
{
    cJSON *root = cJSON_Parse(json_str);
    c_mmi_cmd_brightness_param_t param = {0};

    if (root == NULL || _mm_parse_params(root, &param) != UTIL_SUCCESS) {
        if (root) cJSON_Delete(root);
        return UTIL_ERR_FAIL;
    }

    uint32_t evt = _mm_has_to_param(root) ? C_MMI_CMD_BRIGHTNESS_SET : C_MMI_CMD_BRIGHTNESS_INCREASE;
    if (_brightness_cb) _brightness_cb(evt, req_id, &param);
    UTIL_LOG_D("increase_brightness_func");
    cJSON_Delete(root);

    return UTIL_SUCCESS;
}

// 多模态链路: increase_brightness_default
static int32_t _mm_increase_brightness_default_func(char *json_str, char *req_id)
{
    (void)json_str;
    c_mmi_cmd_brightness_param_t param = { .value = C_MMI_CMD_BRIGHTNESS_DEFAULT_VALUE };
    if (_brightness_cb) _brightness_cb(C_MMI_CMD_BRIGHTNESS_INCREASE, req_id, &param);
    UTIL_LOG_D("increase_brightness_default_func");
    return UTIL_SUCCESS;
}

// 多模态链路: decrease_brightness
static int32_t _mm_decrease_brightness_func(char *json_str, char *req_id)
{
    cJSON *root = cJSON_Parse(json_str);
    c_mmi_cmd_brightness_param_t param = {0};

    if (root == NULL || _mm_parse_params(root, &param) != UTIL_SUCCESS) {
        if (root) cJSON_Delete(root);
        return UTIL_ERR_FAIL;
    }

    uint32_t evt = _mm_has_to_param(root) ? C_MMI_CMD_BRIGHTNESS_SET : C_MMI_CMD_BRIGHTNESS_DECREASE;
    if (_brightness_cb) _brightness_cb(evt, req_id, &param);
    UTIL_LOG_D("decrease_brightness_func");
    cJSON_Delete(root);

    return UTIL_SUCCESS;
}

// 多模态链路: decrease_brightness_default
static int32_t _mm_decrease_brightness_default_func(char *json_str, char *req_id)
{
    (void)json_str;
    c_mmi_cmd_brightness_param_t param = { .value = C_MMI_CMD_BRIGHTNESS_DEFAULT_VALUE };
    if (_brightness_cb) _brightness_cb(C_MMI_CMD_BRIGHTNESS_DECREASE, req_id, &param);
    UTIL_LOG_D("decrease_brightness_default_func");
    return UTIL_SUCCESS;
}

// 语音应用链路: 获取参数值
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

    cJSON_Delete(p_cjson);
    return UTIL_ERR_FAIL;
}

static int32_t _ao_get_brightness(char *param, uint32_t *value)
{
    // 优先级: value > level
    if (_ao_get_value(param, "value", value) == UTIL_SUCCESS) {
        return UTIL_SUCCESS;
    }
    return _ao_get_value(param, "level", value);
}

static int32_t _ao_get_amount(char *param, uint32_t *value)
{
    // 优先级: amount > level
    if (_ao_get_value(param, "amount", value) == UTIL_SUCCESS) {
        return UTIL_SUCCESS;
    }
    return _ao_get_value(param, "level", value);
}

static int32_t _ao_get_to(char *param, uint32_t *value)
{
    return _ao_get_value(param, "to", value);
}

// 语音应用链路: CHANGE_brightness
static int32_t _ao_change_brightness_func(char *param, char *req_id)
{
    c_mmi_cmd_brightness_param_t bri_param = {0};
    int32_t err;

    err = _ao_get_brightness(param, &bri_param.value);
    if (err) {
        UTIL_LOG_E("parse_params failed");
        return UTIL_ERR_FAIL;
    }

    UTIL_LOG_D("set_brightness [%d]", bri_param.value);
    if (_brightness_cb) _brightness_cb(C_MMI_CMD_BRIGHTNESS_SET, req_id, &bri_param);

    return UTIL_SUCCESS;
}

// 语音应用链路: INCREASE_brightness
static int32_t _ao_increase_brightness_func(char *param, char *req_id)
{
    c_mmi_cmd_brightness_param_t bri_param = {0};
    int32_t err;

    err = _ao_get_amount(param, &bri_param.value);
    if (err) {
        UTIL_LOG_D("no amount");
        err = _ao_get_to(param, &bri_param.value);
        if (err) {
            UTIL_LOG_E("parse_params failed");
            return UTIL_ERR_FAIL;
        }

        UTIL_LOG_D("set_brightness [%d]", bri_param.value);
        if (_brightness_cb) _brightness_cb(C_MMI_CMD_BRIGHTNESS_SET, req_id, &bri_param);
        return UTIL_SUCCESS;
    }

    UTIL_LOG_D("increase [%d]", bri_param.value);
    if (_brightness_cb) _brightness_cb(C_MMI_CMD_BRIGHTNESS_INCREASE, req_id, &bri_param);
    return UTIL_SUCCESS;
}

// 语音应用链路: INCREASE_DEFAULT_brightness
static int32_t _ao_increase_default_brightness_func(char *param, char *req_id)
{
    c_mmi_cmd_brightness_param_t bri_param = { .value = C_MMI_CMD_BRIGHTNESS_DEFAULT_VALUE };
    (void)param;

    UTIL_LOG_D("increase default");
    if (_brightness_cb) _brightness_cb(C_MMI_CMD_BRIGHTNESS_INCREASE, req_id, &bri_param);
    return UTIL_SUCCESS;
}

// 语音应用链路: DECREASE_brightness
static int32_t _ao_decrease_brightness_func(char *param, char *req_id)
{
    c_mmi_cmd_brightness_param_t bri_param = {0};
    int32_t err;

    err = _ao_get_amount(param, &bri_param.value);
    if (err) {
        UTIL_LOG_D("no amount");
        err = _ao_get_to(param, &bri_param.value);
        if (err) {
            UTIL_LOG_E("parse_params failed");
            return UTIL_ERR_FAIL;
        }

        UTIL_LOG_D("set_brightness [%d]", bri_param.value);
        if (_brightness_cb) _brightness_cb(C_MMI_CMD_BRIGHTNESS_SET, req_id, &bri_param);
        return UTIL_SUCCESS;
    }

    UTIL_LOG_D("decrease [%d]", bri_param.value);
    if (_brightness_cb) _brightness_cb(C_MMI_CMD_BRIGHTNESS_DECREASE, req_id, &bri_param);
    return UTIL_SUCCESS;
}

// 语音应用链路: DECREASE_DEFAULT_brightness
static int32_t _ao_decrease_default_brightness_func(char *param, char *req_id)
{
    c_mmi_cmd_brightness_param_t bri_param = { .value = C_MMI_CMD_BRIGHTNESS_DEFAULT_VALUE };
    (void)param;

    UTIL_LOG_D("decrease default");
    if (_brightness_cb) _brightness_cb(C_MMI_CMD_BRIGHTNESS_DECREASE, req_id, &bri_param);
    return UTIL_SUCCESS;
}

int32_t c_mmi_cmd_brightness_register(c_mmi_cmd_event_callback cb)
{
    _brightness_cb = cb;

    // 多模态链路
    c_mm_cmd_register(C_MM_DOMAIN_GEN_CMD_STR, "set_brightness",               _mm_set_brightness_func);
    c_mm_cmd_register(C_MM_DOMAIN_GEN_CMD_STR, "increase_brightness",          _mm_increase_brightness_func);
    c_mm_cmd_register(C_MM_DOMAIN_GEN_CMD_STR, "increase_brightness_default",  _mm_increase_brightness_default_func);
    c_mm_cmd_register(C_MM_DOMAIN_GEN_CMD_STR, "decrease_brightness",          _mm_decrease_brightness_func);
    c_mm_cmd_register(C_MM_DOMAIN_GEN_CMD_STR, "decrease_brightness_default",  _mm_decrease_brightness_default_func);

    // 语音应用链路
    c_ao_cmd_register("CHANGE_brightness",           _ao_change_brightness_func);
    c_ao_cmd_register("INCREASE_brightness",         _ao_increase_brightness_func);
    c_ao_cmd_register("INCREASE_DEFAULT_brightness", _ao_increase_default_brightness_func);
    c_ao_cmd_register("DECREASE_brightness",         _ao_decrease_brightness_func);
    c_ao_cmd_register("DECREASE_DEFAULT_brightness", _ao_decrease_default_brightness_func);

    UTIL_LOG_I("done");
    return UTIL_SUCCESS;
}
