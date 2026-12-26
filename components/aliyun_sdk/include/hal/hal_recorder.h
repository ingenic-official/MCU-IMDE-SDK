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

#ifndef __HAL_RECORDER_H__
#define __HAL_RECORDER_H__

#include "c_utils.h"

#define RECORDER_SAMPLE_RATE        16000                           // 1 ms = 16 frames
#define RECORDER_BIT_SAMPLE         16
#define RECORDER_NUM_CHANNELS       1
// I2S_SLOT_MODE_MONO I2S_SLOT_MODE_STEREO

#define RECORDER_DATA_MS            (RECORDER_BIT_SAMPLE / 8 * RECORDER_NUM_CHANNELS * RECORDER_SAMPLE_RATE / 1000)
#define RECORDER_FRAME_SIZE         (RECORDER_DATA_MS * 20)
#define RECORDER_BUFFER_SIZE        (RECORDER_FRAME_SIZE * 20)

int32_t hal_recorder_init(void);
int32_t hal_recorder_deinit(void);

// 读取成功返回读取的字节数，否则返回0
uint32_t hal_recorder_get_data(uint8_t *data, uint32_t size);

int32_t hal_recorder_start(void);
int32_t hal_recorder_stop(void);
uint32_t hal_put_recorder_data(uint8_t *data, uint32_t size);

#endif
