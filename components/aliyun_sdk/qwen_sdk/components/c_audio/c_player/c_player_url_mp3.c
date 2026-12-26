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

// 基于http的mp3播放器

#include "c_player_url_mp3.h"

#include "c_https_task.h"
#include "c_sdk.h"

#include "c_audio_queue.h"
#include "c_decoder.h"
#include "c_player.h"

#include "util_ringbuffer.h"
#include "c_ca_data.h"
#include "c_api_mbedtls.h"
#include "hal_util_fs.h"
#include "hal_util_mutex.h"

static uint8_t _log_level = UTIL_LOG_LV_DEFAULT;

// 网易云音乐播放URL
#define C_PLAYER_URL_MP3_URL_MAX_LEN   (1024)
#define C_PLAYER_URL_MP3_BUFFER_SIZE   (20 * 1024)
#define C_PLAYER_URL_MP3_TASK_NAME     "c_player_url_mp3"
#define C_PLAYER_URL_MP3_DATA_FILE     "./c_player_url_mp3_data.mp3"
#define C_PLAYER_URL_STR_LEN           (256)

#define WY_RSP_TIMEOUT_MS     (3000)

#define WY_DUMP_ENABLE     0

enum {
    DATA_RECV_IDLE = 0,
    DATA_RECV_LOADING,
    DATA_RECV_FINISHED,
};

// http播放任务信息
typedef struct _c_player_url_mp3_info_t {
    uint32_t audio_queue_id;                         // 音频队列ID

    https_task_info_t *http_task;                   // HTTP任务信息
    char host_str[C_PLAYER_URL_STR_LEN];
    https_req_t* http_req;                          // HTTP请求信息
    uint8_t http_closed;

    uint8_t data_state;                             // 数据接收状态
    uint32_t total_size;                            // 应接收总数据量
    uint32_t recv_size;                             // 已接收数据量
    uint8_t header_parsed;                          // 是否已解析HTTP响应头

    util_ringbuffer_t *rb;                          // 数据缓冲区
    int32_t player_state;                           // 播放状态

    c_decoder_format_t out_param;                 // 解码后音频数据信息
} c_player_url_mp3_info_t;

static c_player_url_mp3_info_t _player_info = { 0 };

#if WY_DUMP_ENABLE
    static void* file_handle = NULL;                              // 文件句柄，用于数据写入测试
#endif

// 数据获取接口，当buffer没数据时调用网络数据获取接口获取数据；buffer有数据时直接返回数据
static uint32_t _player_get_data(uint8_t *buffer, uint32_t size)
{
    uint32_t read_size;

    if (buffer == NULL || size <= 0) {
        UTIL_LOG_E("Invalid parameter");
        return 0;
    }
    
    // 如果当前没有在播放状态，返回0
    if (_player_info.player_state != C_PLAYER_URL_MP3_STATE_PLAYING) {
        return 0;
    }
    
    // 从缓冲区读取数据
    read_size = util_ringbuffer_get(_player_info.rb, buffer, size);

    // 当数据接收完毕并且缓冲区为0时，停止播放。自锁
    if (_player_info.data_state == DATA_RECV_FINISHED && read_size == 0) {
        c_player_url_mp3_stop();
        _player_info.player_state = C_PLAYER_URL_MP3_STATE_FINISH;
    }
    UTIL_LOG_D("remain %d", _player_info.rb->size - _player_info.rb->remain_size);

    return read_size;
}

static int32_t _player_finish(void)
{
    if (_player_info.player_state == C_PLAYER_URL_MP3_STATE_STOPPED || _player_info.player_state == C_PLAYER_URL_MP3_STATE_FINISH) {
        UTIL_LOG_I("already, %d", _player_info.player_state);
        return UTIL_SUCCESS;
    }

    // 停止HTTPS请求
    if (_player_info.http_task) {
        // c_https_reset(_player_info.http_task);
        _player_info.http_closed = 1;
        UTIL_LOG_D("https task close");
        while (_player_info.data_state != DATA_RECV_FINISHED) {
            util_msleep(20);
        }
        _player_info.http_closed = 0;
    }
    
    // 清空缓冲区
    if (_player_info.rb) {
        util_ringbuffer_reset(_player_info.rb);
    }

#if WY_DUMP_ENABLE    
    // 关闭文件句柄（如果打开）
    if (file_handle) {
        fclose(file_handle);
        file_handle = NULL;
    }
#endif

    // 重置状态
    // _player_info.data_state = DATA_RECV_IDLE;
    // _player_info.total_data_received = 0;
    _player_info.header_parsed = 0;
    _player_info.player_state = C_PLAYER_URL_MP3_STATE_FINISH;

    UTIL_LOG_I("Done");
    return UTIL_SUCCESS;
}

