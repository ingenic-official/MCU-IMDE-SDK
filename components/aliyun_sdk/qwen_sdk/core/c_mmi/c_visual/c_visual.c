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

#include "cJSON.h"
#include "mbedtls/base64.h"

#include "c_mmi.h"
#include "c_visual.h"
#include "util_double_buffer.h"

static uint8_t _log_level = UTIL_LOG_LV_DEFAULT;

#define C_VISUAL_MAX_IMAGE_SIZE     (180 * 1024)
#define C_VISUAL_URL_MAX_LENGTH     (1024)

enum {
    C_VISUAL_LIVEAI_CMD_START = 0,
    C_VISUAL_LIVEAI_CMD_END
};

typedef struct _mmi_visual_info_t {
    uint8_t inited;
    uint8_t work_mode;
    uint32_t image_count;

    c_visual_config_t config;
    int64_t next_time;

    uint32_t buffer_size;
    char *buffer;

    uint8_t dbuffer_lock;
    util_double_buffer_t dbuffer;
} mmi_visual_info_t;

static mmi_visual_info_t _visual_info = { 0 };

static int32_t _visual_vqa_func(char *params, char *req_id)
{
    (void)(params);
    if ((_visual_info.config.visual_mode & C_VISUAL_MODE_VQA) == 0) {
        UTIL_LOG_E("unsupported [%d]", _visual_info.config.visual_mode);
        return UTIL_ERR_UNSUPPORT;
    }
    if (c_mmi_get_work_mode() == C_MMI_MODE_TAP2TALK) {
        UTIL_LOG_I("disable speech in tap");
        c_mmi_speech_set(0);
    }
    c_mmi_agent_takeover(1);
    _visual_info.work_mode = C_VISUAL_MODE_VQA;
    // 通过 image_count 使能 visual task
    _visual_info.image_count = 1;
    _visual_info.config.event_callback(C_VISUAL_EVENT_VQA_START, req_id, NULL);
    return UTIL_SUCCESS;
}

static cJSON *_liveai_get_cmd(uint8_t cmd)
{
    cJSON* parameters = cJSON_CreateObject();
    if (parameters == NULL) {
        UTIL_LOG_E("create parameters failed");
        return NULL;
    }
    
    cJSON* biz_params = cJSON_CreateObject();
    if (biz_params == NULL) {
        UTIL_LOG_E("create biz_params failed");
        cJSON_Delete(parameters);
        return NULL;
    }
    cJSON_AddItemToObject(parameters, "biz_params", biz_params);

    cJSON* videos = cJSON_CreateArray();
    if (videos == NULL) {
        cJSON_Delete(parameters);
        UTIL_LOG_E("create videos failed");
        return NULL;
    }
    cJSON_AddItemToObject(biz_params, "videos", videos);

    cJSON* video_type = cJSON_CreateObject();
    if (video_type == NULL) {
        cJSON_Delete(parameters);
        UTIL_LOG_E("create video_type failed");
        return NULL;
    }
    cJSON_AddItemToArray(videos, video_type);

    cJSON_AddStringToObject(video_type, "type", "voicechat_video_channel");
    cJSON_AddStringToObject(video_type, "action", (cmd == C_VISUAL_LIVEAI_CMD_START) ? "connect" : "exit");
    
    return parameters;
}

static int32_t _visual_liveai_start(char *params, char *req_id)
{
    (void)(params);
    if ((_visual_info.config.visual_mode & C_VISUAL_MODE_LIVE_AI) == 0) {
        UTIL_LOG_E("unsupported [%d]", _visual_info.config.visual_mode);
        return UTIL_ERR_UNSUPPORT;
    }
    c_mmi_agent_takeover(1);
    // 发送开始指令
    c_mmi_set_param_req2rsp(C_MMI_REQ2RSP_PROMPT, "", _liveai_get_cmd(C_VISUAL_LIVEAI_CMD_START));
    _visual_info.work_mode = C_VISUAL_MODE_LIVE_AI;
    // 通过 image_count 使能 visual task
    _visual_info.image_count += 7200;
    _visual_info.config.event_callback(C_VISUAL_EVENT_LIVEAI_START, req_id, NULL);
    return UTIL_SUCCESS;
}

