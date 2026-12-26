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

#ifndef __HAL_DECODER_OPUS_H__
#define __HAL_DECODER_OPUS_H__

#ifdef __cplusplus
extern "C" {
#endif

#include "c_decoder.h"

typedef struct _c_decoder_handle_opus_t {
    void *hal_handle;
} c_decoder_handle_opus_t;

typedef struct _c_decoder_process_param_opus_t {
    // handle
    c_decoder_handle_opus_t *handle;
    // in
    uint8_t *data;
    uint32_t size;
    // uint8_t channels;
    // out
    uint8_t *buffer;
    uint32_t buffer_size;
    uint32_t decode_size;
} c_decoder_process_param_opus_t;

c_decoder_handle_opus_t *c_decoder_init_opus(void);
int32_t c_decoder_deinit_opus(c_decoder_info_t *decoder);

int32_t c_decoder_update_param_opus(c_decoder_info_t *decoder, c_decoder_process_info_t *process_info);
uint32_t c_decoder_process_opus(c_decoder_info_t *decoder, c_decoder_process_info_t *process_info);

#ifdef __cplusplus
}
#endif
#endif