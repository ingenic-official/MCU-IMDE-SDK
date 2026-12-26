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
#include "c_mmi_cmd_camera.h"

static uint8_t _log_level = UTIL_LOG_LV_DEFAULT;

static c_mmi_cmd_event_callback _camera_cb = NULL;

// 多模态链路: quick_burst 参数解析
static int32_t _mm_parse_quick_burst_params(cJSON *p_cjson, c_mmi_cmd_camera_quick_burst_param_t *out)
{
    if (p_cjson == NULL || out == NULL) {
        return UTIL_ERR_FAIL;
    }
    memset(out, 0, sizeof(*out));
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
                if (strcmp(name->valuestring, "number") == 0) {
                    out->number = atoi(value->valuestring);
                }
            }
        }
    }
    return UTIL_SUCCESS;
}

// 多模态链路: quick_burst
static int32_t _mm_quick_burst_func(char *json_str, char *req_id)
{
    cJSON *root = cJSON_Parse(json_str);

    if (root == NULL || cJSON_GetArraySize(root) == 0) {
        if (_camera_cb) _camera_cb(C_MMI_CMD_CAMERA_QUICK_BURST, req_id, NULL);
        UTIL_LOG_D("quick_burst_func (no params)");
        if (root) cJSON_Delete(root);
        return UTIL_SUCCESS;
    }

    c_mmi_cmd_camera_quick_burst_param_t param = {0};
    if (_mm_parse_quick_burst_params(root, &param) != UTIL_SUCCESS) {
        cJSON_Delete(root);
        return UTIL_ERR_FAIL;
    }
    if (_camera_cb) _camera_cb(C_MMI_CMD_CAMERA_QUICK_BURST, req_id, &param);
    UTIL_LOG_D("quick_burst_func number=%u", param.number);
    cJSON_Delete(root);
    return UTIL_SUCCESS;
}

// 多模态链路: take_photo
static int32_t _mm_take_photo_func(char *json_str, char *req_id)
{
    (void)json_str;
    if (_camera_cb) _camera_cb(C_MMI_CMD_CAMERA_TAKE_PHOTO, req_id, NULL);
    UTIL_LOG_D("take_photo_func");
    return UTIL_SUCCESS;
}

// 多模态链路: open_camera
static int32_t _mm_open_camera_func(char *json_str, char *req_id)
{
    (void)json_str;
    if (_camera_cb) _camera_cb(C_MMI_CMD_CAMERA_OPEN_CAMERA, req_id, NULL);
    UTIL_LOG_D("open_camera_func");
    return UTIL_SUCCESS;
}

// 多模态链路: quit_camera
static int32_t _mm_quit_camera_func(char *json_str, char *req_id)
{
    (void)json_str;
    if (_camera_cb) _camera_cb(C_MMI_CMD_CAMERA_QUIT_CAMERA, req_id, NULL);
    UTIL_LOG_D("quit_camera_func");
    return UTIL_SUCCESS;
}

// 多模态链路: open_photo_mode
static int32_t _mm_open_photo_mode_func(char *json_str, char *req_id)
{
    (void)json_str;
    if (_camera_cb) _camera_cb(C_MMI_CMD_CAMERA_OPEN_PHOTO_MODE, req_id, NULL);
    UTIL_LOG_D("open_photo_mode_func");
    return UTIL_SUCCESS;
}

// 多模态链路: quit_photo_mode
static int32_t _mm_quit_photo_mode_func(char *json_str, char *req_id)
{
    (void)json_str;
    if (_camera_cb) _camera_cb(C_MMI_CMD_CAMERA_QUIT_PHOTO_MODE, req_id, NULL);
    UTIL_LOG_D("quit_photo_mode_func");
    return UTIL_SUCCESS;
}

// 多模态链路: open_camera_preview
static int32_t _mm_open_camera_preview_func(char *json_str, char *req_id)
{
    (void)json_str;
    if (_camera_cb) _camera_cb(C_MMI_CMD_CAMERA_OPEN_PREVIEW, req_id, NULL);
    UTIL_LOG_D("open_camera_preview_func");
    return UTIL_SUCCESS;
}

// 多模态链路: quit_camera_preview
static int32_t _mm_quit_camera_preview_func(char *json_str, char *req_id)
{
    (void)json_str;
    if (_camera_cb) _camera_cb(C_MMI_CMD_CAMERA_QUIT_PREVIEW, req_id, NULL);
    UTIL_LOG_D("quit_camera_preview_func");
    return UTIL_SUCCESS;
}

