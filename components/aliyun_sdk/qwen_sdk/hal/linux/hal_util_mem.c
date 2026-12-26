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
#include "c_utils.h"
#include <stdlib.h>

static uint8_t _log_level = UTIL_LOG_LV_DEFAULT;

 void *util_malloc(int32_t size)
{
    if (size == 0) {
        UTIL_LOG_E("zero size");
        return NULL;
    } else if (size > 1024 * 10) {
        UTIL_LOG_I("size %d", size);
    }
    return malloc(size);
}

void util_free(void *ptr)
{
    free(ptr);
}