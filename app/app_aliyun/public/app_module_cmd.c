/*
* Copyright 2025 Alibaba Group Holding Ltd.
* Licensed under the Apache License, Version 2.0 (the "License");
* you may not use this file except in compliance with the License.
* You may obtain a copy of the License at
*     http: *www.apache.org/licenses/LICENSE-2.0
* Unless required by applicable law or agreed to in writing, software
* distributed under the License is distributed on an "AS IS" BASIS,
* WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
* See the License for the specific language governing permissions and
* limitations under the License.
*/

#include "c_mmi.h"
#include "c_mmi_cmd.h"
#include "c_mmi_cmd_application.h"
#include "c_mmi_cmd_brightness.h"
#include "c_mmi_cmd_camera.h"
#include "c_mmi_cmd_device.h"
#include "c_mmi_cmd_multimedia.h"
#include "c_mmi_cmd_music.h"
#include "c_mmi_cmd_music_radio.h"
#include "c_mmi_cmd_navigate.h"
#include "c_mmi_cmd_recording.h"
#include "c_mmi_cmd_screen.h"
#include "c_mmi_cmd_telephone.h"
#include "c_mmi_cmd_volume.h"
#include "c_mmi_cmd_voice_translate.h"
#include "c_mmi_cmd.h"


#if JZ_FREERTOS
#include "im_config.h"
#include "aliyun.h"
#endif

static uint8_t _log_level = UTIL_LOG_LV_DEFAULT;

static int32_t _cmd_vol_callback(uint32_t event, char *req_id, void *p)
{
    c_mm_volume_param_t *param = (c_mm_volume_param_t *)p;
    (void)req_id;

#if JZ_FREERTOS
    /* No prior mute in this session: restore unity gain on unmute. */
    static int volume_before_mute = 100;
    int current = im_aliyun_get_play_volume();
    int target;
    int ret;

    if (current < 0) {
        return UTIL_ERR_FAIL;
    }

    switch (event) {
    case C_MMI_CMD_VOLUME_SET:
        if (param == NULL) {
            return UTIL_ERR_FAIL;
        }
        target = (param->value <= 100U) ? (int)param->value : 100;
        break;
    case C_MMI_CMD_VOLUME_INCREASE:
        target = current + 10;
        break;
    case C_MMI_CMD_VOLUME_DECREASE:
        target = current - 10;
        break;
    case C_MMI_CMD_VOLUME_MUTE:
        target = 0;
        break;
    case C_MMI_CMD_VOLUME_UNMUTE:
        if (current != 0) {
            return UTIL_SUCCESS;
        }
        target = volume_before_mute;
        break;
    default:
        return UTIL_ERR_FAIL;
    }

    ret = im_aliyun_set_play_volume(target);
    if (ret != 0) {
        return UTIL_ERR_FAIL;
    }
    if (event == C_MMI_CMD_VOLUME_MUTE && current > 0) {
        volume_before_mute = current;
    }
    return UTIL_SUCCESS;

#else
    switch (event) {
        case C_MMI_CMD_VOLUME_SET:
            UTIL_LOG_I("set volume to [%u] for [%u]", param->value, param->type);
            break;
        case C_MMI_CMD_VOLUME_INCREASE:
            UTIL_LOG_I("increase volume by [%u] for [%u]", param->value, param->type);
            break;                          
        case C_MMI_CMD_VOLUME_DECREASE:
            UTIL_LOG_I("decrease volume by [%u] for [%u]", param->value, param->type);
            break;        
        case C_MMI_CMD_VOLUME_MUTE:
            UTIL_LOG_I("mute");
            break;                              
        case C_MMI_CMD_VOLUME_UNMUTE:
            UTIL_LOG_I("unmute");
            break;
        default:
            UTIL_LOG_W("invalid volume command");
            return UTIL_ERR_FAIL;
            break;
    }

    return UTIL_SUCCESS;
#endif /* JZ_FREERTOS */
}

