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

#include "util_string.h"

static uint8_t _log_level = UTIL_LOG_LV_DEFAULT;

const char* util_get_sdk_version(void)
{
#ifdef QWEN_SDK_VERSION
    return QWEN_SDK_VERSION;
#else
#error "QWEN_SDK_VERSION not defined"
#endif
}

char *util_strdup(const char *s)
{
    if (s == NULL) {
        return NULL;
    }

    size_t len = strlen(s) + 1;
    char *new_str = (char *)util_malloc(len);

    if (new_str == NULL) {
        return NULL;
    }
    strcpy(new_str, s);
    
    return new_str;
}

char *util_strndup(const char *s, size_t n)
{
    if (s == NULL) {
        return NULL;
    }

    size_t len = strlen(s);
    if (len > n) {
        len = n;
    }

    char *new_str = (char *)util_malloc(len + 1);
    if (new_str == NULL) {
        return NULL;
    }

    memcpy(new_str, s, len);
    new_str[len] = '\0';

    return new_str;
}

static int32_t _wy_music_string_encode(char *str_in, char *str_out, uint32_t out_max_size)
{
    uint32_t length_in;

    uint32_t offset_in = 0;
    uint32_t offset_out = 0;

    if (str_in == NULL || str_out == NULL || out_max_size == 0) {
        UTIL_LOG_E("invalid param");
        return UTIL_ERR_INVALID_PARAM;
    }

    length_in = strlen(str_in);

    memset(str_out, 0, out_max_size);
    while (offset_in < length_in) {
        if ((str_in[offset_in] >= 'a' && str_in[offset_in] <= 'z')
                || (str_in[offset_in] >= 'A' && str_in[offset_in] <= 'Z')
                || (str_in[offset_in] >= '0' && str_in[offset_in] <= '9')
                || str_in[offset_in] == '-'
                || str_in[offset_in] == '_'
                || str_in[offset_in] == '.'
                || str_in[offset_in] == '{'
                || str_in[offset_in] == '}'
                || str_in[offset_in] == '"'
                || str_in[offset_in] == ','
                || str_in[offset_in] == '~') {
            if (offset_out + 1 >= out_max_size) {
                return UTIL_ERR_FAIL;
            }
            str_out[offset_out++] = str_in[offset_in++];
        } else {
            if (offset_out + 3 >= out_max_size) {
                return UTIL_ERR_FAIL;
            }
            if (str_in[offset_in] == ' ') {
                str_out[offset_out++] = '%';
                str_out[offset_out++] = '2';
                str_out[offset_out++] = '0';
            } else {
                str_out[offset_out++] = '%';
                str_out[offset_out++] = "0123456789ABCDEF"[(str_in[offset_in] >> 4) & 0x0F];
                str_out[offset_out++] = "0123456789ABCDEF"[str_in[offset_in] & 0x0F];
            }
            offset_in++;
        }
    }

    return UTIL_SUCCESS;
}

char *http_escape(char *str_in)
{
    // 网易云音乐使用，最长512字节
    static char str_out[512];
    int32_t err;

    err = _wy_music_string_encode(str_in, str_out, sizeof(str_out));
    if (err) {
        return "";
    } else {
        return str_out;
    }
}

// // 解析传入的json_str，根据key获取value，value为字符串类型
// // 该函数仅做简单解析，不适用于转义字符
// char *util_json_get_value_str(char *json_str, char *key, uint32_t *value_len)
// {
//     uint32_t json_len = strlen(json_str);
//     uint32_t key_len = strlen(key);
//     char *p1;
//     char *p2;

//     p1 = strstr(json_str, key);
//     if (p1 == NULL) {
//         UTIL_LOG_D("key no found [%s]", key);
//         return NULL;
//     }
//     p2 = p1 + key_len;
//     p1 = p1 - 1;
//     if (*p1 != '\"' || *p2 != '\"') {
//         UTIL_LOG_D("key str err [%s]", key);
//     }
    
//     // UTIL_LOG_D("1[%s]", p2 + 1);
//     // match :
//     for (p1 = p2 + 1; p1 < json_str + json_len; p1++) {
//         if (*p1 == ':') {
//             break;
//         } else if (*p1 == ' ' || *p1 == '\r' || *p1 == '\n' || *p1 == '\t') {
//             continue;;
//         } else {
//             UTIL_LOG_D("mismatch after key [%s]", key);
//             return NULL;
//         }
//     }

//     // UTIL_LOG_D("2[%s]", p1 + 1);
//     // match "
//     for (p1 = p1 + 1; p1 < json_str + json_len; p1++) {
//         if (*p1 == '\"') {
//             p1++;
//             break;
//         } else if (*p1 == ' ' || *p1 == '\r' || *p1 == '\n' || *p1 == '\t') {
//             continue;;
//         } else {
//             UTIL_LOG_D("mismatch after key [%s]", key);
//             return NULL;
//         }
//     }

//     // UTIL_LOG_D("3[%s]", p1);
//     p2 = strstr(p1, "\"");
//     if (p2 == NULL) {
//         UTIL_LOG_D("key value invalid [%s]", key);
//         return NULL;
//     }

//     *value_len = p2 - p1;
//     return p1;
// }

// // 解析传入的json_str，根据key获取value，value为布尔类型
// int32_t util_json_get_value_bool(char *json_str, char *key, bool *value)
// {
//     uint32_t json_len = strlen(json_str);
//     uint32_t key_len = strlen(key);
//     char *p1;
//     char *p2;

//     p1 = strstr(json_str, key);
//     if (p1 == NULL) {
//         UTIL_LOG_D("key no found [%s]", key);
//         return UTIL_ERR_FAIL;
//     }
//     p2 = p1 + key_len;
//     p1 = p1 - 1;
//     if (*p1 != '\"' || *p2 != '\"') {
//         UTIL_LOG_D("key str err [%s]", key);
//     }
    
//     // UTIL_LOG_D("1[%s]", p2 + 1);
//     // match :
//     for (p1 = p2 + 1; p1 < json_str + json_len; p1++) {
//         if (*p1 == ':') {
//             break;
//         } else if (*p1 == ' ' || *p1 == '\t') {
//             continue;;
//         } else {
//             UTIL_LOG_D("mismatch after key [%s]", key);
//             return UTIL_ERR_FAIL;
//         }
//     }

//     // UTIL_LOG_D("2[%s]", p1 + 1);
//     // match true or false
//     for (p1 = p1 + 1; p1 < json_str + json_len; p1++) {
//         if (*p1 != '\t' && *p1 != ' ' && *p1 != 't' && *p1 != 'f') {
//             return UTIL_ERR_FAIL;
//         } else if (*p1 == 'f' || *p1 == 't') {
//             break;
//         }
//     }

//     if (strcmp(p1, "true") == 0) {
//         *value = 1;
//     } else if (strcmp(p1, "false") == 0) {
//         *value = 0;
//     } else {
//         return UTIL_ERR_FAIL;
//     }

//     return UTIL_SUCCESS;
// }