static int32_t _visual_liveai_start_done(char *params, char *req_id)
{
    (void)params;
    (void)req_id;
    UTIL_LOG_I("liveai start done");
    c_mmi_agent_takeover(0);

    return UTIL_SUCCESS;
}

static int32_t _visual_liveai_stop(char *params, char *req_id)
{
    (void)(params);
    _visual_info.work_mode = C_VISUAL_MODE_NONE;
    _visual_info.image_count = 0;
    // 发送结束指令
    c_mmi_set_param_req2rsp(C_MMI_REQ2RSP_PROMPT, "", _liveai_get_cmd(C_VISUAL_LIVEAI_CMD_END));
    _visual_info.config.event_callback(C_VISUAL_EVENT_LIVEAI_STOP, req_id, NULL);
    return UTIL_SUCCESS;
}

static int32_t _visual_liveai_stop_done(char *params, char *req_id)
{
    (void)params;
    (void)req_id;
    UTIL_LOG_I("liveai end done");
    return UTIL_SUCCESS;
}

static int32_t _visual_omni_start(char *params, char *req_id)
{
    (void)(params);
    if ((_visual_info.config.visual_mode & C_VISUAL_MODE_OMNI) == 0) {
        UTIL_LOG_E("unsupported [%d]", _visual_info.config.visual_mode);
        return UTIL_ERR_UNSUPPORT;
    }
    if (c_mmi_get_work_mode() != C_MMI_MODE_DUPLEX) {
        UTIL_LOG_E("unsupported in [%d]", c_mmi_get_work_mode());
        return UTIL_ERR_UNSUPPORT;
    }
    c_mmi_agent_takeover(1);
    _visual_info.work_mode = C_VISUAL_MODE_OMNI;
    // 通过 image_count 使能 visual task
    _visual_info.image_count += 7200;
    _visual_info.config.event_callback(C_VISUAL_EVENT_LIVEAI_START, req_id, NULL);
    return UTIL_SUCCESS;
}

static int32_t _visual_omni_stop(char *params, char *req_id)
{
    (void)(params);
    _visual_info.work_mode = C_VISUAL_MODE_NONE;
    _visual_info.image_count = 0;
    _visual_info.config.event_callback(C_VISUAL_EVENT_LIVEAI_STOP, req_id, NULL);
    return UTIL_SUCCESS;
}

static cJSON *_gen_proactor_cmd(char *request_id)
{
    cJSON* parameters = cJSON_CreateObject();
    if (parameters == NULL) {
        UTIL_LOG_E("create parameters failed");
        return NULL;
    }
    
    cJSON* biz_params = cJSON_CreateObject();
    if (biz_params == NULL) {
        UTIL_LOG_E("create biz_params failed");
        cJSON_Delete(parameters);
        return NULL;
    }
    cJSON_AddItemToObject(parameters, "biz_params", biz_params);

    cJSON* command_results = cJSON_CreateArray();
    if (command_results == NULL) {
        cJSON_Delete(parameters);
        UTIL_LOG_E("create command_results failed");
        return NULL;
    }
    cJSON_AddItemToObject(biz_params, "command_results", command_results);

    cJSON* command_result = cJSON_CreateObject();
    if (command_result == NULL) {
        cJSON_Delete(parameters);
        UTIL_LOG_E("create command_result failed");
        return NULL;
    }
    cJSON_AddItemToArray(command_results, command_result);

    cJSON_AddStringToObject(command_result, "command_request_id", request_id);

    cJSON* invoke_result = cJSON_CreateObject();
    if (invoke_result == NULL) {
        cJSON_Delete(parameters);
        UTIL_LOG_E("create invoke_result failed");
        return NULL;
    }
    cJSON_AddItemToObject(command_result, "invoke_result", invoke_result);

    cJSON* structuredContent = cJSON_CreateObject();
    if (structuredContent == NULL) {
        cJSON_Delete(parameters);
        UTIL_LOG_E("create structuredContent failed");
        return NULL;
    }
    cJSON_AddItemToObject(invoke_result, "structuredContent", structuredContent);
    cJSON_AddBoolToObject(structuredContent, "success", true);

    return parameters;
}