static int32_t _cmd_bri_callback(uint32_t event, char *req_id, void *p)    
{
    c_mmi_cmd_brightness_param_t *param = (c_mmi_cmd_brightness_param_t *)p;
    (void)req_id;

    switch (event) {
        case C_MMI_CMD_BRIGHTNESS_SET:
            UTIL_LOG_I("set brightness to [%u]", param->value);
            break;
        case C_MMI_CMD_BRIGHTNESS_INCREASE:
            if (param->value == C_MMI_CMD_VALUE_UNDEFINED) {
                UTIL_LOG_I("increase brightness default");
            } else {
                UTIL_LOG_I("increase brightness by [%u]", param->value);
            }
            break;
        case C_MMI_CMD_BRIGHTNESS_DECREASE:
            if (param->value == C_MMI_CMD_VALUE_UNDEFINED) {
                UTIL_LOG_I("decrease brightness default");
            } else {
                UTIL_LOG_I("decrease brightness by [%u]", param->value);
            }
            break;
        default:
            UTIL_LOG_E("unknown brightness command");
            return UTIL_ERR_FAIL;
    }
    return UTIL_SUCCESS;
}

static int32_t _cmd_device_callback(uint32_t event, char *req_id, void *p)
{
    (void)req_id;
    switch (event) {
        case C_MMI_CMD_DEVICE_SHUTDOWN:
            UTIL_LOG_I("shutdown");
            break;
        case C_MMI_CMD_DEVICE_QUIT:
            UTIL_LOG_I("quit");
            break;
        case C_MMI_CMD_DEVICE_BACK:
            UTIL_LOG_I("back");
            break;
        case C_MMI_CMD_DEVICE_CONFIRM:
            if (p) {
                c_mmi_cmd_device_confirm_param_t *param = (c_mmi_cmd_device_confirm_param_t *)p;
                UTIL_LOG_I("confirm with record=%d", param->record);
            } else {
                UTIL_LOG_I("confirm");
            }
            break;
        case C_MMI_CMD_DEVICE_CANCEL:
            UTIL_LOG_I("cancel");
            break;
        case C_MMI_CMD_DEVICE_SELECT:
            if (p) {
                c_mmi_cmd_device_select_param_t *param = (c_mmi_cmd_device_select_param_t *)p;
                UTIL_LOG_I("select index=%u", param->index);
            } else {
                UTIL_LOG_I("select");
            }
            break;
        case C_MMI_CMD_DEVICE_CHECK_BATTERY:
            UTIL_LOG_I("check battery, req_id [%s]", req_id ? req_id : "");
            if (req_id) {
                cJSON *parameters = cJSON_CreateObject();
                cJSON *biz = cJSON_AddObjectToObject(parameters, "biz_params");
                cJSON *command_results = cJSON_AddArrayToObject(biz, "command_results");
                cJSON *result = cJSON_CreateObject();
                cJSON_AddItemToArray(command_results, result);
                cJSON_AddStringToObject(result, "command_request_id", req_id);
                cJSON *invoke_result = cJSON_AddObjectToObject(result, "invoke_result");
                cJSON *content = cJSON_AddObjectToObject(invoke_result, "content");
                cJSON_AddStringToObject(content, "type", "text");
                cJSON_AddStringToObject(content, "text", "电池电量:78");
                cJSON *structuredContent = cJSON_AddObjectToObject(invoke_result, "structuredContent");
                cJSON_AddBoolToObject(structuredContent, "success", cJSON_True);
                c_mmi_set_param_req2rsp(C_MMI_REQ2RSP_PROMPT, "", parameters);
            }
            break;
        default:
            UTIL_LOG_W("invalid device command: %u", event);
            return UTIL_ERR_FAIL;
    }
    return UTIL_SUCCESS;
}

