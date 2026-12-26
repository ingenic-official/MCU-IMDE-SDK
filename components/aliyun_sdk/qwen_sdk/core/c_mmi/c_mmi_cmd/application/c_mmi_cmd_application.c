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
#include "c_mmi_cmd_application.h"

static uint8_t _log_level = UTIL_LOG_LV_DEFAULT;
static c_mmi_cmd_event_callback _application_cb = NULL;

static int32_t _parse_app_name_params(cJSON *root, c_mm_cmd_app_name_param_t *out)
{
    if (root == NULL || out == NULL) {
        return UTIL_ERR_FAIL;
    }
    memset(out, 0, sizeof(*out));
    uint32_t param_size = cJSON_GetArraySize(root);

    for (uint32_t i = 0; i < param_size; i++) {
        cJSON *param = cJSON_GetArrayItem(root, i);
        if (cJSON_IsObject(param)) {
            cJSON *name = cJSON_GetObjectItemCaseSensitive(param, "name");
            cJSON *value = cJSON_GetObjectItemCaseSensitive(param, "value");

            if (cJSON_IsString(name) && cJSON_IsString(value)) {
                UTIL_LOG_D("name [%s], value [%s]", name->valuestring, value->valuestring);
                if (strcmp(name->valuestring, "app_name") == 0) {
                    strncpy(out->app_name, value->valuestring, C_MM_CMD_APP_LEN - 1);
                }
            }
        }
    }
    return UTIL_SUCCESS;
}

static int32_t _parse_setting_params(cJSON *root, c_mm_cmd_app_setting_param_t *out)
{
    if (root == NULL || out == NULL) {
        return UTIL_ERR_FAIL;
    }
    memset(out, 0, sizeof(*out));
    uint32_t param_size = cJSON_GetArraySize(root);

    for (uint32_t i = 0; i < param_size; i++) {
        cJSON *param = cJSON_GetArrayItem(root, i);
        if (cJSON_IsObject(param)) {
            cJSON *name = cJSON_GetObjectItemCaseSensitive(param, "name");
            cJSON *value = cJSON_GetObjectItemCaseSensitive(param, "value");

            if (cJSON_IsString(name) && cJSON_IsString(value)) {
                UTIL_LOG_D("name [%s], value [%s]", name->valuestring, value->valuestring);
                if (strcmp(name->valuestring, "type") == 0) {
                    strncpy(out->type, value->valuestring, C_MM_CMD_APP_LEN - 1);
                }
            }
        }
    }
    return UTIL_SUCCESS;
}

// 无参数指令
static int32_t _open_notification_func(char *json_str, char *req_id)   
{
    (void)json_str;
    if (_application_cb) _application_cb(C_MM_CMD_APP_OPEN_NOTIFICATION, req_id, NULL);
    UTIL_LOG_D("open_notification_func");
    return UTIL_SUCCESS;
}

static int32_t _exit_notification_func(char *json_str, char *req_id)   
{
    (void)json_str;
    if (_application_cb) _application_cb(C_MM_CMD_APP_QUIT_NOTIFICATION, req_id, NULL);
    UTIL_LOG_D("exit_notification_func");
    return UTIL_SUCCESS;
}

static int32_t _clean_notification_func(char *json_str, char *req_id)   
{
    (void)json_str;
    if (_application_cb) _application_cb(C_MM_CMD_APP_CLEAN_NOTIFICATION, req_id, NULL);
    UTIL_LOG_D("clean_notification_func");
    return UTIL_SUCCESS;
}

static int32_t _open_photos_func(char *json_str, char *req_id)   
{
    (void)json_str;
    if (_application_cb) _application_cb(C_MM_CMD_APP_OPEN_PHOTOS, req_id, NULL);
    UTIL_LOG_D("open_photos_func");
    return UTIL_SUCCESS;
}

static int32_t _quit_photos_func(char *json_str, char *req_id)   
{
    (void)json_str;
    if (_application_cb) _application_cb(C_MM_CMD_APP_QUIT_PHOTOS, req_id, NULL);
    UTIL_LOG_D("quit_photos_func");
    return UTIL_SUCCESS;
}

static int32_t _open_player_func(char *json_str, char *req_id)   
{
    (void)json_str;
    if (_application_cb) _application_cb(C_MM_CMD_APP_OPEN_PLAYER, req_id, NULL);
    UTIL_LOG_D("open_player_func");
    return UTIL_SUCCESS;
}

