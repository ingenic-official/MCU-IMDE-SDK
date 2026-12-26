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

#include "stdlib.h"

#include "hal_util_task.h"
#include "c_audio_queue.h"
#include "c_decoder.h"
#include "c_player.h"

// static uint8_t _log_level = UTIL_LOG_LV_DEFAULT;
extern uint8_t _log_level;

// 最大资源数量（根据嵌入式设备内存调整）
#define MAX_RESOURCES 16
#define AUDIO_QUEUE_TIMEOUT_MS  (5 * 1000)

// 音频资源状态
enum {
    AUDIO_QUEUE_STATE_INACTIVE = 0,     // 未使用
    AUDIO_QUEUE_STATE_IDLE,             // 空闲状态
    AUDIO_QUEUE_STATE_ACTIVE,           // 活跃状态
    AUDIO_QUEUE_STATE_STOP,             // 待停止状态
};

// 音频资源节点
typedef struct _audio_res_info_t {
    uint32_t id;                        // 资源唯一ID，按注册顺序递增
    void* decoder;                      // 解码器handle
    uint32_t priority;                  // 优先级（0最低，2**31最高）
    uint8_t type;                       // 资源类型
    c_audio_queue_func_t func;
    c_audio_stop_func stop_func;
    uint8_t state;                      // 音频资源状态
    uint8_t last_state;

    int64_t last_time;                  // 上次decoder活跃时间

    uint32_t source_size;
    uint32_t decode_in_size;
    uint32_t decode_out_size;
    uint32_t play_size;
} audio_res_info_t;

// 优先级队列
typedef struct {
    uint32_t next_id;                   // 下一个可用的资源ID

    uint8_t state;                      // 队列状态
    uint8_t task_work;
    uint8_t task_quit;

    util_task_t *task;
    util_list_t *list;                  // 资源链表
    util_mutex_t *mutex;

    audio_res_info_t* last_res;         // 上次使用的资源
} priority_queue_t;

static priority_queue_t _queue_info = { 0 };

static audio_res_info_t* _res_get(uint32_t id)
{
    util_list_node_t *node;
    audio_res_info_t *res;

    if (_queue_info.state == QUEUE_UNINITIALIZED) {
        UTIL_LOG_E("no inited");
        return NULL;
    }

    if (id == C_AUDIO_QUEUE_ID_INVALID) {
        UTIL_LOG_E("id err, %d", id);
        return NULL;
    }

    util_list_foreach(_queue_info.list, node) {
        res = node->data;
        if (res && res->id == id) {
            return res;
        }
    }

    return NULL;
}

int32_t c_audio_queue_start(int32_t id, c_audio_stop_func stop_func)
{
    audio_res_info_t* res;
    
    res = _res_get(id);
    if (res == NULL) {
        UTIL_LOG_E("res is null");
        return UTIL_ERR_NOT_FOUND;
    }
    c_audio_queue_notify_reset(id);
    res->state = AUDIO_QUEUE_STATE_ACTIVE;
    res->stop_func = stop_func;

    // 激活queue task
    _queue_info.task_work = 1;
    UTIL_LOG_D("done [%d]", id);

    return UTIL_SUCCESS;
}

int32_t c_audio_queue_stop(int32_t id)
{
    audio_res_info_t* res;

    res = _res_get(id);
    if (res == NULL) {
        UTIL_LOG_E("res is null");
        return UTIL_ERR_NOT_FOUND;
    }
    res->state = AUDIO_QUEUE_STATE_STOP;
    
    //res->last_time = 0;  //add by dsf
    UTIL_LOG_D("done [%d]", id);

    return UTIL_SUCCESS;
}

static int32_t _res_action_start(audio_res_info_t *res)
{
    // 激活解码器
    c_decoder_start();

    res->last_state = AUDIO_QUEUE_STATE_ACTIVE;
    _queue_info.task_work = 1;

    return UTIL_SUCCESS;
}