static int32_t _cmd_multimedia_callback(uint32_t event, char *req_id, void *p)
{
    c_mmi_cmd_multimedia_param_t *param = (c_mmi_cmd_multimedia_param_t *)p;
    (void)req_id;

    switch (event) {
        case C_MMI_CMD_MULTIMEDIA_PLAY:
            UTIL_LOG_I("play multimedia");
            break;
        case C_MMI_CMD_MULTIMEDIA_START_OVER:
            UTIL_LOG_I("start over multimedia");
            break;
        case C_MMI_CMD_MULTIMEDIA_STOP:
            UTIL_LOG_I("stop multimedia");
            break;
        case C_MMI_CMD_MULTIMEDIA_RESUME_PLAY:
            UTIL_LOG_I("resume play multimedia");
            break;
        case C_MMI_CMD_MULTIMEDIA_NEXT:
            if (param && param->unit[0] != '\0') {
                UTIL_LOG_I("next multimedia unit=%s", param->unit);
            } else {
                UTIL_LOG_I("next multimedia");
            }
            break;
        case C_MMI_CMD_MULTIMEDIA_PREVIOUS:
            if (param && param->unit[0] != '\0') {
                UTIL_LOG_I("previous multimedia unit=%s", param->unit);
            } else {
                UTIL_LOG_I("previous multimedia");
            }
            break;
        case C_MMI_CMD_MULTIMEDIA_CHANGE:
            if (param && param->unit[0] != '\0') {
                UTIL_LOG_I("change multimedia unit=%s", param->unit);
            } else {
                UTIL_LOG_I("change multimedia");
            }
            break;
        default:
            UTIL_LOG_W("invalid multimedia command: %u", event);
            return UTIL_ERR_FAIL;
    }
    return UTIL_SUCCESS;
}

static int32_t _cmd_screen_callback(uint32_t event, char *req_id, void *p)
{
    (void)req_id;
    (void)p;
    switch (event) {
        case C_MMI_CMD_SCREEN_OFF:
            UTIL_LOG_I("turn screen off");
            break;
        case C_MMI_CMD_SCREEN_SHOT:
            UTIL_LOG_I("take screenshot");
            break;
        case C_MMI_CMD_SCREEN_RECORDING:
            UTIL_LOG_I("start screen recording");
            break;
        case C_MMI_CMD_SCREEN_STOP_RECORDING:
            UTIL_LOG_I("stop screen recording");
            break;
        default:
            UTIL_LOG_W("invalid screen command: %u", event);
            return UTIL_ERR_FAIL;
    }
    return UTIL_SUCCESS;
}

static int32_t _cmd_telephone_callback(uint32_t event, char *req_id, void *p)
{
    (void)req_id;
    (void)p;
    switch (event) {
        case C_MMI_CMD_TELEPHONE_CALL:
            UTIL_LOG_I("telephone call");
            break;
        case C_MMI_CMD_TELEPHONE_CONFIRM:
            UTIL_LOG_I("telephone confirm");
            break;
        case C_MMI_CMD_TELEPHONE_CANCEL:
            UTIL_LOG_I("telephone cancel");
            break;
        case C_MMI_CMD_TELEPHONE_OPEN_CALL:
            UTIL_LOG_I("open call");
            break;
        case C_MMI_CMD_TELEPHONE_QUIT_CALL:
            UTIL_LOG_I("quit call");
            break;
        case C_MMI_CMD_TELEPHONE_ANSWER_CALL:
            UTIL_LOG_I("answer call");
            break;
        case C_MMI_CMD_TELEPHONE_REJECT_PHONE:
            UTIL_LOG_I("reject phone");
            break;
        case C_MMI_CMD_TELEPHONE_UPDATE_CONTACTS:
            UTIL_LOG_I("update contacts");
            break;
        default:
            UTIL_LOG_W("invalid screen command: %u", event);
            return UTIL_ERR_FAIL;
    }
    return UTIL_SUCCESS;
}