static int32_t _quit_player_func(char *json_str, char *req_id)   
{
    (void)json_str;
    if (_application_cb) _application_cb(C_MM_CMD_APP_QUIT_PLAYER, req_id, NULL);
    UTIL_LOG_D("quit_player_func");
    return UTIL_SUCCESS;
}

static int32_t _open_app_center_func(char *json_str, char *req_id)   
{
    (void)json_str;
    if (_application_cb) _application_cb(C_MM_CMD_APP_OPEN_APP_CENTER, req_id, NULL);
    UTIL_LOG_D("open_app_center_func");
    return UTIL_SUCCESS;
}

static int32_t _quit_app_center_func(char *json_str, char *req_id)   
{
    (void)json_str;
    if (_application_cb) _application_cb(C_MM_CMD_APP_QUIT_APP_CENTER, req_id, NULL);
    UTIL_LOG_D("quit_app_center_func");
    return UTIL_SUCCESS;
}

static int32_t _open_prompter_func(char *json_str, char *req_id)   
{
    (void)json_str;
    if (_application_cb) _application_cb(C_MM_CMD_APP_OPEN_PROMPTER, req_id, NULL);
    UTIL_LOG_D("open_Prompter_func"); // 指令名为 Prompter
    return UTIL_SUCCESS;
}

static int32_t _quit_prompter_func(char *json_str, char *req_id)   
{
    (void)json_str;
    if (_application_cb) _application_cb(C_MM_CMD_APP_QUIT_PROMPTER, req_id, NULL);
    UTIL_LOG_D("quit_Prompter_func"); // 指令名为 Prompter
    return UTIL_SUCCESS;
}

static int32_t _open_system_update_func(char *json_str, char *req_id)   
{
    (void)json_str;
    if (_application_cb) _application_cb(C_MM_CMD_APP_OPEN_SYSTEM_UPDATE, req_id, NULL);
    UTIL_LOG_D("open_system_update_func");
    return UTIL_SUCCESS;
}

static int32_t _quit_system_update_func(char *json_str, char *req_id)   
{
    (void)json_str;
    if (_application_cb) _application_cb(C_MM_CMD_APP_QUIT_SYSTEM_UPDATE, req_id, NULL);
    UTIL_LOG_D("quit_system_update_func");
    return UTIL_SUCCESS;
}

static int32_t _open_dnd_mode_func(char *json_str, char *req_id)   
{
    (void)json_str;
    if (_application_cb) _application_cb(C_MM_CMD_APP_OPEN_DND_MODE, req_id, NULL);
    UTIL_LOG_D("open_dnd_mode_func");
    return UTIL_SUCCESS;
}

static int32_t _quit_dnd_mode_func(char *json_str, char *req_id)   
{
    (void)json_str;
    if (_application_cb) _application_cb(C_MM_CMD_APP_QUIT_DND_MODE, req_id, NULL);
    UTIL_LOG_D("quit_dnd_mode_func");
    return UTIL_SUCCESS;
}

static int32_t _open_auto_brightness_func(char *json_str, char *req_id)   
{
    (void)json_str;
    if (_application_cb) _application_cb(C_MM_CMD_APP_OPEN_AUTO_BRIGHTNESS, req_id, NULL);
    UTIL_LOG_D("open_auto_brightness_func");
    return UTIL_SUCCESS;
}

static int32_t _quit_auto_brightness_func(char *json_str, char *req_id)   
{
    (void)json_str;
    if (_application_cb) _application_cb(C_MM_CMD_APP_QUIT_AUTO_BRIGHTNESS, req_id, NULL);
    UTIL_LOG_D("quit_auto_brightness_func");
    return UTIL_SUCCESS;
}

static int32_t _open_vr_calibration_func(char *json_str, char *req_id)   
{
    (void)json_str;
    if (_application_cb) _application_cb(C_MM_CMD_APP_OPEN_VR_CALIBRATION, req_id, NULL);
    UTIL_LOG_D("open_vr_calibration_func");
    return UTIL_SUCCESS;
}

