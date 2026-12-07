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
#include "c_mmi_cmd_navigate.h"

static uint8_t _log_level = UTIL_LOG_LV_DEFAULT;

static c_mmi_cmd_event_callback _navigate_cb = NULL;

// 多模态链路: navigate 参数解析
static int32_t _mm_parse_navigate_params(cJSON *p_cjson, c_mmi_cmd_navigate_param_t *out)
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
            if (strcmp(name->valuestring, "to_poi") == 0) {
                snprintf(out->to_poi, C_MMI_CMD_NAVIGATE_PARAM_LEN, "%s", value->valuestring);
            } else if (strcmp(name->valuestring, "from_poi") == 0) {
                snprintf(out->from_poi, C_MMI_CMD_NAVIGATE_PARAM_LEN, "%s", value->valuestring);
            } else if (strcmp(name->valuestring, "travel_tool") == 0) {
                snprintf(out->travel_tool, C_MMI_CMD_NAVIGATE_PARAM_LEN, "%s", value->valuestring);
            }
        }
    }
    return UTIL_SUCCESS;
}

// 多模态链路: navigate
static int32_t _mm_navigate_func(char *json_str, char *req_id)
{
    cJSON *root = cJSON_Parse(json_str);
    c_mmi_cmd_navigate_param_t param = {0};

    if (root == NULL || _mm_parse_navigate_params(root, &param) != UTIL_SUCCESS) {
        if (root) cJSON_Delete(root);
        return UTIL_ERR_FAIL;
    }

    if (_navigate_cb) _navigate_cb(C_MMI_CMD_NAVIGATE_START, req_id, &param);
    UTIL_LOG_D("navigate_func");
    cJSON_Delete(root);
    return UTIL_SUCCESS;
}

// 多模态链路: quit_navigate
static int32_t _mm_quit_navigate_func(char *json_str, char *req_id)
{
    (void)json_str;
    if (_navigate_cb) _navigate_cb(C_MMI_CMD_NAVIGATE_QUIT, req_id, NULL);
    UTIL_LOG_D("quit_navigate_func");
    return UTIL_SUCCESS;
}

// 语音应用链路: ROUTE_map 参数解析
static int32_t _ao_parse_route_params(char *param, c_mmi_cmd_navigate_param_t *out)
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
        {"endLoc_city",        offsetof(c_mmi_cmd_navigate_param_t, endLoc_city)},
        {"startLoc_province",  offsetof(c_mmi_cmd_navigate_param_t, startLoc_province)},
        {"endLoc_poi",         offsetof(c_mmi_cmd_navigate_param_t, endLoc_poi)},
        {"startLoc_area",      offsetof(c_mmi_cmd_navigate_param_t, startLoc_area)},
        {"startLoc_poi",       offsetof(c_mmi_cmd_navigate_param_t, startLoc_poi)},
        {"startLoc_city",      offsetof(c_mmi_cmd_navigate_param_t, startLoc_city)},
        {"endLoc_province",    offsetof(c_mmi_cmd_navigate_param_t, endLoc_province)},
        {"endLoc_area",        offsetof(c_mmi_cmd_navigate_param_t, endLoc_area)},
    };

    for (uint32_t i = 0; i < sizeof(fields) / sizeof(fields[0]); i++) {
        item = cJSON_GetObjectItem(p_cjson, fields[i].name);
        if (cJSON_IsString(item)) {
            snprintf((char *)out + fields[i].offset, C_MMI_CMD_NAVIGATE_PARAM_LEN, "%s", item->valuestring);
        }
    }

    cJSON_Delete(p_cjson);
    return UTIL_SUCCESS;
}

// 语音应用链路: ROUTE_map
static int32_t _ao_route_map_func(char *param, char *req_id)
{
    c_mmi_cmd_navigate_param_t nav_param = {0};

    if (_ao_parse_route_params(param, &nav_param) != UTIL_SUCCESS) {
        UTIL_LOG_E("parse_params failed");
        return UTIL_ERR_FAIL;
    }

    if (_navigate_cb) _navigate_cb(C_MMI_CMD_NAVIGATE_START, req_id, &nav_param);
    UTIL_LOG_D("ROUTE_map");
    return UTIL_SUCCESS;
}

int32_t c_mmi_cmd_navigate_register(c_mmi_cmd_event_callback cb)
{
    _navigate_cb = cb;

    // 多模态链路
    c_mm_cmd_register(C_MM_DOMAIN_GEN_CMD_STR, "navigate",      _mm_navigate_func);
    c_mm_cmd_register(C_MM_DOMAIN_GEN_CMD_STR, "quit_navigate", _mm_quit_navigate_func);

    // 语音应用链路
    c_ao_cmd_register("ROUTE_map", _ao_route_map_func);

    UTIL_LOG_I("done");
    return UTIL_SUCCESS;
}
