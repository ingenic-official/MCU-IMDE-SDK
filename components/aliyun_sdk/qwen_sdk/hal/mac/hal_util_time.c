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

#include <mach/mach_time.h>
#include <sys/time.h>
#include <unistd.h>

#include "c_utils.h"

int64_t util_now_ms(void)
{
    static mach_timebase_info_data_t timebase;
    if (timebase.denom == 0) {
        mach_timebase_info(&timebase); // 初始化时间基准
    }
    uint64_t t = mach_absolute_time(); // 获取 CPU 时钟计数
    // 转换为纳秒，再转为毫秒
    return (int64_t)((t * timebase.numer) / (timebase.denom * 1000000));
}

void util_msleep(uint32_t ms)
{
    usleep(ms * 1000);
}

int64_t util_get_timestamp(void)
{
   struct timeval tv;
   gettimeofday(&tv, NULL);
   return (tv.tv_sec * 1000 + tv.tv_usec / 1000);
}

int64_t util_get_timestamp_ms(void)
{
   struct timeval tv;
   gettimeofday(&tv, NULL);
   return (tv.tv_sec * 1000 + tv.tv_usec / 1000);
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