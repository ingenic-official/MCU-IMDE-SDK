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

#include "c_mmi.h"

static uint8_t _log_level = UTIL_LOG_LV_DEFAULT;

#if CONFIG_ENV_PRE
#define C_MMI_HOST                      "poc-dashscope.aliyuncs.com"
#else
#define C_MMI_HOST                      "dashscope.aliyuncs.com"
#endif
#define C_MMI_HOST_GLOBAL               "multimodal-dialog-intl.aliyuncs.com"
#define C_MMI_API                       "/api-ws/v1/inference"
#define C_MMI_PORT                      "443"

#define C_MMI_HEARTBEAT_TIME            (20 * 1000)
#define C_MMI_HEARTBEAT_TIMEOUT         (C_MMI_HEARTBEAT_TIME * 3 + 1000)

static mmi_info_t _mmi_info = { 0 };
/******************************待重载函数声明区*************************************/
__attribute__((weak)) int32_t c_mm_vl_deinit(void)
{
    return UTIL_SUCCESS;
}

/*********************************************************************************/

mmi_info_t *c_mmi_get_info(void)
{
    return &_mmi_info;
}

uint8_t c_mmi_get_state(void)
{
    return _mmi_info.state;
}

char *c_mmi_get_wss_host(void)
{
    return C_MMI_HOST;
}

char *c_mmi_get_wss_host_global(void)
{
    return C_MMI_HOST_GLOBAL;
}

char *c_mmi_get_wss_api(void)
{
    return C_MMI_API;
}

char *c_mmi_get_wss_port(void)
{
    return C_MMI_PORT;
}

char *c_mmi_get_wss_header(void)
{
    return _mmi_info.header;
}

int32_t c_mmi_set_ip(char *ip)
{
    uint32_t size = strlen(ip);

    if (size >= C_MMI_IP_LEN) {
        UTIL_LOG_E("ip [%s] too long", ip);
        return UTIL_ERR_INVALID_PARAM;
    }

    memcpy(_mmi_info.ip, ip, strlen(ip) + 1);
    UTIL_LOG_D("set ip [%s]", _mmi_info.ip);

    return UTIL_SUCCESS;
}

int32_t c_mmi_set_postion(double longitude, double latitude)
{
    _mmi_info.longitude = longitude;
    _mmi_info.latitude = latitude;
    UTIL_LOG_D("long[%f] lati[%f]", _mmi_info.longitude, _mmi_info.latitude);

    return UTIL_SUCCESS;
}

int32_t c_mmi_set_city(char *city)
{
    uint32_t size = strlen(city);

    if (size >= C_MMI_CITY_LEN) {
        UTIL_LOG_E("city[%s] too long", city);
        return UTIL_ERR_INVALID_PARAM;
    }

    memcpy(_mmi_info.city, city, strlen(city) + 1);
    UTIL_LOG_D("city[%s]", _mmi_info.city);

    return UTIL_SUCCESS;
}

static int32_t _mmi_set_ringbuffer(uint32_t recorder_rb_size, uint32_t player_rb_size)
{
    mmi_config_t *mmi_config = c_mmi_get_config();
    uint8_t list_flag;

    list_flag = (mmi_config->user_config.upstream_mode == C_MMI_STREAM_MODE_PCM) ? 0 : 1;
    _mmi_info.recorder_rb = c_mmi_ringbuffer_init(recorder_rb_size, C_MMI_RINGBUFFER_OVERWRITE, list_flag);
    list_flag = (mmi_config->user_config.downstream_mode == C_MMI_STREAM_MODE_PCM) ? 0 : 1;
    _mmi_info.player_rb = c_mmi_ringbuffer_init(player_rb_size, C_MMI_RINGBUFFER_WAIT_FOR_WRITE, list_flag);

    if (_mmi_info.recorder_rb == NULL || _mmi_info.player_rb == NULL) {
        c_mmi_ringbuffer_deinit(_mmi_info.recorder_rb);
        c_mmi_ringbuffer_deinit(_mmi_info.player_rb);
        _mmi_info.recorder_rb = NULL;
        _mmi_info.player_rb = NULL;
        UTIL_LOG_E("create ringbuffer failed");
        return UTIL_ERR_NO_MEMORY;
    }
    UTIL_LOG_I("rb recorder[%p] player[%p]", _mmi_info.recorder_rb, _mmi_info.player_rb);

    return UTIL_SUCCESS;
}