// 多模态链路: video_recording
static int32_t _mm_video_recording_func(char *json_str, char *req_id)
{
    (void)json_str;
    if (_camera_cb) _camera_cb(C_MMI_CMD_CAMERA_VIDEO_RECORDING, req_id, NULL);
    UTIL_LOG_D("video_recording_func");
    return UTIL_SUCCESS;
}

// 多模态链路: open_video_mode
static int32_t _mm_open_video_mode_func(char *json_str, char *req_id)
{
    (void)json_str;
    if (_camera_cb) _camera_cb(C_MMI_CMD_CAMERA_OPEN_VIDEO_MODE, req_id, NULL);
    UTIL_LOG_D("open_video_mode_func");
    return UTIL_SUCCESS;
}

// 多模态链路: quit_video_mode
static int32_t _mm_quit_video_mode_func(char *json_str, char *req_id)
{
    (void)json_str;
    if (_camera_cb) _camera_cb(C_MMI_CMD_CAMERA_QUIT_VIDEO_MODE, req_id, NULL);
    UTIL_LOG_D("quit_video_mode_func");
    return UTIL_SUCCESS;
}

// 语音应用链路: START_recording
static int32_t _ao_start_recording_func(char *param, char *req_id)
{
    (void)param;
    if (_camera_cb) _camera_cb(C_MMI_CMD_CAMERA_VIDEO_RECORDING, req_id, NULL);
    UTIL_LOG_D("START_recording");
    return UTIL_SUCCESS;
}

// 语音应用链路: STOP_recording
static int32_t _ao_stop_recording_func(char *param, char *req_id)
{
    (void)param;
    if (_camera_cb) _camera_cb(C_MMI_CMD_CAMERA_QUIT_VIDEO_MODE, req_id, NULL);
    UTIL_LOG_D("STOP_recording");
    return UTIL_SUCCESS;
}

// 语音应用链路: SHOT_screen
static int32_t _ao_shot_screen_func(char *param, char *req_id)
{
    (void)param;
    if (_camera_cb) _camera_cb(C_MMI_CMD_CAMERA_TAKE_PHOTO, req_id, NULL);
    UTIL_LOG_D("SHOT_screen");
    return UTIL_SUCCESS;
}

// 语音应用链路: OFF_screen
static int32_t _ao_off_screen_func(char *param, char *req_id)
{
    (void)param;
    if (_camera_cb) _camera_cb(C_MMI_CMD_CAMERA_QUIT_CAMERA, req_id, NULL);
    UTIL_LOG_D("OFF_screen");
    return UTIL_SUCCESS;
}

int32_t c_mmi_cmd_camera_register(c_mmi_cmd_event_callback cb)
{
    _camera_cb = cb;

    // 多模态链路
    c_mm_cmd_register(C_MM_DOMAIN_GEN_CMD_STR, "quick_burst",          _mm_quick_burst_func);
    c_mm_cmd_register(C_MM_DOMAIN_GEN_CMD_STR, "take_photo",           _mm_take_photo_func);
    c_mm_cmd_register(C_MM_DOMAIN_GEN_CMD_STR, "open_camera",          _mm_open_camera_func);
    c_mm_cmd_register(C_MM_DOMAIN_GEN_CMD_STR, "quit_camera",          _mm_quit_camera_func);
    c_mm_cmd_register(C_MM_DOMAIN_GEN_CMD_STR, "open_photo_mode",      _mm_open_photo_mode_func);
    c_mm_cmd_register(C_MM_DOMAIN_GEN_CMD_STR, "quit_photo_mode",      _mm_quit_photo_mode_func);
    c_mm_cmd_register(C_MM_DOMAIN_GEN_CMD_STR, "open_camera_preview",  _mm_open_camera_preview_func);
    c_mm_cmd_register(C_MM_DOMAIN_GEN_CMD_STR, "quit_camera_preview",  _mm_quit_camera_preview_func);
    c_mm_cmd_register(C_MM_DOMAIN_GEN_CMD_STR, "video_recording",      _mm_video_recording_func);
    c_mm_cmd_register(C_MM_DOMAIN_GEN_CMD_STR, "open_video_mode",      _mm_open_video_mode_func);
    c_mm_cmd_register(C_MM_DOMAIN_GEN_CMD_STR, "quit_video_mode",      _mm_quit_video_mode_func);

    // 语音应用链路
    c_ao_cmd_register("START_recording", _ao_start_recording_func);
    c_ao_cmd_register("STOP_recording",  _ao_stop_recording_func);
    c_ao_cmd_register("SHOT_screen",     _ao_shot_screen_func);
    c_ao_cmd_register("OFF_screen",      _ao_off_screen_func);

    UTIL_LOG_I("done");
    return UTIL_SUCCESS;
}
