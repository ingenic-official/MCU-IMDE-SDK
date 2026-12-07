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

#include "c_audio_queue.h"
#include "c_decoder.h"
#include "c_decoder_mp3.h"
#include "c_decoder_pcm.h"
#include "c_decoder_opus.h"
#include "util_ringbuffer.h"
#include "hal_util_task.h"
#include "c_player.h"

// static uint8_t _log_level = UTIL_LOG_LV_DEFAULT;
extern uint8_t _log_level;

#define DECODER_RINGBUFFER_SIZE     (16 * 1024)
#define C_DECODER_BUFFER_SIZE       (8 * 1024)

typedef struct _decoder_info_t {
    uint8_t inited;
    uint8_t work;

    uint8_t task_running;
    util_task_t* task;

    uint8_t buffer_busy;
    c_decoder_buffer_t *source_buffer;
    c_decoder_buffer_t *decode_buffer;
    util_ringbuffer_t* out_rb;

    c_decoder_info_t *last_decoder;
} decoder_info_t;

static decoder_info_t _decoder_info = { 0 };

static int32_t _decoder_deinit(void)
{
    if (_decoder_info.out_rb) {
        util_ringbuffer_delete(_decoder_info.out_rb);
    }
    if (_decoder_info.source_buffer) {
        util_free(_decoder_info.source_buffer);
    }
    if (_decoder_info.decode_buffer) {
        util_free(_decoder_info.decode_buffer);
    }
    memset(&_decoder_info, 0, sizeof(_decoder_info));
    UTIL_LOG_D("dec_deinit");
    return UTIL_SUCCESS;
}

// 通过解码返回是否更新播放参数, 更新参数成功返回1，否则返回0
static int32_t _decoder_update_param(c_decoder_info_t *decoder, c_decoder_process_info_t *process_info)
{
    switch (decoder->type) {
        case C_DECODER_TYPE_MP3:
            UTIL_LOG_D("decoder [%p/%p]", decoder, decoder->handle);
            return c_decoder_update_param_mp3(decoder, process_info);
        case C_DECODER_TYPE_PCM:
            UTIL_LOG_D("pcm no change");
            return UTIL_SUCCESS;
        case C_DECODER_TYPE_OPUS:
            UTIL_LOG_D("opus no change");
            return UTIL_SUCCESS;
        default:
            UTIL_LOG_E("unsupport type %d", decoder->type);
            return UTIL_SUCCESS;
    }
}

static void _decoder_task_entry(void* params)
{
    (void)params;
    int32_t err;

    while (_decoder_info.task_running) {
        if (_decoder_info.work) {
            c_decoder_info_t *decoder;
            uint32_t data_size = 0;
            c_decoder_process_info_t process_info = {
                .data_func = c_audio_queue_fetch_data,
                .source_buffer = _decoder_info.source_buffer,
                .decode_buffer = _decoder_info.decode_buffer,
            };

            decoder = c_audio_queue_get_active_decoder();

            // 如果没有获取到解码器句柄，设置状态为完成并返回
            if (decoder == NULL) {
                // UTIL_LOG_W("DECODER_STATE_FINISH");
                util_msleep(5);
                continue;
            }
            if (decoder->update || decoder != _decoder_info.last_decoder) {
                if (decoder != _decoder_info.last_decoder) {
                    // 清空rb
                    util_ringbuffer_reset(_decoder_info.out_rb);
                    c_audio_queue_notify_reset(decoder->queue_id);
                }
                UTIL_LOG_I("decoder switch [%d/%d/%d]", decoder->format.sample_rate, decoder->format.bit_width, decoder->format.channels);
                err = _decoder_update_param(decoder, &process_info);
                if (err) {
                    // 需要获取更多数据更新参数
                    // UTIL_LOG_I("switch next time");
                    continue;
                } else {
                    // 每次切换decoder的时候必须更新player
                    decoder->update = 0;
                    err = hal_player_update(decoder);
                    UTIL_LOG_I("player update [%d]", err);
                }
                _decoder_info.last_decoder = decoder;
            }

            // 解码
            // UTIL_LOG_D("decoder->type [%d]", decoder->type);
            switch (decoder->type) {
                case C_DECODER_TYPE_MP3:
                    UTIL_LOG_D("decoder [%p/%p]", decoder, decoder->handle);
                    data_size = c_decoder_process_mp3(decoder, &process_info);
                    break;
                case C_DECODER_TYPE_PCM:
                    data_size = c_decoder_process_pcm(decoder, &process_info);
                    break;
                case C_DECODER_TYPE_OPUS:
                    data_size = c_decoder_process_opus(decoder, &process_info);
                    break;
                default:
                    data_size = 0;
                    UTIL_LOG_E("unsupport type %d", decoder->type);
                    break;
            }

            if (data_size == 0) {
                util_msleep(5);
            }

            // 解码状态播放器默认打开，如果需要暂停播放，需要通过控制解码器进入停止态
            if (c_player_is_work() == 0 && data_size) {
                c_player_start();
            }
        } else {
            util_msleep(20);
            // UTIL_LOG_D("disable player");
            c_player_stop();
        }
    }
    
    // 清理资源
    util_task_t* task = _decoder_info.task;
    _decoder_info.task = NULL;
    _decoder_deinit();
    memset(&_decoder_info, 0, sizeof(decoder_info_t));
    util_task_delete(task);
}