int32_t c_mmi_init(char *workspace, char *app_id, char *api_key)
{
    mmi_config_t *mmi_config = c_mmi_get_config();
    int32_t err;

    // 重入处理
    if (_mmi_info.sdk_enable) {
        UTIL_LOG_E("sdk already init");
        return UTIL_ERR_ALREADY;
    }

    if (mmi_config->user_config.evt_cb == NULL) {
        UTIL_LOG_E("register callback first");
        return UTIL_ERR_NO_INIT;
    }

    mmi_config->user_config.evt_cb(C_MMI_EVENT_USER_CONFIG, NULL);

    if (c_mmi_config_check() == 0) {
        UTIL_LOG_E("check config failed");
        return UTIL_ERR_INVALID_PARAM;
    }

    err = _mmi_set_ringbuffer(mmi_config->user_config.recorder_rb_size, mmi_config->user_config.player_rb_size);
    if (err) {
        UTIL_LOG_E("init ringbuffer failed");
        c_mmi_deinit();
        return UTIL_ERR_NO_INIT;
    }
    if (mmi_config->user_config.work_mode == C_MMI_MODE_DUPLEX) {
        _mmi_info.speech_work = 1;
    }

    _mmi_info.header = util_malloc(strlen(api_key) + 26);
    if (_mmi_info.header == NULL) {
        UTIL_LOG_E("malloc failed");
        c_mmi_deinit();
        return UTIL_ERR_NO_MEMORY;
    }
    snprintf(_mmi_info.header, strlen(api_key) + 26, "Authorization: Bearer %s\r\n", api_key);
    UTIL_LOG_I("header [%s]", _mmi_info.header);

    memcpy(_mmi_info.ws_id, workspace, min(sizeof(_mmi_info.ws_id), strlen(workspace) + 1));
    memcpy(_mmi_info.app_id, app_id, min(sizeof(_mmi_info.app_id), strlen(app_id) + 1));
    UTIL_LOG_I("ws_id[%s] app_id[%s]", _mmi_info.ws_id, _mmi_info.app_id);

    _mmi_info.state = C_MMI_STATE_INIT;
    _mmi_info.cmd_flag |= C_MMI_MSG_START_FLAG;
    // 使能SDK
    _mmi_info.sdk_enable = 1;

    mmi_config->user_config.evt_cb(C_MMI_EVENT_DATA_INIT, NULL);

    return UTIL_SUCCESS;
}

int32_t c_mmi_deinit(void)
{
    _mmi_info.speech_work = 0;

    c_mmi_ringbuffer_deinit(_mmi_info.recorder_rb);
    c_mmi_ringbuffer_deinit(_mmi_info.player_rb);

    if (_mmi_info.header) {
        util_free(_mmi_info.header);
    }
    if (_mmi_info.req2rsp) {
        cJSON_Delete(_mmi_info.req2rsp);
    }
    if (_mmi_info.biz_params) {
        cJSON_Delete(_mmi_info.biz_params);
    }
    if (_mmi_info.images) {
        cJSON_Delete(_mmi_info.images);
    }

    memset(&_mmi_info, 0, sizeof(_mmi_info));
    // c_mm_cmd_deinit();
    // c_mm_vl_deinit();
    UTIL_LOG_I("done");

    return UTIL_SUCCESS;
}

int32_t c_mmi_data_set_prompt_param(c_mmi_prompt_pram_t *param_list, uint32_t list_size)
{
    uint32_t i;

    cJSON *root = cJSON_CreateObject();
    if (root == NULL) {
        UTIL_LOG_E("cJSON_CreateObject fail");
        return UTIL_ERR_UNEXPECT;
    }

    for (i = 0; i < list_size; i++) {
        cJSON_AddStringToObject(root, param_list[i].key, param_list[i].value);
    }

    char *out = cJSON_PrintUnformatted(root);
    UTIL_LOG_D("prompt_param: %s", out);
    cJSON_free(out);

    if (_mmi_info.prompt_param) {
        cJSON_Delete(_mmi_info.prompt_param);
    }
    _mmi_info.prompt_param = root;

    return UTIL_SUCCESS;
}