static int32_t _visual_open_stream_func(char *params, char *req_id)
{
    (void)params;
    if ((_visual_info.config.visual_mode & C_VISUAL_MODE_PROACTOR) == 0) {
        UTIL_LOG_E("unsupported [%d]", _visual_info.config.visual_mode);
        return UTIL_ERR_UNSUPPORT;
    }
    // if (c_mmi_get_work_mode() != C_MMI_MODE_DUPLEX) {
    //     UTIL_LOG_E("unsupported in [%d]", c_mmi_get_work_mode());
    //     return UTIL_ERR_UNSUPPORT;
    // }
    c_mmi_agent_takeover(1);

    // 发送反馈指令
    c_mmi_set_param_req2rsp(C_MMI_REQ2RSP_PROMPT, NULL, _gen_proactor_cmd(req_id));
    _visual_info.work_mode = C_VISUAL_MODE_PROACTOR;
    // 通过 image_count 使能 visual task
    _visual_info.image_count += 7200;
    _visual_info.config.event_callback(C_VISUAL_EVENT_PROACTOR_START, req_id, NULL);
    return UTIL_SUCCESS;
}

static int32_t _visual_close_stream_func(char *params, char *req_id)
{
    // 发送反馈指令
    c_mmi_set_param_req2rsp(C_MMI_REQ2RSP_PROMPT, NULL, _gen_proactor_cmd(params));
    _visual_info.work_mode = C_VISUAL_MODE_NONE;
    _visual_info.image_count = 0;
    _visual_info.config.event_callback(C_VISUAL_EVENT_PROACTOR_STOP, req_id, NULL);
    return UTIL_SUCCESS;
}

static int32_t _visual_deinit(void)
{
    return UTIL_SUCCESS;
}