static uint8_t _decoder_init_check(void)
{
    if (_decoder_info.inited) return 1;

    // 创建ringbuffer
    if (_decoder_info.out_rb == NULL) {
        _decoder_info.out_rb = util_ringbuffer_create(DECODER_RINGBUFFER_SIZE);
        if (_decoder_info.out_rb == NULL) {
            UTIL_LOG_E("create ringbuffer failed");
            return 0;
        }
    }
    UTIL_LOG_I("out_rb [%p/%d]", _decoder_info.out_rb, DECODER_RINGBUFFER_SIZE);

    // 分配原始数据缓冲区
    if (_decoder_info.source_buffer == NULL) {
        _decoder_info.source_buffer = util_malloc(sizeof(c_decoder_buffer_t) + C_DECODER_BUFFER_SIZE);
        if (_decoder_info.source_buffer == NULL) {
            UTIL_LOG_E("malloc source_buffer failed");
            _decoder_deinit();
            return 0;
        }
        _decoder_info.source_buffer->buffer_size = C_DECODER_BUFFER_SIZE;
        _decoder_info.source_buffer->offset = 0;
        _decoder_info.source_buffer->data_size = 0;
    }

    // 分配解码后数据缓冲区
    if (_decoder_info.decode_buffer == NULL) {
        _decoder_info.decode_buffer = util_malloc(sizeof(c_decoder_buffer_t) + C_DECODER_BUFFER_SIZE);
        if (_decoder_info.decode_buffer == NULL) {
            UTIL_LOG_E("malloc decode_buffer failed");
            _decoder_deinit();
            return 0;
        }
        _decoder_info.decode_buffer->buffer_size = C_DECODER_BUFFER_SIZE;
        _decoder_info.decode_buffer->offset = 0;
        _decoder_info.decode_buffer->data_size = 0;
    }

    // 创建解码任务
    _decoder_info.task_running = 1;
    _decoder_info.task = util_task_create("c_decoder", C_UTIL_TASK_PRIO_BASE + 1, 20 * 1024, _decoder_task_entry, NULL);
    if (_decoder_info.task == NULL) {
        UTIL_LOG_E("create task failed");
        _decoder_deinit();
        return 0;
    }
    
    UTIL_LOG_D("decoder init ok");
    _decoder_info.inited = 1;
    return 1;
}

int32_t c_decoder_deinit(void)
{
    _decoder_info.task_running = 0;
    UTIL_LOG_D("decoder deinit ok");
    return UTIL_SUCCESS;
}

