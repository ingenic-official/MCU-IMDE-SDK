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

#include "c_utils.h"

// static uint8_t _log_level = UTIL_LOG_LV_DEFAULT;
extern uint8_t _log_level;

uint8_t util_char2hex(char c[2])
{
    uint8_t i = 0;
    uint8_t data[2] = { 0 };

    while (i < 2) {
        if (c[i] >= '0' && c[i] <= '9') {
            data[i] = c[i] - '0';
        } else if (c[i] >= 'a' && c[i] <= 'f') {
            data[i] = c[i] - 'a' + 10;
        } else if (c[i] >= 'A' && c[i] <= 'F') {
            data[i] = c[i] - 'A' + 10;
        } else {
            return 0;
        }
        i++;
    }
    return (data[0]<<4) | data[1];
}

uint32_t util_str2hex(uint8_t *hex, char *str, uint32_t str_len)
{
    uint32_t i = 0;

    while (i < str_len/2) {
        hex[i] = util_char2hex(str + i * 2);
        i++;
    }
    if (str_len & 0x01) {
        char tmp[2];
        tmp[0] = str[str_len - 1];
        tmp[1] = '0';
        hex[str_len/2] = util_char2hex(tmp);
        return i;
    } else {
        return i - 1;
    }
}

void util_random_bytes(uint8_t *buf, uint32_t len)
{
    uint32_t i = 0;
    // uint32_t seed;

    // seed = util_get_timestamp() + util_now_ms();
    // util_random_init(seed);
    // UTIL_LOG_I("seed %d", seed);

    while (i < len) {
        if (((uint8_t)(intptr_t)buf & 0x03) == 0 && len - i >= 4) {
            *(uint32_t *)(buf + i) = util_random();
            i += 4;
        } else {
            buf[i] = util_random() & 0xFF;
            i += 1;
        }
    }

    // UTIL_LOG_H("random", buf, len);
}

int32_t util_lsb_msb_trans(uint8_t *data, uint32_t data_size)
{
    uint8_t tmp;
    uint32_t i;

    for (i = 0; i < data_size; i += 2) {
        tmp = data[i];
        data[i] = data[i + 1];
        data[i + 1] = tmp;
    }

    return UTIL_SUCCESS;
}