int32_t c_visual_config(c_visual_config_t* config)
{
    int32_t err;

    if (_visual_info.inited == 1) {
        _visual_info.image_count = 0;
        UTIL_LOG_W("inited already");
        return UTIL_SUCCESS;
    }

    UTIL_LOG_D("mode %d", config->visual_mode);
    if (config->visual_mode == C_VISUAL_MODE_NONE) {
        UTIL_LOG_W("visual_mode is invalid");
        return UTIL_ERR_INVALID_PARAM;
    }
    if (config->event_callback == NULL) {
        UTIL_LOG_E("event_callback is NULL");
        return UTIL_ERR_INVALID_PARAM;
    }

    if (c_mmi_get_state() > C_MMI_STATE_NO_INIT) {
        UTIL_LOG_E("visual MUST config BEFORE c_mmi init");
        return UTIL_ERR_INIT_FAIL;
    }

    memcpy(&_visual_info.config, config, sizeof(c_visual_config_t));
    if (_visual_info.config.fps == 0 || _visual_info.config.fps > 2) {
        UTIL_LOG_W("fps err [%d], set to default [2]", _visual_info.config.fps);
        _visual_info.config.fps = 2;
    }
    if (_visual_info.config.image_size == 0 || _visual_info.config.image_size > C_VISUAL_MAX_IMAGE_SIZE) {
        UTIL_LOG_W("image size err [%d], set to max [%d]", _visual_info.config.image_size, C_VISUAL_MAX_IMAGE_SIZE);
        _visual_info.config.image_size = C_VISUAL_MAX_IMAGE_SIZE;
    }
    UTIL_LOG_D("VISUAL set params success");

    c_mmi_set_upstream_type(C_MMI_STREAM_TYPE_AUDIO_AND_VIDEO);     // 升级为视频链路
    UTIL_LOG_I("upgrade to video stream");

    UTIL_LOG_I("malloc image buffer [%d]", _visual_info.config.image_size);
    err = util_double_buffer_init(&_visual_info.dbuffer, _visual_info.config.image_size);
    if (err) {
        UTIL_LOG_E("malloc image buffer err [%d]", err);
        _visual_deinit();
        return UTIL_ERR_NO_MEMORY;
    }
    if (_visual_info.config.data_type == C_VISUAL_DATA_BASE64) {
        _visual_info.buffer_size = (_visual_info.config.image_size / 3 + (_visual_info.config.image_size % 3 ? 1 : 0)) * 4;
    } else {
        _visual_info.buffer_size = C_VISUAL_URL_MAX_LENGTH;
    }
    UTIL_LOG_I("create base64 buffer [%d]", _visual_info.buffer_size);
    _visual_info.buffer = util_malloc(_visual_info.buffer_size);
    if (_visual_info.buffer == NULL) {
        UTIL_LOG_E("malloc base64 buffer fail");
        _visual_deinit();
        return UTIL_ERR_NO_MEMORY;
    }
    
    if (_visual_info.config.visual_mode & C_VISUAL_MODE_VQA) {
        c_mm_cmd_register(C_MM_DOMAIN_VISUAL_VQA_STR, C_MM_CMD_VISUAL_VQA_STR, _visual_vqa_func);
    }
    if (_visual_info.config.visual_mode & C_VISUAL_MODE_LIVE_AI) {
        c_mm_cmd_register(C_MM_DOMAIN_VISUAL_VIDEO_CHAT_STR, C_MM_CMD_VISUAL_VIDEO_CHAT_OPEN_STR, _visual_liveai_start);
        c_mm_cmd_register(C_MM_DOMAIN_VISUAL_VIDEO_CHAT_STR, C_MM_CMD_VISUAL_VIDEO_CALL_SWITCH_STR, _visual_liveai_start_done);
        c_mm_cmd_register(C_MM_DOMAIN_VISUAL_VIDEO_CHAT_STR, C_MM_CMD_VISUAL_VIDEO_CHAT_QUIT_STR, _visual_liveai_stop);
        c_mm_cmd_register(C_MM_DOMAIN_VISUAL_VIDEO_CHAT_STR, C_MM_CMD_VISUAL_VIDEO_CALL_EXIT_STR, _visual_liveai_stop_done);
    }
    if (_visual_info.config.visual_mode & C_VISUAL_MODE_OMNI) {
        c_mm_cmd_register(C_MM_DOMAIN_VISUAL_OMNI, C_MM_CMD_VISUAL_OMNI_OPEN, _visual_omni_start);
        c_mm_cmd_register(C_MM_DOMAIN_VISUAL_OMNI, C_MM_CMD_VISUAL_OMNI_QUIT, _visual_omni_stop);
    }
    if (_visual_info.config.visual_mode & C_VISUAL_MODE_TRANSLATE) {
        // 复用 VQA
        c_mm_cmd_register(C_MM_DOMAIN_VISUAL_TRANSLATE_STR, C_MM_CMD_VISUAL_VQA_STR, _visual_vqa_func);
    }
    if (_visual_info.config.visual_mode & C_VISUAL_MODE_PROACTOR) {
        c_mm_cmd_register(C_MM_DOMAIN_VISUAL_PROACTOR_STR, C_MM_CMD_VISUAL_PROACTOR_OPEN_STREAM, _visual_open_stream_func);
        c_mm_cmd_register(C_MM_DOMAIN_VISUAL_PROACTOR_STR, C_MM_CMD_VISUAL_PROACTOR_CLOSE_STREAM, _visual_close_stream_func);
    }
    if (_visual_info.config.visual_mode & C_VISUAL_MODE_REMINDER) {
        // 复用 VQA
        c_mm_cmd_register(C_MM_DOMAIN_VISUAL_REMINDER_STR, C_MM_CMD_VISUAL_VQA_STR, _visual_vqa_func);
    }
    if (_visual_info.config.visual_mode & C_VISUAL_MODE_GUIDE) {
        // 复用 liveAI
        c_mm_cmd_register(C_MM_DOMAIN_VISUAL_GUIDE_STR, C_MM_CMD_VISUAL_VIDEO_CHAT_OPEN_STR, _visual_liveai_start);
        c_mm_cmd_register(C_MM_DOMAIN_VISUAL_GUIDE_STR, C_MM_CMD_VISUAL_VIDEO_CALL_SWITCH_STR, _visual_liveai_start_done);
        c_mm_cmd_register(C_MM_DOMAIN_VISUAL_GUIDE_STR, C_MM_CMD_VISUAL_VIDEO_CHAT_QUIT_STR, _visual_liveai_stop);
        c_mm_cmd_register(C_MM_DOMAIN_VISUAL_GUIDE_STR, C_MM_CMD_VISUAL_VIDEO_CALL_EXIT_STR, _visual_liveai_stop_done);
    }

    _visual_info.inited = 1;

    UTIL_LOG_I("done");
    // for test start
    // extern int32_t c_camera_open(void);
    // c_camera_open();
    // _visual_info.image_count = 7200;
    // for test end
    return UTIL_SUCCESS;
}