int32_t _res_action_stop(audio_res_info_t *res)
{
    UTIL_LOG_D("res [%d]", res->id);
    if (res->stop_func) {
        res->stop_func();
    }

    res->state = AUDIO_QUEUE_STATE_IDLE;
    res->last_state = AUDIO_QUEUE_STATE_IDLE;
    UTIL_LOG_D("[%d] change to [%d]", res->id, res->state);

    return UTIL_SUCCESS;
}

// audio queue task 仅处理音频资源的状态流转，不处理音频数据
static void _audio_queue_task_entry(void *param)
{
    (void) param;
    util_list_node_t *node;
    audio_res_info_t* res;
    audio_res_info_t* res_del = NULL;
    uint8_t all_idle;
    uint8_t task_free;

    while (_queue_info.task_quit == 0) {
        if (_queue_info.task_work == 0) {
            util_msleep(10);
            continue;
        }

delete:
        if (res_del) {
            util_free(res_del);
            util_list_remove(_queue_info.list, res_del);
            res_del = NULL;
        }

        all_idle = 1;
        task_free = 1;
        util_mutex_lock(_queue_info.mutex, MUTEX_WAIT_FOREVER);
        util_list_foreach(_queue_info.list, node) {
            res = node->data;
            if (res == NULL) {
                UTIL_LOG_E("res is null");
                continue;
            }

            if (res->state != AUDIO_QUEUE_STATE_IDLE) {
                // UTIL_LOG_D("[%d] state %d", res->id, res->state);
                all_idle = 0;
            }
            if (res->state == res->last_state) {
                continue;
            }

            UTIL_LOG_D("[%d] change [%d->%d]", res->id, res->last_state, res->state);
            switch(res->state) {
                case AUDIO_QUEUE_STATE_INACTIVE:
                    UTIL_LOG_E("res inactive");
                    // 删除无效资源，使用goto，删除后重新检查列表
                    res_del = res;
                    util_mutex_unlock(_queue_info.mutex);
                    goto delete;
                case AUDIO_QUEUE_STATE_IDLE: 
                    UTIL_LOG_I("do nothing");
                    break;
                case AUDIO_QUEUE_STATE_ACTIVE:
                    task_free = 0;
                    if (_queue_info.last_res != res) {
                        // 为确保安全，检查上一音频资源是否被释放
                        if (util_list_found(_queue_info.list, _queue_info.last_res)) {
                            // 检查状态防止多次停止，可能会重复调用res stop func导致业务逻辑错误
                            if (_queue_info.last_res->state == AUDIO_QUEUE_STATE_ACTIVE) {
                                // 停止当前播放
                                UTIL_LOG_I("_res_action_stop 000");
                                _res_action_stop(_queue_info.last_res);
                            }
                        }
                        _queue_info.last_res = res;
                    }
                    if (res->last_state != AUDIO_QUEUE_STATE_ACTIVE) {
                        // 开始播放
                        _res_action_start(res);
                    }
                    // 播放模式下仅执行到处于激活状态的第一个资源
                    goto exit;
                    break;
                case AUDIO_QUEUE_STATE_STOP:
                    task_free = 0;
                    // 停止播放
                    _res_action_stop(res);
                    //res->last_time = 0;  //add by dsf
                    break;
                default:
                    UTIL_LOG_E("state err %d", res->state);
                    break;
            }
        }
exit:
        util_mutex_unlock(_queue_info.mutex);

        if (all_idle) {
            UTIL_LOG_I("all idle, task stop");
            _queue_info.last_res = NULL;
            _queue_info.task_work = 0;
            // 关闭播放器
            c_player_stop();
            // 关闭解码器
            c_decoder_stop();
        }
        if (task_free) {
            util_msleep(10);
        }
    }
}

void *c_audio_queue_get_active_decoder(void)
{
    util_list_node_t *node;
    audio_res_info_t *res;

    util_list_foreach(_queue_info.list, node) {
        res = node->data;
        if (res && res->state == AUDIO_QUEUE_STATE_ACTIVE) {
            return res->decoder;
        }
    }

    return NULL;
}