static int32_t _cmd_camera_callback(uint32_t event, char *req_id, void *p)
{
    (void)req_id;
    switch (event) {
        case C_MMI_CMD_CAMERA_TAKE_PHOTO:
            UTIL_LOG_I("take photo");
            break;
        case C_MMI_CMD_CAMERA_QUICK_BURST:
            if (p) {
                c_mmi_cmd_camera_quick_burst_param_t *param = (c_mmi_cmd_camera_quick_burst_param_t *)p;
                UTIL_LOG_I("quick burst with %u photos", param->number);
            } else {
                UTIL_LOG_I("quick burst");
            }
            break;
        case C_MMI_CMD_CAMERA_OPEN_CAMERA:
            UTIL_LOG_I("open camera");
            break;
        case C_MMI_CMD_CAMERA_QUIT_CAMERA:
            UTIL_LOG_I("quit camera");
            break;
        case C_MMI_CMD_CAMERA_OPEN_PHOTO_MODE:
            UTIL_LOG_I("open photo mode");
            break;
        case C_MMI_CMD_CAMERA_QUIT_PHOTO_MODE:
            UTIL_LOG_I("quit photo mode");
            break;
        case C_MMI_CMD_CAMERA_OPEN_PREVIEW:
            UTIL_LOG_I("open camera preview");
            break;
        case C_MMI_CMD_CAMERA_QUIT_PREVIEW:
            UTIL_LOG_I("quit camera preview");
            break;
        case C_MMI_CMD_CAMERA_VIDEO_RECORDING:
            UTIL_LOG_I("start video recording");
            break;
        case C_MMI_CMD_CAMERA_OPEN_VIDEO_MODE:
            UTIL_LOG_I("open video mode");
            break;
        case C_MMI_CMD_CAMERA_QUIT_VIDEO_MODE:
            UTIL_LOG_I("quit video mode");
            break;
        default:
            UTIL_LOG_W("invalid camera command: %u", event);
            return UTIL_ERR_FAIL;
    }
    return UTIL_SUCCESS;
}

static int32_t _cmd_recording_callback(uint32_t event, char *req_id, void *p)
{
    c_mmi_cmd_recording_param_t *param = (c_mmi_cmd_recording_param_t *)p;
    (void)req_id;

    switch (event) {
        case C_MMI_CMD_RECORDING_AUDIO:
            if (param) {
                switch (param->audio_type) {
                    case C_MMI_CMD_AUDIO_TYPE_INTERNAL:
                        UTIL_LOG_I("start internal audio recording");
                        break;
                    case C_MMI_CMD_AUDIO_TYPE_EXTERNAL:
                        UTIL_LOG_I("start external audio recording");
                        break;
                    case C_MMI_CMD_AUDIO_TYPE_CALL:
                        UTIL_LOG_I("start call audio recording");
                        break;
                    default:
                        UTIL_LOG_I("start audio recording");
                        break;
                }
            } else {
                UTIL_LOG_I("start audio recording");
            }
            break;
        case C_MMI_CMD_RECORDING_QUIT_AUDIO:
            UTIL_LOG_I("quit audio recording");
            break;
        case C_MMI_CMD_RECORDING_STOP_AUDIO:
            UTIL_LOG_I("stop audio recording");
            break;
        default:
            UTIL_LOG_W("invalid recording command: %u", event);
            return UTIL_ERR_FAIL;
    }
    return UTIL_SUCCESS;
}

static int32_t _cmd_navigate_callback(uint32_t event, char *req_id, void *p)
{
    c_mmi_cmd_navigate_param_t *param = (c_mmi_cmd_navigate_param_t *)p;
    (void)req_id;

    switch (event) {
        case C_MMI_CMD_NAVIGATE_START:
            UTIL_LOG_I("start navigate");
            if (param) {
                if (param->to_poi[0] != '\0') {
                    UTIL_LOG_I("  to_poi: [%s]", param->to_poi);
                }
                if (param->from_poi[0] != '\0') {
                    UTIL_LOG_I("  from_poi: [%s]", param->from_poi);
                }
                if (param->travel_tool[0] != '\0') {
                    UTIL_LOG_I("  travel_tool: [%s]", param->travel_tool);
                }
                if (param->endLoc_city[0] != '\0') {
                    UTIL_LOG_I("  endLoc_city: [%s]", param->endLoc_city);
                }
                if (param->endLoc_poi[0] != '\0') {
                    UTIL_LOG_I("  endLoc_poi: [%s]", param->endLoc_poi);
                }
                if (param->endLoc_province[0] != '\0') {
                    UTIL_LOG_I("  endLoc_province: [%s]", param->endLoc_province);
                }
                if (param->endLoc_area[0] != '\0') {
                    UTIL_LOG_I("  endLoc_area: [%s]", param->endLoc_area);
                }
                if (param->startLoc_city[0] != '\0') {
                    UTIL_LOG_I("  startLoc_city: [%s]", param->startLoc_city);
                }
                if (param->startLoc_poi[0] != '\0') {
                    UTIL_LOG_I("  startLoc_poi: [%s]", param->startLoc_poi);
                }
                if (param->startLoc_province[0] != '\0') {
                    UTIL_LOG_I("  startLoc_province: [%s]", param->startLoc_province);
                }
                if (param->startLoc_area[0] != '\0') {
                    UTIL_LOG_I("  startLoc_area: [%s]", param->startLoc_area);
                }
            }
            break;
        case C_MMI_CMD_NAVIGATE_QUIT:
            UTIL_LOG_I("quit navigate");
            break;
        default:
            UTIL_LOG_W("invalid navigate command: %u", event);
            return UTIL_ERR_FAIL;
    }
    return UTIL_SUCCESS;
}