static cJSON *_vqa_get_params(char data_type, char *data)
{
    cJSON* parameters = cJSON_CreateObject();
    if (parameters == NULL) {
        UTIL_LOG_E("create parameters failed");
        return NULL;
    }
    
    cJSON* image_array = cJSON_CreateArray();
    if (image_array == NULL) {
        UTIL_LOG_E("create image_array failed");
        cJSON_Delete(parameters);
        return NULL;
    }
    cJSON_AddItemToObject(parameters, "images", image_array);

    cJSON* image = cJSON_CreateObject();
    if (image == NULL) {
        UTIL_LOG_E("create image failed");
        cJSON_Delete(parameters);
        return NULL;
    }
    cJSON_AddItemToArray(image_array, image);
    
    // 根据数据类型添加相应字段
    const char* type_str = (data_type == C_VISUAL_DATA_BASE64) ? "base64" : "url";
    cJSON_AddStringToObject(image, "type", type_str);
    cJSON_AddStringToObject(image, "value", data);
    
    return parameters;
}

static cJSON *_liveai_get_images(char data_type, char *data)
{
    cJSON *images = cJSON_CreateArray();
    if (images == NULL) {
        UTIL_LOG_E("create images failed");
        return NULL;
    }

    cJSON *image = cJSON_CreateObject();
    if (image == NULL) {
        UTIL_LOG_E("create image failed");
        cJSON_Delete(images);
        return NULL;
    }
    cJSON_AddItemToArray(images, image);

    // 根据数据类型添加相应字段
    const char* type_str = (data_type == C_VISUAL_DATA_BASE64) ? "base64" : "url";
    cJSON_AddStringToObject(image, "type", type_str);
    cJSON_AddStringToObject(image, "value", data);
    
    return images;
}

int32_t c_visual_update_url(char *url, uint32_t url_len)
{
    if (url == NULL || url_len == 0) {
        UTIL_LOG_E("param err [%p/%d]", url, url_len);
        return UTIL_ERR_INVALID_PARAM;
    }

    if (url_len > _visual_info.buffer_size) {
        UTIL_LOG_E("url len err [%d > %d]", url_len, _visual_info.buffer_size);
        return UTIL_ERR_INVALID_PARAM;
    }

    memcpy(_visual_info.buffer, url, url_len + 1);
    return UTIL_SUCCESS;
}