int32_t c_decoder_start(void)
{
    UTIL_LOG_D("starting decoder");
    
    if (_decoder_init_check() == 0) {
        UTIL_LOG_E("decoder init failed");
        return UTIL_ERR_NO_INIT;
    }
    
    _decoder_info.work = 1;
    return UTIL_SUCCESS;
}

int32_t c_decoder_stop(void)
{
    UTIL_LOG_D("stopping decoder");
    _decoder_info.work = 0;
    return UTIL_SUCCESS;
}

uint32_t c_decoder_get_data(uint8_t* buffer, uint32_t size)
{
    // 参数检查
    if (_decoder_init_check() == 0 || buffer == NULL || size == 0 || !_decoder_info.work) {
        return 0;
    }
    
    // UTIL_LOG_D("get [%d]", size);
    return util_ringbuffer_get(_decoder_info.out_rb, buffer, size);
}

void* c_decoder_register(uint32_t queue_id, uint8_t type, c_decoder_format_t *format)
{
    if (_decoder_init_check() == 0) {
        UTIL_LOG_E("decoder init failed");
        return NULL;
    }

    if (type == C_DECODER_TYPE_NONE || type >= C_DECODER_TYPE_MAX) {
        UTIL_LOG_E("invalid param, type:[%d]", type);
        return NULL;
    }
    
    // 分配解码器信息内存
    c_decoder_info_t* decoder = util_malloc(sizeof(c_decoder_info_t));
    if (decoder == NULL) {
        UTIL_LOG_E("malloc failed for decoder handle");
        return NULL;
    }

    // 复制format信息
    decoder->queue_id = queue_id;
    decoder->type = type;
    memcpy(&(decoder->format), format, sizeof(c_decoder_format_t));

    // 注册解码器句柄
    switch (decoder->type) {
        case C_DECODER_TYPE_PCM:
            decoder->handle = c_decoder_init_pcm();
            break;
        case C_DECODER_TYPE_MP3:
            decoder->handle = c_decoder_init_mp3();
            break;
        case C_DECODER_TYPE_OPUS:
            decoder->handle = c_decoder_init_opus();
            break;
        default:
            UTIL_LOG_E("invalid decoder type");
            util_free(decoder);
            return NULL;
    }

    if (decoder->handle == NULL) {
        UTIL_LOG_E("register decoder failed");
        util_free(decoder);
        return NULL;
    }

    return (void*)decoder;
}

int32_t c_decoder_unregister(c_decoder_info_t* decoder)
{
    if (_decoder_info.inited == 0) {
        UTIL_LOG_E("decoder not init");
        return UTIL_ERR_FAIL;
    }
    
    if (decoder == NULL) {
        return UTIL_SUCCESS;
    }
    
    // TODO
    switch (decoder->type) {
        case C_DECODER_TYPE_PCM:
            UTIL_LOG_I("do nothing for pcm");
            break;
        case C_DECODER_TYPE_MP3:
            c_decoder_deinit_mp3(decoder);
            break;
        case C_DECODER_TYPE_OPUS:
            // c_decoder_deinit_opus(decoder);
            break;
        default:
            UTIL_LOG_E("invalid decoder type");
            break;
    }
    util_free(decoder);

    UTIL_LOG_D("done");
    return UTIL_SUCCESS;
}

uint8_t c_decoder_writeable(uint32_t size)
{
    return util_ringbuffer_writeable(_decoder_info.out_rb, size);
}

uint32_t c_decoder_put_data(uint8_t *data, uint32_t data_size)
{
    return util_ringbuffer_put(_decoder_info.out_rb, data, data_size);
}

int32_t c_decoder_buffer_lock(void)
{
    _decoder_info.buffer_busy = 1;
    return UTIL_SUCCESS;
}

int32_t c_decoder_buffer_unlock(void)
{
    _decoder_info.buffer_busy = 0;
    return UTIL_SUCCESS;
}

uint8_t c_decoder_is_buffer_busy(void)
{
    return _decoder_info.buffer_busy;
}
