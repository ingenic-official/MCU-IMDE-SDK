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

#ifndef __C_PLAYER_FILE_MP3_H__
#define __C_PLAYER_FILE_MP3_H__

#include <stdint.h>
#include "c_utils.h"
#include "c_audio_queue.h"

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief 开始播放已加载的本地音乐
 *
 * 用于开始播放path路径的数据。
 *
 * @return int32_t 返回操作结果，0表示成功，非0表示失败
 */
int32_t c_player_file_mp3_start(const char *path, c_audio_stop_func stop_func);

/**
 * @brief 暂停当前本地音乐播放
 *
 * 用于暂停当前正在播放的音乐任务，保留播放状态以便后续恢复。
 * 如果当前未播放或已经处于暂停状态，返回成功值。
 *
 * @return int32_t 返回操作结果，0表示成功，非0表示失败
 */
int32_t c_player_file_mp3_pause(void);

/**
 * @brief 继续当前本地音乐播放
 *
 * 用于继续当前正在暂停的音乐任务。
 * 如果当前处于非暂停状态，返回成功值。
 *
 * @return int32_t 返回操作结果，0表示成功，非0表示失败
 */
int32_t c_player_file_mp3_resume(void);

/**
 * @brief 暂停当前本地音乐播放
 *
 * 用于停止当前正在播放的音乐任务，并重置状态。
 * 如果当前未播放或已经处于停止状态，返回成功值。
 *
 * @return int32_t 返回操作结果，0表示成功，非0表示失败
 */
int32_t c_player_file_mp3_stop(void);


#ifdef __cplusplus
}
#endif

#endif /* __C_PLAYER_FILE_MP3_H__ */