// 由外部创建task后调用该handle，驱动visual模块获取图像数据并发送
int32_t c_visual_task_handle(void)
{
    if (_visual_info.inited == 0) {
        util_msleep(10);
        return UTIL_ERR_NO_INIT;
    }
    // _visual_wdg_update();

    if (_visual_info.image_count == 0) {
        util_msleep(10);
        return UTIL_SUCCESS;
    }

    switch (_visual_info.config.data_type) {
        case C_VISUAL_DATA_BASE64:
        {
            uint32_t image_size;
            uint8_t *image = NULL;
            uint32_t out_size;

            if (_visual_info.dbuffer.front_size == 0) {
                // 10ms后重新尝试获取图片
                util_msleep(10);
                return UTIL_SUCCESS;
            }

            _visual_info.dbuffer_lock = 1;
            image = _visual_info.dbuffer.buffer_front;
            image_size = _visual_info.dbuffer.front_size;

            // base64 编码
            mbedtls_base64_encode((uint8_t *)_visual_info.buffer, _visual_info.buffer_size, (size_t*)&out_size, image, image_size);
            // UTIL_LOG_D("base64 out [%d]", out_size);
            _visual_info.dbuffer_lock = 0;
            break;
        }
        case C_VISUAL_DATA_URL:
        {
            uint32_t url_len;

            url_len = strlen((char *)_visual_info.buffer);
            if (url_len == 0) {
                UTIL_LOG_E("url is 0 [%d]", url_len);
                return UTIL_ERR_FAIL;
            }
            break;
        }
        default:
            break;
    }

    // 发送数据
    switch (_visual_info.work_mode) {
        case C_VISUAL_MODE_VQA:
        {
            cJSON *parameters = _vqa_get_params(_visual_info.config.data_type, _visual_info.buffer);
            if (parameters) {
                c_mmi_set_param_req2rsp(C_MMI_REQ2RSP_PROMPT, "", parameters);
            }
            break;
        }
        case C_VISUAL_MODE_LIVE_AI:
        case C_VISUAL_MODE_OMNI:
        case C_VISUAL_MODE_PROACTOR:
        { 
            cJSON *images = _liveai_get_images(_visual_info.config.data_type, _visual_info.buffer);
            if (images) {
                c_mmi_update_images(images);
            }
            break;
        }
        default:
            break;
    }
    if (_visual_info.config.data_type == C_VISUAL_DATA_URL) {
        _visual_info.buffer[0] = '\0';
    }
    _visual_info.image_count--;
    if (_visual_info.image_count) {
        // 计算休眠时间
        switch (_visual_info.work_mode) {
            case C_VISUAL_MODE_LIVE_AI:
            case C_VISUAL_MODE_OMNI:
            case C_VISUAL_MODE_PROACTOR:
            {
                _visual_info.config.event_callback(C_VISUAL_EVENT_LIVEAI_ACTION, NULL, NULL);
                int64_t now;
                now = util_now_ms();
                if (now < _visual_info.next_time) {
                    UTIL_LOG_D("sleep [%d]", (int)(_visual_info.next_time - now));
                    util_msleep(_visual_info.next_time - now);
                }
                if (_visual_info.next_time == 0) {
                    _visual_info.next_time = now + 1000 / _visual_info.config.fps;
                } else {
                    _visual_info.next_time += 1000 / _visual_info.config.fps;
                }
                break;
            }
            default:
                break;
        }
    } else {
        c_mmi_agent_takeover(0);
        switch (_visual_info.work_mode) {
            case C_VISUAL_MODE_VQA:
                _visual_info.config.event_callback(C_VISUAL_EVENT_VQA_END, NULL, NULL);
                break;
            case C_VISUAL_MODE_LIVE_AI:
            case C_VISUAL_MODE_OMNI:
                _visual_info.config.event_callback(C_VISUAL_EVENT_LIVEAI_STOP, NULL, NULL);
                break;
            case C_VISUAL_MODE_PROACTOR:
                _visual_info.config.event_callback(C_VISUAL_EVENT_PROACTOR_STOP, NULL, NULL);
                break;
            default:
                break;
        }
        _visual_info.work_mode = C_VISUAL_MODE_NONE;
    }

    return UTIL_SUCCESS;
}

int32_t c_visual_data_reset(void)
{
    if (_visual_info.inited == 0) {
        UTIL_LOG_E("not init");
        return UTIL_ERR_NO_INIT;
    }

    util_double_buffer_reset(&_visual_info.dbuffer);
    _visual_info.dbuffer_lock = 0;

    return UTIL_SUCCESS;
}

uint8_t *c_visual_image_get_buffer(uint32_t *size)
{
    if (_visual_info.inited == 0) {
        UTIL_LOG_E("not init");
        *size = 0;
        return NULL;
    }

    *size = _visual_info.dbuffer.buffer_size;
    return _visual_info.dbuffer.buffer_back;
}

int32_t c_visual_image_action(uint32_t image_size)
{
    if (_visual_info.inited == 0) {
        UTIL_LOG_E("not init");
        return UTIL_ERR_NO_INIT;
    }

    if (_visual_info.dbuffer_lock == 1) {
        UTIL_LOG_E("dbuffer busy, drop the image");
        return UTIL_ERR_BUSY;
    }

    _visual_info.dbuffer.back_used = image_size;
    util_double_buffer_swap(&_visual_info.dbuffer);
    return UTIL_SUCCESS;

}

// for test
uint8_t *c_visual_test_get_image(uint32_t *image_size)
{ 
    if (_visual_info.inited == 0) {
        UTIL_LOG_E("not init");
        return NULL;
    }
    if (_visual_info.dbuffer_lock) {
        UTIL_LOG_E("busy");
        return NULL;
    }

    _visual_info.dbuffer_lock = 1;
    *image_size = _visual_info.dbuffer.front_size;
    return _visual_info.dbuffer.buffer_front;
}

void c_visual_test_free(void)
{
    _visual_info.dbuffer_lock = 0;
}