static int32_t _quit_vr_calibration_func(char *json_str, char *req_id)   
{
    (void)json_str;
    if (_application_cb) _application_cb(C_MM_CMD_APP_QUIT_VR_CALIBRATION, req_id, NULL);
    UTIL_LOG_D("quit_vr_calibration_func");
    return UTIL_SUCCESS;
}

// 有参数指令
static int32_t _open_app_func(char *json_str, char *req_id)
{
    cJSON *root = cJSON_Parse(json_str);

    if (root == NULL || cJSON_GetArraySize(root) == 0) {
        if (_application_cb) _application_cb(C_MM_CMD_APP_OPEN_APP, req_id, NULL);
        UTIL_LOG_D("open_app_func (no params)");
        if (root) cJSON_Delete(root);
        return UTIL_SUCCESS;
    }
    
    c_mm_cmd_app_name_param_t param = {{0}};
    if (_parse_app_name_params(root, &param) != UTIL_SUCCESS) {
        cJSON_Delete(root);
        return UTIL_ERR_FAIL;
    }
    if (_application_cb) _application_cb(C_MM_CMD_APP_OPEN_APP, req_id, &param);
    UTIL_LOG_D("open_app_func, app_name: %s", param.app_name);
    cJSON_Delete(root);
    return UTIL_SUCCESS;
}

static int32_t _quit_app_func(char *json_str, char *req_id)
{
    cJSON *root = cJSON_Parse(json_str);

    if (root == NULL || cJSON_GetArraySize(root) == 0) {
        if (_application_cb) _application_cb(C_MM_CMD_APP_QUIT_APP, req_id, NULL);
        UTIL_LOG_D("quit_app_func (no params)");
        if (root) cJSON_Delete(root);
        return UTIL_SUCCESS;
    }
    
    c_mm_cmd_app_name_param_t param = {0};
    if (_parse_app_name_params(root, &param) != UTIL_SUCCESS) {
        cJSON_Delete(root);
        return UTIL_ERR_FAIL;
    }
    if (_application_cb) _application_cb(C_MM_CMD_APP_QUIT_APP, req_id, &param);
    UTIL_LOG_D("quit_app_func, app_name: %s", param.app_name);
    cJSON_Delete(root);
    return UTIL_SUCCESS;
}

static int32_t _open_setting_func(char *json_str, char *req_id)
{
    cJSON *root = cJSON_Parse(json_str);

    if (root == NULL || cJSON_GetArraySize(root) == 0) {
        if (_application_cb) _application_cb(C_MM_CMD_APP_OPEN_SETTING, req_id, NULL);
        UTIL_LOG_D("open_setting_func (no params)");
        if (root) cJSON_Delete(root);
        return UTIL_SUCCESS;
    }
    
    c_mm_cmd_app_setting_param_t param = {0};
    if (_parse_setting_params(root, &param) != UTIL_SUCCESS) {
        cJSON_Delete(root);
        return UTIL_ERR_FAIL;
    }
    if (_application_cb) _application_cb(C_MM_CMD_APP_OPEN_SETTING, req_id, &param);
    UTIL_LOG_D("open_setting_func, type: %s", param.type);
    cJSON_Delete(root);
    return UTIL_SUCCESS;
}

static int32_t _quit_setting_func(char *json_str, char *req_id)
{
    cJSON *root = cJSON_Parse(json_str);

    if (root == NULL || cJSON_GetArraySize(root) == 0) {
        if (_application_cb) _application_cb(C_MM_CMD_APP_QUIT_SETTING, req_id, NULL);
        UTIL_LOG_D("quit_setting_func (no params)");
        if (root) cJSON_Delete(root);
        return UTIL_SUCCESS;
    }
    
    c_mm_cmd_app_setting_param_t param = {0};
    if (_parse_setting_params(root, &param) != UTIL_SUCCESS) {
        cJSON_Delete(root);
        return UTIL_ERR_FAIL;
    }
    if (_application_cb) _application_cb(C_MM_CMD_APP_QUIT_SETTING, req_id, &param);
    UTIL_LOG_D("quit_setting_func, type: %s", param.type);
    cJSON_Delete(root);
    return UTIL_SUCCESS;
}

