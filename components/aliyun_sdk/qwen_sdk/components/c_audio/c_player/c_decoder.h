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

#ifndef __C_DECODER_H_
#define __C_DECODER_H_

#ifdef __cplusplus
extern "C" {
#endif

#include "c_utils.h"

#define DECODER_STATE_IDLE          (0)
#define DECODER_STATE_DECODING      (1 << 0)
#define DECODER_STATE_FINISH        (1 << 1)
#define DECODER_STATE_ABORT         (1 << 2)

enum {
    C_DECODER_TYPE_NONE = 0,
    C_DECODER_TYPE_PCM,
    C_DECODER_TYPE_MP3,
    C_DECODER_TYPE_OPUS,
    C_DECODER_TYPE_MAX
};

typedef struct _c_decoder_format_t {
    uint16_t sample_rate;       ///< 采样率, max: 44100
    uint8_t bit_width;          ///< 位深度
    uint8_t channels;           ///< 声道数
} c_decoder_format_t;

typedef struct _c_decoder_info_t{
    uint32_t queue_id;
    uint8_t type;
    uint8_t update;             // 标记是否要更新参数
    c_decoder_format_t format;
    void *handle;
} c_decoder_info_t;

typedef struct _c_decoder_buffer_t {
    uint32_t buffer_size;
    uint32_t data_size;
    uint32_t offset;
    uint8_t buffer[0];
} c_decoder_buffer_t;

typedef uint32_t(*get_queue_data_func)(uint8_t *buffer, uint32_t buffer_size);

typedef struct _c_decoder_process_info_t {
    get_queue_data_func data_func;
    c_decoder_buffer_t *source_buffer;   // source buffer
    c_decoder_buffer_t *decode_buffer;   // decode buffer
} c_decoder_process_info_t;

/**
 * @brief 去初始化解码器模块
 * 
 * 释放解码器占用的资源
 * 
 * @return int32_t 返回操作结果，0表示成功，非0表示失败
 */
int32_t c_decoder_deinit(void);

/**
 * @brief 启动解码器
 * 
 * 使解码器开始工作，准备处理音频数据
 * 
 * @return int32_t 返回操作结果，0表示成功，非0表示失败
 */
int32_t c_decoder_start(void);

/**
 * @brief 停止解码器
 * 
 * 停止解码器工作
 * 
 * @return int32_t 返回操作结果，0表示成功，非0表示失败
 */
int32_t c_decoder_stop(void);

/**
 * @brief 注册一个新的解码器
 * 
 * 根据指定的解码器类型创建并注册一个新的解码器实例
 * 
 * @param type 解码器类型，参考HAL_DECODER_TYPE定义
 * @param config
 */
void* c_decoder_register(uint32_t queue_id, uint8_t type, c_decoder_format_t *config);

/**
 * @brief 注销解码器
 * 
 * 关闭并释放指定的解码器实例
 * 
 * @param decoder_handle 解码器句柄
 * @return int32_t 返回操作结果，0表示成功，非0表示失败
 */
int32_t c_decoder_unregister(c_decoder_info_t* decoder);

/**
 * @brief 从解码器输出缓冲区获取解码后的音频数据
 * 
 * @param buffer 存放音频数据的缓冲区
 * @param size 请求获取的数据大小
 * @return uint32_t 实际获取到的数据大小
 */
uint32_t c_decoder_get_data(uint8_t* buffer, uint32_t size);

uint8_t c_decoder_writeable(uint32_t size);
uint32_t c_decoder_put_data(uint8_t *data, uint32_t data_size);

int32_t c_decoder_buffer_lock(void);
int32_t c_decoder_buffer_unlock(void);
uint8_t c_decoder_is_buffer_busy(void);

#ifdef __cplusplus
}
#endif
#endif