audio_res_info_t *_res_get_active(void)
{
    util_list_node_t *node;
    audio_res_info_t *res;

    util_list_foreach(_queue_info.list, node) {
        res = node->data;
        if (res && res->state == AUDIO_QUEUE_STATE_ACTIVE) {
            return res;
        }
    }

    return NULL;
}

// 获取音频数据（轮询队列）
uint32_t c_audio_queue_fetch_data(uint8_t *buffer, uint32_t buffer_size)
{
    audio_res_info_t* res;
    uint32_t data_length;

    if (_queue_info.state == QUEUE_UNINITIALIZED) {
        UTIL_LOG_E("no inited");
        return UTIL_ERR_NO_INIT;
    }
    
    if (buffer == NULL || buffer_size == 0) {
        UTIL_LOG_E("invalid para, [%p/%d]", buffer, buffer_size);
        return UTIL_ERR_INVALID_PARAM;
    }

    // 获取执行链表中的第一个任务（最高优先级）
    res = _res_get_active();
    if (res == NULL) {
        // UTIL_LOG_W("no active resource");
        return 0;
    }
    // UTIL_LOG_D("active resource [%p]", res);

    data_length = res->func.get_data(buffer, buffer_size);
    _queue_info.last_res = res;

    return data_length;
}

int32_t _add_res_list(audio_res_info_t *new)
{
    util_list_node_t *node;
    util_list_node_t *prev = NULL;
    audio_res_info_t *res;

    if (_queue_info.list->node_count >= _queue_info.list->max_count) {
        UTIL_LOG_E("res list full, [%d/%d]", _queue_info.list->node_count, _queue_info.list->max_count);
        return UTIL_ERR_UNEXPECT;
    }

    util_list_foreach(_queue_info.list, node) {
        res = node->data;
        if (res->priority < new->priority) {
            // 在cur节点前插入
            util_list_node_t *new_node = util_list_malloc(sizeof(util_list_node_t));
            if (new_node == NULL) {
                return UTIL_ERR_NO_MEMORY;
            }
            new_node->data = new;
            // UTIL_LOG_D("new_node %p", new_node);

            new_node->next = node;
            if (prev) {
                prev->next = new_node;
            } else {
                _queue_info.list->head = new_node;
            }
            _queue_info.list->node_count++;
            return UTIL_SUCCESS;
        }
        
        prev = node;
    }

    // 在链表最后添加
    return util_list_add(_queue_info.list, new);
}

int32_t _audio_queue_init(void)
{
    if (_queue_info.state == QUEUE_UNINITIALIZED) {
        memset(&_queue_info, 0, sizeof(_queue_info));
        _queue_info.state = QUEUE_INITIALIZED;
        UTIL_LOG_I("reset done");
    }
    if (_queue_info.list == NULL) {
        _queue_info.list = util_list_init(LIST_MAX_COUNT);
        if (_queue_info.list == NULL) {
            UTIL_LOG_E("util_list_init failed");
            return UTIL_ERR_FAIL;
        }
    }
    if (_queue_info.mutex == NULL) {
        _queue_info.mutex = util_mutex_create();
        if (_queue_info.mutex == NULL) {
            UTIL_LOG_E("util_mutex_create failed");
            return UTIL_ERR_FAIL;
        }
    }
    if (_queue_info.task == NULL) {
        _queue_info.task_quit = 0;
        _queue_info.task_work = 0;
        _queue_info.task = util_task_create("audio_queue", C_UTIL_TASK_PRIO_BASE + 2, 3 * 1024, _audio_queue_task_entry, 0);
        if (_queue_info.task == NULL) {
            UTIL_LOG_E("util_task_create failed");
            return UTIL_ERR_FAIL;
        }
    }
    
    return UTIL_SUCCESS;
}

