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

#ifndef __C_WY_MUSIC_SIGN_H__
#define __C_WY_MUSIC_SIGN_H__

#ifdef __cplusplus
extern "C" {
#endif
#include "c_utils.h"

#define WY_MUSIC_SIGN_SIZE            256

// sign
typedef struct _rsa_keys_t {
    uint8_t key_m[256];
    uint8_t key_e[3];
    uint8_t key_pe[256];
    uint8_t key_p1[128];
    uint8_t key_p2[128];
    uint8_t key_e1[128];
    uint8_t key_e2[128];
    uint8_t key_c[128];
} __attribute__((packed)) rsa_keys_t;

int32_t c_wy_music_load_keys(uint8_t *keys);
int32_t wy_music_rsa_deinit(void);
char *wy_music_sign_rsa(char *token, char *bizcontent, int64_t timestamp);

#ifdef __cplusplus
}
#endif
#endif