// 注销函数，释放所有申请的内存资源
int32_t _player_url_mp3_deinit(void)
{    
    if (_player_info.player_state == C_PLAYER_URL_MP3_STATE_NO_INIT) {
        UTIL_LOG_W("deinit already");
        return UTIL_SUCCESS;
    }

    // 停止当前播放任务
    // c_player_url_mp3_stop();
    
    // 销毁HTTP任务
    if (_player_info.http_task) {
        c_https_task_destroy(_player_info.http_task);
    }
    if (_player_info.http_req) {
        util_free(_player_info.http_req);
    }

    // 销毁音频队列
    if (_player_info.audio_queue_id != C_AUDIO_QUEUE_ID_INVALID) {
        c_audio_queue_unregister(_player_info.audio_queue_id);
    }

    // 删除数据缓冲区
    if (_player_info.rb) {
        util_ringbuffer_delete(_player_info.rb);
    }
    
    // 重置所有状态和数据
    memset(&_player_info, 0, sizeof(_player_info));
    UTIL_LOG_I("player deinit success");

    return UTIL_SUCCESS;
}

// 网易云音乐播放线程初始化，将播放任务注册进播放队列
static int32_t _player_url_mp3_init(void)
{
    if (_player_info.player_state != C_PLAYER_URL_MP3_STATE_NO_INIT) {
        UTIL_LOG_I("already inited, %d", _player_info.player_state);
        return UTIL_SUCCESS;
    }
    
    // 创建数据缓冲区
    _player_info.rb = util_ringbuffer_create(C_PLAYER_URL_MP3_BUFFER_SIZE);
    if (_player_info.rb == NULL) {
        UTIL_LOG_E("Failed to create data buffer");
        _player_url_mp3_deinit();
        return UTIL_ERR_INIT_FAIL;
    }
    
    // 清空历史数据
    if (_player_info.http_req) {
        util_free(_player_info.http_req);
        _player_info.http_req = NULL;
    }
    // 创建HTTPS任务
    _player_info.http_closed = 0;
    _player_info.http_task = c_https_task_create(C_PLAYER_URL_MP3_TASK_NAME);
    if (_player_info.http_task == NULL) {
        UTIL_LOG_E("Failed to create https task");
        _player_url_mp3_deinit();
        return UTIL_ERR_INIT_FAIL;
    }

    // 初始化解码后音频数据信息
    // _player_info.out_param.sample_rate = 44100;
    // _player_info.out_param.channels = 2;
    // _player_info.out_param.bit_width = 16;

    c_decoder_format_t format = {
        .sample_rate = 44100,
        .bit_width = 16,
        .channels = 2,
    };
    c_audio_queue_func_t func = {
        .get_data = _player_get_data,
        .is_finish = NULL,
    };
    // 注册音频队列任务
    _player_info.audio_queue_id = c_audio_queue_register(
                                        C_AUDIO_QUEUE_PRIO_HIGH,                // 优先级
                                        C_DECODER_TYPE_MP3,                   // MP3解码器类型
                                        &format,
                                        &func
                                    );
    if (_player_info.audio_queue_id == C_AUDIO_QUEUE_ID_INVALID) {
        UTIL_LOG_E("Failed to register audio queue");
        _player_url_mp3_deinit();
        return UTIL_ERR_INIT_FAIL;
    }
 
    _player_info.data_state = DATA_RECV_IDLE;
    _player_info.total_size = 0;
    _player_info.recv_size = 0;
    _player_info.header_parsed = 0;
    _player_info.player_state = C_PLAYER_URL_MP3_STATE_IDLE;
    
    UTIL_LOG_I("player init success");
    return UTIL_SUCCESS;
}

