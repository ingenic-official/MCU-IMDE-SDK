/*
 * Copyright 2025 Alibaba Group Holding Ltd.
 *
 * Licensed under the Apache License, Version 2.0 (the "License");
 * you may not use this file except in compliance with the License.
 * You may obtain a copy of the License at
 *
 *     http://www.apache.org/licenses/LICENSE-2.0
 *
 * Unless required by applicable law or agreed to in writing, software
 * distributed under the License is distributed on an "AS IS" BASIS,
 * WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
 * See the License for the specific language governing permissions and
 * limitations under the License.
 */

#ifndef __C_PLAYER_URL_MP3_H__
#define __C_PLAYER_URL_MP3_H__

#include <stdint.h>
#include "c_utils.h"

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief 网易云音乐播放任务状态枚举
 */
enum {
    C_PLAYER_URL_MP3_STATE_NO_INIT = 0,     ///< 未初始化状态
    C_PLAYER_URL_MP3_STATE_IDLE,            ///< 空闲状态
    C_PLAYER_URL_MP3_STATE_PLAYING,         ///< 正在播放
    C_PLAYER_URL_MP3_STATE_PAUSED,          ///< 已暂停
    C_PLAYER_URL_MP3_STATE_STOPPED,         ///< 已停止
    C_PLAYER_URL_MP3_STATE_FINISH,          ///< 播放完成
    C_PLAYER_URL_MP3_STATE_ERROR,           ///< 播放错误
};

/**
 * @brief 加载指定URL的网易云音乐数据
 *
 * 用于启动从指定URL加载音乐数据的过程，但不立即开始播放。
 * 数据加载完成后，可以调用 c_player_url_mp3_start 开始播放。
 *
 * @param url 音乐文件的URL
 * @return int32_t 返回操作结果，0表示成功，非0表示失败
 */
int32_t c_player_url_mp3_load(const char* url);

/**
 * @brief 开始播放已加载的网易云音乐
 *
 * 用于开始播放已经通过 c_player_url_mp3_load 加载的数据。
 * 必须在数据加载完成后调用此函数。
 *
 * @return int32_t 返回操作结果，0表示成功，非0表示失败
 */
int32_t c_player_url_mp3_start(void);

/**
 * @brief 停止当前播放
 * 
 * 停止当前正在播放的音乐
 * 
 * @return int32_t 返回操作结果，0表示成功，非0表示失败
 */
int32_t c_player_url_mp3_stop(void);

/**
 * @brief 暂停当前网易云音乐播放
 *
 * 用于暂停当前正在播放的音乐任务，保留播放状态以便后续恢复。
 * 如果当前未播放或已经处于暂停状态，返回错误码。
 *
 * @return int32_t 返回操作结果，0表示成功，非0表示失败
 */
int32_t c_player_url_mp3_pause(void);

/**
 * @brief 检查数据是否接收完成
 * 
 * @return uint8_t 1表示接收完成，0表示未完成
 */
uint8_t c_player_url_mp3_recv_finished(void);

/**
 * @brief 获取接收数据统计信息
 * 
 * @return uint32_t 接收的总数据量（字节）
 */
uint32_t c_player_url_mp3_get_recv_size(void);

/**
 * @brief 网易云音乐测试运行函数
 * 
 * 用于测试网易云音乐播放功能的完整流程
 * 
 * @return int32_t 返回操作结果，0表示成功，非0表示失败
 */
int32_t app_c_player_url_mp3_test_run(void);

#ifdef __cplusplus
}
#endif

#endif /* __C_PLAYER_URL_MP3_H__ */