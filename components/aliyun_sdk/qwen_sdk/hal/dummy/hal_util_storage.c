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

#include "hal_util_storage.h"
#include <assert.h>

extern uint8_t _log_level;

__attribute__((weak)) int32_t util_storage_erase(void)
{
    UTIL_LOG_E("dummy");
    assert(0);
    return UTIL_ERR_FAIL;
}

__attribute__((weak)) int32_t util_storage_storage(uint8_t *data, uint32_t size)
{
    (void)data;
    (void)size;
    UTIL_LOG_E("dummy");
    assert(0);
    return UTIL_ERR_FAIL;
}

__attribute__((weak)) int32_t util_storage_load(uint8_t *data, uint32_t size)
{
    (void)data;
    (void)size;
    UTIL_LOG_E("dummy");
    assert(0);
    return UTIL_ERR_FAIL;
}
