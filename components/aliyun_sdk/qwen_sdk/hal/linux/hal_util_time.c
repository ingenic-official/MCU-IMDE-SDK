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

#include <time.h>
#include <unistd.h>
#include <stdint.h>

#include "c_utils.h"

int64_t util_now_ms(void)
{
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC_RAW, &ts); 
    return (int64_t)(ts.tv_sec * 1000 + ts.tv_nsec / 1000000); // 转换为毫秒
}

void util_msleep(uint32_t ms)
{
    struct timespec req = {
        .tv_sec = (time_t)(ms / 1000),
        .tv_nsec = (long)(ms % 1000) * 1000000L
    };
    nanosleep(&req, NULL);
}

int64_t util_get_timestamp(void)
{
    struct timespec ts;
    clock_gettime(CLOCK_REALTIME, &ts); // 获取系统实时时间
    return (int64_t)(ts.tv_sec * 1000 + ts.tv_nsec / 1000000); // 返回毫秒级时间戳
}

int64_t util_get_timestamp_ms(void)
{
    struct timespec ts;
    clock_gettime(CLOCK_REALTIME, &ts); // 获取系统实时时间
    return (int64_t)(ts.tv_sec * 1000 + ts.tv_nsec / 1000000); // 返回毫秒级时间戳
}

uint8_t util_timestamp_inited(void)
{
    // 2025-1-1 00:00:00
    if (util_get_timestamp() < 1735660800000) {
        return 0;
    } else {
        return 1;
    }
}