int32_t c_mmi_cmd_application_register(c_mmi_cmd_event_callback cb)
{
    _application_cb = cb;

    c_mm_cmd_register(C_MM_DOMAIN_GEN_CMD_STR, C_MM_CMD_APP_OPEN_NOTIFICATION_STR,      _open_notification_func);
    c_mm_cmd_register(C_MM_DOMAIN_GEN_CMD_STR, C_MM_CMD_APP_EXIT_NOTIFICATION_STR,      _exit_notification_func);
    c_mm_cmd_register(C_MM_DOMAIN_GEN_CMD_STR, C_MM_CMD_APP_CLEAN_NOTIFICATION_STR,     _clean_notification_func);
    c_mm_cmd_register(C_MM_DOMAIN_GEN_CMD_STR, C_MM_CMD_APP_OPEN_PHOTOS_STR,            _open_photos_func);
    c_mm_cmd_register(C_MM_DOMAIN_GEN_CMD_STR, C_MM_CMD_APP_QUIT_PHOTOS_STR,            _quit_photos_func);
    c_mm_cmd_register(C_MM_DOMAIN_GEN_CMD_STR, C_MM_CMD_APP_OPEN_PLAYER_STR,            _open_player_func);
    c_mm_cmd_register(C_MM_DOMAIN_GEN_CMD_STR, C_MM_CMD_APP_QUIT_PLAYER_STR,            _quit_player_func);
    c_mm_cmd_register(C_MM_DOMAIN_GEN_CMD_STR, C_MM_CMD_APP_OPEN_APP_CENTER_STR,        _open_app_center_func);
    c_mm_cmd_register(C_MM_DOMAIN_GEN_CMD_STR, C_MM_CMD_APP_QUIT_APP_CENTER_STR,        _quit_app_center_func);
    c_mm_cmd_register(C_MM_DOMAIN_GEN_CMD_STR, C_MM_CMD_APP_OPEN_PROMPTER_STR,          _open_prompter_func);
    c_mm_cmd_register(C_MM_DOMAIN_GEN_CMD_STR, C_MM_CMD_APP_QUIT_PROMPTER_STR,          _quit_prompter_func);
    c_mm_cmd_register(C_MM_DOMAIN_GEN_CMD_STR, C_MM_CMD_APP_OPEN_APP_STR,               _open_app_func);
    c_mm_cmd_register(C_MM_DOMAIN_GEN_CMD_STR, C_MM_CMD_APP_QUIT_APP_STR,               _quit_app_func);
    c_mm_cmd_register(C_MM_DOMAIN_GEN_CMD_STR, C_MM_CMD_APP_OPEN_SETTING_STR,           _open_setting_func);
    c_mm_cmd_register(C_MM_DOMAIN_GEN_CMD_STR, C_MM_CMD_APP_QUIT_SETTING_STR,           _quit_setting_func);
    c_mm_cmd_register(C_MM_DOMAIN_GEN_CMD_STR, C_MM_CMD_APP_OPEN_SYSTEM_UPDATE_STR,     _open_system_update_func);
    c_mm_cmd_register(C_MM_DOMAIN_GEN_CMD_STR, C_MM_CMD_APP_QUIT_SYSTEM_UPDATE_STR,     _quit_system_update_func);
    c_mm_cmd_register(C_MM_DOMAIN_GEN_CMD_STR, C_MM_CMD_APP_OPEN_DND_MODE_STR,          _open_dnd_mode_func);
    c_mm_cmd_register(C_MM_DOMAIN_GEN_CMD_STR, C_MM_CMD_APP_QUIT_DND_MODE_STR,          _quit_dnd_mode_func);
    c_mm_cmd_register(C_MM_DOMAIN_GEN_CMD_STR, C_MM_CMD_APP_OPEN_AUTO_BRIGHTNESS_STR,   _open_auto_brightness_func);
    c_mm_cmd_register(C_MM_DOMAIN_GEN_CMD_STR, C_MM_CMD_APP_QUIT_AUTO_BRIGHTNESS_STR,   _quit_auto_brightness_func);
    c_mm_cmd_register(C_MM_DOMAIN_GEN_CMD_STR, C_MM_CMD_APP_OPEN_VR_CALIBRATION_STR,    _open_vr_calibration_func);
    c_mm_cmd_register(C_MM_DOMAIN_GEN_CMD_STR, C_MM_CMD_APP_QUIT_VR_CALIBRATION_STR,    _quit_vr_calibration_func);

    UTIL_LOG_W("ao no support yet!!!");
    return UTIL_SUCCESS;
}