// HTTPS响应处理回调函数
static uint8_t _http_response_handle(void *req, uint8_t *rsp, uint32_t rsp_len)
{
    (void)req;
    uint32_t data_start = 0;
    uint32_t data_size;

    if (_player_info.player_state == C_PLAYER_URL_MP3_STATE_NO_INIT) {
        UTIL_LOG_E("player not init");
        return 0;
    }

    if (_player_info.http_closed) {
        UTIL_LOG_E("http is closed");
        goto exit;
    }

    if (rsp_len == 0 || rsp == NULL) {
        UTIL_LOG_E("para is err, %d %p", rsp_len, rsp);
        goto exit;
    }

    if (_player_info.rb == NULL) {
        UTIL_LOG_E("rb is null");
        goto exit;
    }

    if (_player_info.header_parsed == 0) {
        char *header_end = strstr((char *)rsp, "\r\n\r\n");
        if (header_end) {
            // 查找Content-Length字段
            char *content_length_str = strstr((char *)rsp, "Content-Length:");
            if (content_length_str) {
                // 解析Content-Length值
                content_length_str += strlen("Content-Length:");
                // 跳过空格
                while (*content_length_str == ' ') content_length_str++;
                // 提取数字
                _player_info.total_size = atoi(content_length_str);
                UTIL_LOG_I("Content-Length: %d bytes", _player_info.total_size);
            } else {
                UTIL_LOG_W("Content-Length header not found");
                goto exit;
            }

            // 查找Content-Type字段确认是MP3数据
            // char *content_type_str = strstr((char *)rsp, "Content-Type:");
            // if (content_type_str) {
            //     content_type_str += strlen("Content-Type:");
            //     // 跳过空格
            //     while (*content_type_str == ' ') content_type_str++;
            //     // 检查是否为MP3类型
            //     if (strstr(content_type_str, "audio/mpeg") || 
            //         strstr(content_type_str, "audio/mp3")) {
            //         UTIL_LOG_I("Content-Type confirmed as MP3");
            //     } else {
            //         UTIL_LOG_W("Content-Type is not MP3: %s", rsp);
            //         // goto exit;
            //     }
            // }
            _player_info.header_parsed = 1;
            data_start = header_end - (char *)rsp + 4;
            _player_info.data_state = DATA_RECV_LOADING;
        } else {
            UTIL_LOG_E("no header_end [%s]", (char *)rsp);
            goto exit;
        }
    }

    if (_player_info.header_parsed) {
        if (_player_info.total_size == 0) {
            UTIL_LOG_E("mp3 total_size err");
            goto exit;
        }

        data_size = rsp_len - data_start;
        _player_info.recv_size += data_size;
        // UTIL_LOG_I("data_size [%d] data_start [%d] rsp_len [%d]", data_size, data_start, rsp_len);
    } else {
        // 继续接收数据
        return 1;
    }

#if WY_DUMP_ENABLE        
    // 将MP3数据写入文件（如果启用数据转储）
    if (!file_handle) {
        file_handle = fopen(C_PLAYER_URL_MP3_DATA_FILE, "wb");
        if (file_handle == NULL) {
            UTIL_LOG_E("open file %s error!\n", C_PLAYER_URL_MP3_DATA_FILE);
        }
    }
    
    if (file_handle) {
        fwrite(rsp + data_start, 1, data_size, file_handle);
    }
#endif

    // 将MP3数据放入缓冲区
    int64_t _pre_time = util_now_ms();
    // 等待缓冲区有足够空间
    while (util_ringbuffer_writeable(_player_info.rb, data_size) == 0 && util_now_ms() - _pre_time < WY_RSP_TIMEOUT_MS) {
        util_msleep(10);
        if ( _player_info.http_closed == 1) {
            goto exit;
        }
    }
    util_ringbuffer_put(_player_info.rb, rsp + data_start, data_size);
    // UTIL_LOG_D("Received %d bytes of MP3 data, buffer usage: %d/%d", 
    //           data_size, 
    //           C_PLAYER_URL_MP3_BUFFER_SIZE - _player_info.rb->remain_size,
    //           C_PLAYER_URL_MP3_BUFFER_SIZE);
        
    // 如果已知总大小，计算下载进度
    if (_player_info.total_size) {
        UTIL_LOG_I("Download progress: %d%% (%d/%d bytes)", _player_info.recv_size * 100 / _player_info.total_size,
                    _player_info.recv_size, _player_info.total_size);
    }
    if (_player_info.total_size == _player_info.recv_size) {
        goto exit;
    } else {
        // 继续接收数据
        return 1;
    }
    
exit:
    // 如果接收到的数据长度为0，表示数据接收完成
    if (_player_info.total_size == _player_info.recv_size) {
        UTIL_LOG_I("Receiving finished, %d bytes", _player_info.total_size);
    }

#if WY_DUMP_ENABLE        
    // 关闭文件（如果启用数据转储）
    if (file_handle) {
        fclose(file_handle);
        file_handle = NULL;
        UTIL_LOG_I("Data written to file: %s", C_PLAYER_URL_MP3_DATA_FILE);
    }
#endif

    _player_info.data_state = DATA_RECV_FINISHED;

    if (_player_info.http_req) {
        util_free(_player_info.http_req);
        _player_info.http_req = NULL;
    }

    return 0; // 停止接收数据
}

