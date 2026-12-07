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

#ifndef __DATA_DUMP__
#define __DATA_DUMP__

#include "c_utils.h"

int32_t util_data_dump_init(uint8_t index, char *file);
int32_t util_data_dump_close(uint8_t index);
int32_t util_data_dump_save(uint8_t index, uint8_t *data, uint32_t size);
int32_t util_img_dump(uint8_t *data, uint32_t size);

#endif
