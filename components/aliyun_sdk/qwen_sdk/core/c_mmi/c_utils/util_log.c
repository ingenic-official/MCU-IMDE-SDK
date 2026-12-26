/*
 * Copyright 2025 Alibaba Group Holding Ltd.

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

#include <stdarg.h>
#include "c_utils.h"

uint8_t g_util_log_lv = UTIL_LOG_LV_DEFAULT;
uint8_t _log_level = UTIL_LOG_LV_WARN;

void util_set_log_level(uint8_t log_lv)
{
    g_util_log_lv = log_lv;
}

__attribute__((weak)) int util_printf(const char* format, ...)
{
    va_list args;
    int ret;

    va_start(args, format);
    ret = vprintf(format, args);
    va_end(args);

    return ret;
}

__attribute__((weak)) const char *hex_str(const void *buf, size_t len)
{
    static const char hex[] = "0123456789abcdef";
    static char hexbufs[1][512 + 1];
    static uint8_t curbuf;
    const uint8_t *b = buf;
    char *str;
    uint32_t i;

    str = hexbufs[curbuf++];
    curbuf %= ARRAY_SIZE(hexbufs);

    len = min(len, (sizeof(hexbufs[0]) - 1) / 2);

    for (i = 0; i < (uint32_t)len; i++) {
        str[i * 2]     = hex[b[i] >> 4];
        str[i * 2 + 1] = hex[b[i] & 0xf];
    }

    str[i * 2] = '\0';

    return str;
}