/**
 * @brief 加载指定URL的网易云音乐数据
 *
 * 用于启动从指定URL加载音乐数据的过程，但不立即开始播放。
 * 数据加载完成后，可以调用 c_player_url_mp3_start_playback 开始播放。
 *
 * @param url 音乐文件的URL
 * @return int32_t 返回操作结果，0表示成功，非0表示失败
 */
int32_t c_player_url_mp3_load(const char *url)
{
    if (_player_url_mp3_init() != UTIL_SUCCESS) {
        UTIL_LOG_E("Failed to init wy music");
        return UTIL_ERR_INIT_FAIL;
    }

    if (url == NULL || strlen(url) == 0) {
        UTIL_LOG_E("Invalid URL");
        return UTIL_ERR_INVALID_PARAM;
    }
    
    // 如果当前正在播放或加载，立即停止当前任务
    if (_player_info.player_state != C_PLAYER_URL_MP3_STATE_IDLE && 
        _player_info.player_state != C_PLAYER_URL_MP3_STATE_STOPPED &&
        _player_info.data_state != DATA_RECV_IDLE) {
        UTIL_LOG_I("Stopping current playback for new request");
        c_player_url_mp3_stop();
    }
    
    // 重置统计数据
    _player_info.total_size = 0;
    _player_info.recv_size = 0;
    _player_info.data_state = DATA_RECV_IDLE;

    // 解析URL获取主机、端口等信息
    int32_t protocol_head_size = 0;
    char* port;

    if (strncmp(url, "https://", 8) == 0) {
        protocol_head_size = 8;
        port = DEFAULT_SSL_PORT;
    } else if(strncmp(url, "http://", 7) == 0){
        protocol_head_size = 7;
        port = DEFAULT_HTTP_PORT;
    } else {
        UTIL_LOG_E("Invalid HTTPS URL format");
        return UTIL_ERR_FAIL;
    }

    // 简单解析URL (实际应用中可能需要更复杂的解析)
    char *first_slash = strchr(url + protocol_head_size, '/');
    char *second_slash = strchr(first_slash, '/');
    uint16_t host_len = second_slash - (url + protocol_head_size);
    char api_str[C_PLAYER_URL_STR_LEN];

    if (first_slash == NULL) {
        UTIL_LOG_E("Invalid HTTPS URL format");
        return UTIL_ERR_INVALID_PARAM;
    }

    memcpy(_player_info.host_str, url + protocol_head_size, min(host_len, C_PLAYER_URL_STR_LEN - 1));
    _player_info.host_str[host_len] = '\0';
    if (second_slash) {
        memcpy(api_str, second_slash, min(strlen(second_slash) + 1, C_PLAYER_URL_STR_LEN));
    } else {
        memcpy(api_str, "/", 2);
    }
    UTIL_LOG_D("HTTPS HOST: %s, API: %s", _player_info.host_str, api_str);
    
    // 构造HTTPS请求
    size_t req_size = sizeof(https_req_t) + 2048; // 增加请求缓冲区大小
    if (_player_info.http_req == NULL) {
        _player_info.http_req = util_malloc(req_size);
    }
    memset(_player_info.http_req, 0, req_size);
    _player_info.http_req->async_cb = _http_response_handle;
    _player_info.http_req->host = _player_info.host_str;
    _player_info.http_req->port = port;
    // _player_info.http_req->ca_data = (char*)g_ca_digi_cert_ca; // HTTPS需要CA证书
    _player_info.http_req->ca_data = NULL;
    _player_info.http_req->user_data = NULL;
    
    c_https_gen_req(_player_info.http_req->request, "GET", api_str, _player_info.host_str, NULL, NULL);
    
    // 发送HTTPS请求
    int32_t err = c_https_request(_player_info.http_task, _player_info.http_req);
    if (err) {
        UTIL_LOG_W("Failed to send HTTPS request, err: %d", err);
        util_free(_player_info.http_req);
        _player_info.http_req = NULL;
    }

    // 更新状态为LOADING
    _player_info.data_state = DATA_RECV_LOADING;
    
    UTIL_LOG_I("Started loading music from %s, state changed to LOADING", url);
    
    return UTIL_SUCCESS;
}