// 注册音频队列（自动初始化）
uint32_t c_audio_queue_register(int32_t priority, int32_t type, c_decoder_format_t *format, c_audio_queue_func_t *func)
{
    audio_res_info_t *new;
    int32_t err;

    if (format == NULL || func == NULL || func->get_data == NULL) {
        UTIL_LOG_E("invalid para, [%p/%p/%p]", format, func, func->get_data);
        return C_AUDIO_QUEUE_ID_INVALID;
    }

    err = _audio_queue_init();
    if (err) {
        return C_AUDIO_QUEUE_ID_INVALID;
    }

    new = util_malloc(sizeof(audio_res_info_t));
    if (new == NULL) {
        UTIL_LOG_E("malloc failed");
        return C_AUDIO_QUEUE_ID_INVALID;
    }

    memset(new, 0, sizeof(audio_res_info_t));
    new->id = ++_queue_info.next_id;
    new->decoder = c_decoder_register(new->id, type, format);
    if (new->decoder == NULL) {
        UTIL_LOG_E("c_decoder_register failed [%d]", type);
        util_free(new);
        return C_AUDIO_QUEUE_ID_INVALID;
    }

    new->priority = priority;
    new->type = type;
    new->func.get_data = func->get_data;
    new->func.is_finish = func->is_finish;
    new->stop_func = NULL;
    new->state = AUDIO_QUEUE_STATE_IDLE;
    new->last_state = AUDIO_QUEUE_STATE_IDLE;

    err = _add_res_list(new);
    if (err) {
        UTIL_LOG_E("add res failed [%d]", new->id);
        _queue_info.next_id--;
        util_free(new);
        return C_AUDIO_QUEUE_ID_INVALID;
    }

    UTIL_LOG_I("id [%d]", new->id);
    return new->id;
}

static int32_t _res_unregister(audio_res_info_t* res)
{
    // 先停止当前音频资源
    _res_action_stop(res);
    // 注销解码器
    if (res->decoder) c_decoder_unregister(res->decoder);

    // 释放资源
    util_free(res);
    return util_list_remove(_queue_info.list, res);
}

// 删除音频队列
int32_t c_audio_queue_unregister(int32_t id)
{
    audio_res_info_t *res;

    if (_queue_info.state == QUEUE_UNINITIALIZED) {
        UTIL_LOG_E("no inited");
        return UTIL_ERR_NO_INIT;
    }

    res = _res_get(id);
    if (res == NULL) {
        UTIL_LOG_E("res is null");
        return UTIL_ERR_NOT_FOUND;
    }
    UTIL_LOG_D("done");
    
    return _res_unregister(res);
}

// 注销音频队列
int32_t c_audio_queue_destroy(void)
{
    audio_res_info_t *res;

    if (_queue_info.state == QUEUE_UNINITIALIZED) {
        UTIL_LOG_E("no inited");
        return UTIL_SUCCESS;
    }

    // 注销所有活跃资源，此处需要上锁，确保与线程读取音频数据不冲突
    util_mutex_lock(_queue_info.mutex, MUTEX_WAIT_FOREVER);
    while (_queue_info.list->head) {
        // res = _queue_info.list->head->data;
        res = util_list_get(_queue_info.list);
        if (res == NULL) {
            UTIL_LOG_E("res is null");
        } else {
            _res_unregister(res);
        }
    }

    util_list_destroy(_queue_info.list);
    util_mutex_unlock(_queue_info.mutex);
    util_mutex_delete(_queue_info.mutex);

    memset(&_queue_info, 0, sizeof(_queue_info));
    UTIL_LOG_D("done");

    return UTIL_SUCCESS;
}

// 当播放器检测到没有音频数据播放时，通过该接口通知audio queue
// int32_t c_audio_queue_notify_data(uint32_t data_size)
// {
//     audio_res_info_t *res;

//     if (data_size) {
//         _queue_info.last_time = util_now_ms();
//     } else {
//         res = _res_get_active();
//         if (res == NULL) {
//             // UTIL_LOG_W("no active resource");
//             return UTIL_ERR_UNEXPECT;
//         }
//         if (res->stop_func && res->func.is_finish) {
//             if (res->func.is_finish()) {
//                 UTIL_LOG_D("res[%d] finished", res->id);
//                 res->state = AUDIO_QUEUE_STATE_STOP;
//                 return UTIL_SUCCESS;
//             }
//             if (_queue_info.last_time == 0) {
//                 _queue_info.last_time = util_now_ms();
//             } else if (util_now_ms() - _queue_info.last_time > AUDIO_QUEUE_TIMEOUT_MS) {
//                 UTIL_LOG_E("res[%d] timeout", res->id);
//                 res->state = AUDIO_QUEUE_STATE_STOP;
//                 return UTIL_ERR_TIMEOUT;
//             }
//         }
//     }

