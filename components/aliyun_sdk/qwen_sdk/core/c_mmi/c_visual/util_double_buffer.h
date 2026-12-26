/*
 * Copyright C 2024 Alibaba Group Holding Ltd.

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

#ifndef _UTIL_DOUBLE_BUFFER_H_
#define _UTIL_DOUBLE_BUFFER_H_

#include "c_utils.h"

typedef struct _util_double_buffer_t {
    util_mutex_t *mutex;

    uint32_t buffer_size;
    uint8_t *buffer[2];
    uint8_t *buffer_front;
    uint8_t *buffer_back;

    uint32_t front_size;
    uint32_t back_used;
} util_double_buffer_t;

int32_t util_double_buffer_init(util_double_buffer_t *buffer, uint32_t buffer_size);
int32_t util_double_buffer_deinit(util_double_buffer_t *buffer);

int32_t util_double_buffer_write(util_double_buffer_t *buffer, uint8_t *p_data, uint32_t *size);
int32_t util_double_buffer_read(util_double_buffer_t *buffer, uint8_t *p_data, uint32_t *size);

int32_t util_double_buffer_swap(util_double_buffer_t *buffer);
int32_t util_double_buffer_reset(util_double_buffer_t *buffer);

#endif