uint32_t c_mmi_put_recorder_data(uint8_t *data, uint32_t size)
{
    mmi_config_t *mmi_config = c_mmi_get_config();

    if (_mmi_info.speech_work == 0) {
        UTIL_LOG_D("speech no work");
        return 0;
    }

    if (mmi_config->user_config.upstream_mode != C_MMI_STREAM_MODE_PCM && _mmi_info.recorder_rb->list_flag == 0) {
        UTIL_LOG_E("record rb error");
        return 0;
    }

    if (_mmi_info.state != C_MMI_STATE_LISTENING && c_mmi_get_work_mode() != C_MMI_MODE_DUPLEX) {
        // UTIL_LOG_W("no listening [%d-%d], drop %d", _mmi_info.speech_work, _mmi_info.state, size);
        return 0;
    }

    size = c_mmi_ringbuffer_put(_mmi_info.recorder_rb, data, size, true);
    if (size == 0) {
        UTIL_LOG_W("put zero!!!");
    }
    return size;
}

uint32_t c_mmi_get_player_data(uint8_t *data, uint32_t size)
{
    mmi_config_t *mmi_config = c_mmi_get_config();

    if (_mmi_info.speech_work == 0) {
        // UTIL_LOG_D("speech no work");
        return 0;
    }

    if (mmi_config->user_config.downstream_mode != C_MMI_STREAM_MODE_PCM && _mmi_info.player_rb->list_flag == 0) {
        UTIL_LOG_E("player rb error");
        return 0;
    }

    if (_mmi_info.state != C_MMI_STATE_RESPONDING && _mmi_info.state != C_MMI_STATE_THINKING && _mmi_info.state != C_MMI_STATE_PLAYING) {
        static int64_t last_time = 0;
        int64_t cur_time = util_now_ms();
        if (cur_time - last_time > 3000) {
            last_time = cur_time;;
            UTIL_LOG_W("no playing [%d-%d]", _mmi_info.speech_work, _mmi_info.state);
        }
        return 0;
    }

    size = c_mmi_ringbuffer_get(_mmi_info.player_rb, data, size);
    
    UTIL_LOG_D("disable speech_work,takeover_mode[%d], state[%d], recv [%d] work_mode[%d]",
                 _mmi_info.takeover_mode, _mmi_info.state, size, mmi_config->user_config.work_mode);
    if (_mmi_info.takeover_mode == 0) {
        if (size == 0 && _mmi_info.state == C_MMI_STATE_PLAYING) {
            _mmi_info.state = C_MMI_STATE_IDLE;
            if (mmi_config->user_config.work_mode != C_MMI_MODE_DUPLEX) {
                UTIL_LOG_I("disable speech_work");
                _mmi_info.speech_work = 0;
            } else {
                // _mmi_info.cmd_flag |= C_MMI_MSG_REQ2SPK_FLAG;
                // UTIL_LOG_D("restart, flag[%x]", _mmi_info.cmd_flag);
            }
        }
    }

    return size;
}

uint8_t c_mmi_is_working(void)
{
    if (_mmi_info.state == C_MMI_STATE_NO_INIT) {
        return 0;
    }
    return 1;
}

int32_t c_mmi_data_deinit(void)
{
    return c_mmi_deinit();
}

int32_t c_mmi_sdk_init(void)
{
    int32_t err;

    UTIL_LOG_I("QWen SDK, ver [0x%08x][%s], sub [%s], time [%s]", QWEN_SDK_VERSION_VALUE, QWEN_SDK_VERSION, GIT_COMMIT_ID, TIMESTAMP);

    // 检查输出license状态
    if (c_license_is_enable()) {
        UTIL_LOG_W("license enable");
    } else {
        UTIL_LOG_W("license disable");
    }

    err = c_mmi_storage_init();
    if (err) {
        UTIL_LOG_E("load storage failed");
        return err;
    }

    return UTIL_SUCCESS;
}

int32_t c_mmi_agent_takeover(uint8_t onoff)
{
    _mmi_info.takeover_mode = onoff;
    UTIL_LOG_I("takeover_mode [%d]", _mmi_info.takeover_mode);
    return UTIL_SUCCESS;
}

int32_t c_mmi_speech_set(uint8_t enable)
{
    // c_visual_data_reset();
    _mmi_info.speech_work = enable;
    return UTIL_SUCCESS;
}

int32_t c_mmi_heartbeat_update(int64_t cur_time)
{
    _mmi_info.last_hb_recv_time = cur_time;
    return UTIL_SUCCESS;
}
