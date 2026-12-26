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

#ifndef __HAL_PLAYER_H__
#define __HAL_PLAYER_H__

// #include "c_utils.h"
#include "c_decoder.h"

#define PLAYER_SAMPLE_RATE      16000                           // 1 ms = 16 frames
#define PLAYER_BIT_SAMPLE       16
#define PLAYER_NUM_CHANNELS     1

#define PLAYER_DATA_MS          (PLAYER_BIT_SAMPLE / 8 * PLAYER_NUM_CHANNELS * PLAYER_SAMPLE_RATE / 1000)
#define PLAYER_FRAME_SIZE       (PLAYER_DATA_MS * 20)
#define PLAYER_BUFFER_SIZE      (PLAYER_FRAME_SIZE * 50)

typedef enum {
    HAL_PLAYER_TTS_EVENT_START = 0,
    HAL_PLAYER_TTS_EVENT_COMPLETE,
    HAL_PLAYER_TTS_EVENT_ABORT,
} hal_player_tts_event_t;

typedef void (*hal_player_tts_event_cb)(hal_player_tts_event_t event, void *user_data);

// int32_t hal_player_init(void);
// int32_t hal_player_deinit(void);

int32_t hal_player_start(void);
int32_t hal_player_stop(void);

int32_t hal_player_update(c_decoder_info_t *decoder);

uint8_t hal_player_is_work(void);
uint8_t hal_player_check(c_decoder_format_t *format);
int hal_player_interrupt(void);
int32_t hal_player_deinit(void);
int32_t hal_player_register_tts_event_cb(hal_player_tts_event_cb cb, void *user_data);

#include "c_decoder.h"

#endif