static int32_t _cmd_music_callback(uint32_t event, char *req_id, void *p)
{
    // p is non-NULL only when the event has parameters.
    c_mmi_cmd_music_param_t *param = (c_mmi_cmd_music_param_t *)p;
    (void)req_id;

    switch (event) {
        case C_MMI_CMD_MUSIC_PLAY:
            if (param) {
            UTIL_LOG_I("play music");
                // Check each string parameter and log it if non-empty.
                // For example, param->song[0] != '\0' checks for a non-empty song name.
                if (param->song[0] != '\0') {
                    UTIL_LOG_I(" params - song: [%s]", param->song);
                }
                if (param->artist[0] != '\0') {
                    UTIL_LOG_I(" params - artist: [%s]", param->artist);
                }
                if (param->album[0] != '\0') {
                    UTIL_LOG_I(" params - album: [%s]", param->album);
                }
                if (param->music_type[0] != '\0') {
                    UTIL_LOG_I(" params - type: [%s]", param->music_type);
                }
                if (param->style[0] != '\0') {
                    UTIL_LOG_I("params - style: [%s]", param->style);
                }
                if (param->language[0] != '\0') {
                    UTIL_LOG_I("params - language: [%s]", param->language);
                }
                if (param->general_tag[0] != '\0') {
                    UTIL_LOG_I("params - general_tag: [%s]", param->general_tag);
                }
                if (param->era[0] != '\0') {
                    UTIL_LOG_I("params - era: [%s]", param->era);
                }
                if (param->media_name[0] != '\0') {
                    UTIL_LOG_I("params - media_name: [%s]", param->media_name);
                }
                if (param->sort != C_MMI_CMD_MUSIC_SORT_UNKNOWN) {
                    UTIL_LOG_I("params - sort: [%u]", param->sort);
                }
            }
            break;
        case C_MMI_CMD_MUSIC_PLAY_DAILY_PLAYLIST:
            UTIL_LOG_I("play daily playlist");
            break;
        case C_MMI_CMD_MUSIC_PLAY_MY_COLLECTION:
            UTIL_LOG_I("play my collection");
            break;
        case C_MMI_CMD_MUSIC_PLAY_RANDOMLY:
            UTIL_LOG_I("play randomly");
            break;
        case C_MMI_CMD_MUSIC_LIKE:
            UTIL_LOG_I("like music");
            break;
        case C_MMI_CMD_MUSIC_UNLIKE:
            UTIL_LOG_I("unlike music");
            break;
        default:
            UTIL_LOG_W("invalid music command: %u", event);
            return UTIL_ERR_FAIL;
    }
    return UTIL_SUCCESS;
}

#if 0
static int32_t _mm_exit_music_func(char *json_str, char *req_id)
{
    (void)json_str;
    if (_music_cb) _music_cb(C_MMI_CMD_MUSIC_RADIO_EXIT, req_id, NULL);
    UTIL_LOG_D("play_daily_playlist");
    return UTIL_SUCCESS;
}
#endif