/**
 * @brief 开始播放已加载的URL
 *
 * 用于开始播放已经通过 c_player_url_mp3_load 加载的数据。
 * 必须在数据加载完成后调用此函数。
 *
 * @return int32_t 返回操作结果，0表示成功，非0表示失败
 */
int32_t c_player_url_mp3_start(void)
{
    int32_t err;

    // 检查当前状态是否允许开始播放
    if (_player_info.data_state == DATA_RECV_IDLE) {
        UTIL_LOG_E("state err, %d", _player_info.data_state);
        return UTIL_ERR_FAIL;
    }

    // 设置音频队列状态为活跃
    if (_player_info.audio_queue_id != C_AUDIO_QUEUE_ID_INVALID) {
        err = c_audio_queue_start(_player_info.audio_queue_id, NULL);
        if (err) {
            UTIL_LOG_E("Failed to start audio queue, %d", err);
            return err;
        }
    }
    
    c_decoder_start();
    c_player_start();

    // 更新状态为PLAYING
    _player_info.player_state = C_PLAYER_URL_MP3_STATE_PLAYING;
    UTIL_LOG_I("started");
    
    return UTIL_SUCCESS;
}

// 停止播放
int32_t c_player_url_mp3_stop(void)
{
    if (_player_info.player_state == C_PLAYER_URL_MP3_STATE_STOPPED) {
        UTIL_LOG_I("already stopped");
        return UTIL_SUCCESS;
    }
    
    _player_finish();
    // 重置音频队列状态
    if (_player_info.audio_queue_id != C_AUDIO_QUEUE_ID_INVALID) {
        c_audio_queue_stop(_player_info.audio_queue_id);
    }
    _player_info.player_state = C_PLAYER_URL_MP3_STATE_STOPPED;

    UTIL_LOG_I("stopped");
    
    return UTIL_SUCCESS;
}

/**
 * @brief 暂停当前网易云音乐播放
 *
 * 用于暂停当前正在播放的音乐任务，保留播放状态以便后续恢复。
 * 如果当前未播放或已经处于暂停状态，返回错误码。
 *
 * @return int32_t 返回操作结果，0表示成功，非0表示失败
 */
int32_t c_player_url_mp3_pause(void)
{
    // 检查当前状态是否允许暂停
    if (_player_info.player_state != C_PLAYER_URL_MP3_STATE_PLAYING) {
        UTIL_LOG_E("Invalid state, %d", _player_info.player_state);
        return UTIL_ERR_FAIL;
    }

    // 已经处于暂停状态，避免重复调用
    if (_player_info.player_state == C_PLAYER_URL_MP3_STATE_PAUSED) {
        UTIL_LOG_W("Already paused");
        return UTIL_ERR_ALREADY;
    }

    // 调用音频队列暂停接口
    // if (_player_info.audio_queue_id >= 0) {
    //     int32_t err = c_audio_queue_pause(_player_info.audio_queue_id);
    //     if (err) {
    //         UTIL_LOG_E("Failed to pause, %d", err);
    //         return err;
    //     }
    // }

    // 更新状态为暂停
    _player_info.player_state = C_PLAYER_URL_MP3_STATE_PAUSED;
    
    UTIL_LOG_I("paused");

    return UTIL_SUCCESS;
}

// 检查数据是否接收完成
uint8_t c_player_url_mp3_recv_finished(void)
{
    return (_player_info.data_state == DATA_RECV_FINISHED);
}

// 获取接收数据统计信息
uint32_t c_player_url_mp3_get_recv_size(void)
{
    return _player_info.recv_size;
}