//     return UTIL_SUCCESS;
// }

int32_t c_audio_queue_notify_source_load(uint32_t id, uint32_t data_size)
{
    audio_res_info_t *res;

    res = _res_get(id);
    if (res == NULL) {
        UTIL_LOG_E("res is null");
        return UTIL_ERR_NOT_FOUND;
    }

    if (data_size) {
        res->source_size += data_size;
        res->last_time = util_now_ms();
        UTIL_LOG_D("[+%d/%d]", data_size, res->source_size);
    }

    return UTIL_SUCCESS;
}

int32_t c_audio_queue_notify_decode_in(uint32_t id, uint32_t data_size)
{
    audio_res_info_t *res;

    res = _res_get(id);
    if (res == NULL) {
        UTIL_LOG_E("res is null");
        return UTIL_ERR_NOT_FOUND;
    }

    if (data_size) {
        res->decode_in_size += data_size;
        res->last_time = util_now_ms();
        UTIL_LOG_D("[+%d/%d]", data_size, res->decode_in_size);
    }

    return UTIL_SUCCESS;
}

int32_t c_audio_queue_notify_decode_out(uint32_t id, uint32_t data_size)
{
    audio_res_info_t *res;

    res = _res_get(id);
    if (res == NULL) {
        UTIL_LOG_E("res is null");
        return UTIL_ERR_NOT_FOUND;
    }

    if (data_size) {
        res->decode_out_size += data_size;
        res->last_time = util_now_ms();
        UTIL_LOG_D("[+%d/%d]", data_size, res->decode_out_size);
    }

    return UTIL_SUCCESS;
}

int32_t c_audio_queue_notify_play(uint32_t id, uint32_t data_size)
{
    audio_res_info_t *res;

    res = _res_get(id);
    if (res == NULL) {
        UTIL_LOG_E("res is null");
        return UTIL_ERR_NOT_FOUND;
    }

    if (data_size) {
        res->play_size += data_size;
        res->last_time = util_now_ms();
        UTIL_LOG_D("[+%d/%d]", data_size, res->play_size);
    } else {
        if (res->last_time == 0) {
            res->last_time = util_now_ms();
        } else if (util_now_ms() - res->last_time > AUDIO_QUEUE_TIMEOUT_MS) {
            if (res->state != AUDIO_QUEUE_STATE_STOP) {
                UTIL_LOG_W("res[%d] timeout", res->id);
            }
            res->state = AUDIO_QUEUE_STATE_STOP;
            //res->last_time = 0;  //add by dsf
            return UTIL_ERR_TIMEOUT;
        }
    }

    UTIL_LOG_I("[%d/%d %d/%d]", res->source_size, res->decode_in_size, res->decode_out_size, res->play_size);

    if (res->source_size == res->decode_in_size && res->decode_out_size == res->play_size) {
        if ((res->func.is_finish && res->func.is_finish()) || res->func.is_finish == NULL) {
            //res->last_time = 0;   //add by dsf
            UTIL_LOG_I("res[%d] finished", res->id);
            res->source_size = 0;
            res->decode_in_size = 0;
            res->decode_out_size = 0;
            res->play_size = 0;
            res->state = AUDIO_QUEUE_STATE_STOP;
            return UTIL_SUCCESS;
        }
    }

    return UTIL_SUCCESS;
}

int32_t c_audio_queue_notify_reset(uint32_t id)
{
    audio_res_info_t *res;

    res = _res_get(id);
    if (res == NULL) {
        UTIL_LOG_E("res is null");
        return UTIL_ERR_NOT_FOUND;
    }

    res->source_size = 0;
    res->decode_in_size = 0;
    res->decode_out_size = 0;
    res->play_size = 0;
    UTIL_LOG_I("done [%d]", id);
    
    return UTIL_SUCCESS;
}