static int32_t _cmd_music_radio_callback(uint32_t event, char *req_id, void *p)
{
    c_mmi_cmd_music_radio_param_t *param = (c_mmi_cmd_music_radio_param_t *)p;
    (void)req_id;

    switch (event) {
        case C_MMI_CMD_MUSIC_RADIO_PLAY:
            UTIL_LOG_I("play [%s] [%s]", param->name, param->url);
		#if JZ_FREERTOS
            int ret = im_aliyun_play_url(param->url);
            if (ret != 0) {
                UTIL_LOG_E("start url audio failed: %d", ret);
                return UTIL_ERR_FAIL;
            }
		#endif
            break;
        default:
            UTIL_LOG_W("invalid music command: %u", event);
            return UTIL_ERR_FAIL;
    }
    return UTIL_SUCCESS;
}

static int32_t _cmd_application_callback(uint32_t event, char *req_id, void *p)
{
    (void)req_id;
    switch (event) {
        // Commands without parameters
        case C_MM_CMD_APP_OPEN_NOTIFICATION:
            UTIL_LOG_I("open notification");
            break;
        case C_MM_CMD_APP_QUIT_NOTIFICATION:
            UTIL_LOG_I("quit notification");
            break;
        case C_MM_CMD_APP_CLEAN_NOTIFICATION:
            UTIL_LOG_I("clean notification");
            break;
        case C_MM_CMD_APP_OPEN_PHOTOS:
            UTIL_LOG_I("open photos");
            break;
        case C_MM_CMD_APP_QUIT_PHOTOS:
            UTIL_LOG_I("quit photos");
            break;
        case C_MM_CMD_APP_OPEN_PLAYER:
            UTIL_LOG_I("open player (multimedia control)");
            break;
        case C_MM_CMD_APP_QUIT_PLAYER:
            UTIL_LOG_I("quit player (multimedia control)");
            break;
        case C_MM_CMD_APP_OPEN_APP_CENTER:
            UTIL_LOG_I("open app center");
            break;
        case C_MM_CMD_APP_QUIT_APP_CENTER:
            UTIL_LOG_I("quit app center");
            break;
        case C_MM_CMD_APP_OPEN_PROMPTER:
            UTIL_LOG_I("open prompter");
            break;
        case C_MM_CMD_APP_QUIT_PROMPTER:
            UTIL_LOG_I("quit prompter");
            break;
        case C_MM_CMD_APP_OPEN_SYSTEM_UPDATE:
            UTIL_LOG_I("open system update");
            break;
        case C_MM_CMD_APP_QUIT_SYSTEM_UPDATE:
            UTIL_LOG_I("quit system update");
            break;
        case C_MM_CMD_APP_OPEN_DND_MODE:
            UTIL_LOG_I("open do not disturb mode");
            break;
        case C_MM_CMD_APP_QUIT_DND_MODE:
            UTIL_LOG_I("quit do not disturb mode");
            break;
        case C_MM_CMD_APP_OPEN_AUTO_BRIGHTNESS:
            UTIL_LOG_I("open auto brightness");
            break;
        case C_MM_CMD_APP_QUIT_AUTO_BRIGHTNESS:
            UTIL_LOG_I("quit auto brightness");
            break;
        case C_MM_CMD_APP_OPEN_VR_CALIBRATION:
            UTIL_LOG_I("open VR calibration");
            break;
        case C_MM_CMD_APP_QUIT_VR_CALIBRATION:
            UTIL_LOG_I("quit VR calibration");
            break;
        
        // Commands with parameters
        case C_MM_CMD_APP_OPEN_APP: {
            c_mm_cmd_app_name_param_t *param = (c_mm_cmd_app_name_param_t *)p;
            if (param && param->app_name[0] != '\0') {
                UTIL_LOG_I("open app: [%s]", param->app_name);
            } else {
                UTIL_LOG_I("open app without app_name param");
            }
            break;
        }
        case C_MM_CMD_APP_QUIT_APP: {
            c_mm_cmd_app_name_param_t *param = (c_mm_cmd_app_name_param_t *)p;
            if (param && param->app_name[0] != '\0') {
                UTIL_LOG_I("quit app: [%s]", param->app_name);
            } else {
                UTIL_LOG_I("quit app without app_name param");
            }
            break;
        }
        case C_MM_CMD_APP_OPEN_SETTING: {
            c_mm_cmd_app_setting_param_t *param = (c_mm_cmd_app_setting_param_t *)p;
            if (param && param->type[0] != '\0') {
                UTIL_LOG_I("open setting: [%s]", param->type);
            } else {
                UTIL_LOG_I("open setting without type param");
            }
            break;
        }
        case C_MM_CMD_APP_QUIT_SETTING: {
            c_mm_cmd_app_setting_param_t *param = (c_mm_cmd_app_setting_param_t *)p;
            if (param && param->type[0] != '\0') {
                UTIL_LOG_I("quit setting: [%s]", param->type);
            } else {
                UTIL_LOG_I("quit setting without type param");
            }
            break;
        }

        default:
            UTIL_LOG_W("invalid application command: %u", event);
            return UTIL_ERR_FAIL;
    }
    return UTIL_SUCCESS;
}

