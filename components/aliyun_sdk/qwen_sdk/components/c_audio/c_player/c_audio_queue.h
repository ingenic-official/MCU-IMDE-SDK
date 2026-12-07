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

#ifndef __C_AUDIO_QUEUE_H_
#define __C_AUDIO_QUEUE_H_

#ifdef __cplusplus
extern "C" {
#endif

#include "c_utils.h"
#include "c_decoder.h"

#define C_AUDIO_QUEUE_ID_INVALID    (0xFFFFFFFF)

// 数字越大，优先级越高
#define C_AUDIO_QUEUE_PRIO_HIGH     (9)
#define C_AUDIO_QUEUE_PRIO_MID      (5)
#define C_AUDIO_QUEUE_PRIO_LOW      (1)

// 队列状态
enum {
    QUEUE_UNINITIALIZED = 0,   // 未初始化
    QUEUE_INITIALIZED          // 已初始化
};

typedef int32_t(*c_audio_stop_func)(void);

typedef uint8_t(*c_audio_is_finish_func)(void);

/**
 * @brief 音频数据处理函数
 *
 * 用于处理音频数据，必须提供。
 *
 * @param buf 数据缓冲区
 * @param buf_len 缓冲区大小
 * @return uint32_t 返回处理的数据长度
 */
typedef uint32_t(*c_audio_get_data_func)(uint8_t* buf, uint32_t buf_len);

typedef struct _c_audio_queue_func_t {
    c_audio_is_finish_func is_finish;
    c_audio_get_data_func get_data;
} c_audio_queue_func_t;

/**
 * @brief 注册音频资源
 *
 * 用于注册一个音频资源到音频队列中，并返回该资源的唯一 ID。
 *
 * @param[in] priority  音频队列优先级, 数字越大优先级越高
 * @param[in] type      音频资源类型, pcm, mp3, raw opus
 * @param[in] format    音频格式
 * @param[in] func      获取数据函数指针
 * @return uint32_t 返回实例id，后续操作以id为准; id以1开始递增
 */
uint32_t c_audio_queue_register(int32_t priority, int32_t type, c_decoder_format_t *format, c_audio_queue_func_t *func);

/**
 * @brief 注销音频资源
 *
 * 用于从音频队列中移除指定 ID 的音频资源。
 *
 * @param id 音频资源的唯一标识符
 * @return int32_t 返回操作结果，0 表示成功，非 0 表示失败
 */
int32_t c_audio_queue_unregister(int32_t id);

/**
 * @brief 获取音频数据
 *
 * 用于从音频队列中获取音频数据。
 *
 * @param buffer 数据缓冲区
 * @param buffer_size 缓冲区大小
 * @return uint32_t 返回获取的数据长度
 */
uint32_t c_audio_queue_fetch_data(uint8_t *buffer, uint32_t buffer_size);

/**
 * @brief 销毁音频队列
 *
 * 用于销毁音频队列并释放所有资源。
 *
 * @return int32_t 返回操作结果，0 表示成功，非 0 表示失败
 */
int32_t c_audio_queue_destroy(void);

/**
 * @brief 启动指定ID的音频资源
 *
 * 将指定 ID 的音频资源状态设置为活跃状态，使其开始播放。
 *
 * @param id 音频资源的唯一标识符
 * @return int32_t 返回操作结果，0 表示成功，非 0 表示失败
 */
int32_t c_audio_queue_start(int32_t id, c_audio_stop_func callback);

/**
 * @brief 停止指定ID的音频资源
 *
 * 将指定 ID 的音频资源状态设置为闲置状态，停止播放。
 *
 * @param id 音频资源的唯一标识符
 * @return int32_t 返回操作结果，0 表示成功，非 0 表示失败
 */
int32_t c_audio_queue_stop(int32_t id);

/**
 * @brief 暂停指定ID的音频资源
 *
 * 将指定 ID 的音频资源状态设置为暂停状态，停止播放但保留其状态。
 *
 * @param id 音频资源的唯一标识符
 * @return int32_t 返回操作结果，0 表示成功，非 0 表示失败
 */
int32_t c_audio_queue_pause(int32_t id);

/**
 * @brief 获取指定ID的音频资源状态
 *
 * 用于获取指定ID的音频资源当前所处的状态（如活跃、暂停、空闲等）。
 *
 * @param id 音频资源的唯一标识符
 * @return int32_t 返回音频资源的状态，若资源无效则返回负错误码
 */
int32_t c_audio_queue_get_state(int32_t id);

// int32_t c_audio_queue_notify_data(uint32_t data_size);

void *c_audio_queue_get_active_decoder(void);

int32_t c_audio_queue_notify_source_load(uint32_t id, uint32_t data_size);
int32_t c_audio_queue_notify_decode_in(uint32_t id, uint32_t data_size);
int32_t c_audio_queue_notify_decode_out(uint32_t id, uint32_t data_size);
int32_t c_audio_queue_notify_play(uint32_t id, uint32_t data_size);

int32_t c_audio_queue_notify_reset(uint32_t id);

#ifdef __cplusplus
}
#endif
#endif