static int32_t _cmd_bypass(char *cmd, char *param, char *req_id)
{
    UTIL_LOG_D("[%s/%p/%p]", cmd, param, req_id);
    if (param) UTIL_LOG_D("param[%s]", param);
    return UTIL_SUCCESS;
}

int32_t app_cmd_init(void)
{
    // Check that each command module loads successfully.
    int32_t err;
    
    err = c_mmi_cmd_application_register(_cmd_application_callback);
    if (err) {
        UTIL_LOG_E("application no load");
    }

    err = c_mmi_cmd_brightness_register(_cmd_bri_callback);
    if (err) {
        UTIL_LOG_E("brightness no load");
    }
    
    // err = c_mmi_cmd_camera_register(_cmd_camera_callback);
    // if (err) {
    //     UTIL_LOG_E("camera no load");
    // }
    
    // err = c_mmi_cmd_device_register(_cmd_device_callback);
    // if (err) {
    //     UTIL_LOG_E("device no load");
    // }
    
    // err = c_mmi_cmd_multimedia_register(_cmd_multimedia_callback);
    // if (err) {
    //     UTIL_LOG_E("multimedia no load");
    // }

    // err = c_mmi_cmd_music_register(_cmd_music_callback);
    // if (err) {
    //     UTIL_LOG_E("music no load");
    // }

    // err = c_mmi_cmd_music_radio_register(_cmd_music_radio_callback);
    // if (err) {
    //     UTIL_LOG_E("music_radio no load");
    // }

    // err = c_mmi_cmd_navigate_register(_cmd_navigate_callback);
    // if (err) {
    //     UTIL_LOG_E("navigate no load");
    // }

    // err = c_mmi_cmd_recording_register(_cmd_recording_callback);
    // if (err) {
    //     UTIL_LOG_E("recording no load");
    // }

    // err = c_mmi_cmd_screen_register(_cmd_screen_callback);
    // if (err) {
    //     UTIL_LOG_E("screen no load");
    // }

    // err = c_mmi_cmd_telephone_register(_cmd_telephone_callback);
    // if (err) {
    //     UTIL_LOG_E("telephone no load");
    // }

    // err = c_mmi_cmd_voice_translate_register(NULL);
    // if (err) {
    //     UTIL_LOG_E("voice_translate no load");
    // }

    err = c_mmi_cmd_volume_register(_cmd_vol_callback);
    if (err) {
        UTIL_LOG_E("volume no load");
    }
	#if 0
    err = c_mmi_cmd_bypass_register(_cmd_bypass);
    if (err) {
        UTIL_LOG_E("volume no load");
    }
    #endif
	
    err = c_mmi_cmd_music_radio_register(_cmd_music_radio_callback);
    if (err) {
        UTIL_LOG_E("volume no load");
    }

    UTIL_LOG_I("done");
    return UTIL_SUCCESS;
}
