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

#ifndef __C_WY_MUSIC_ANALYZE_H__
#define __C_WY_MUSIC_ANALYZE_H__

#ifdef __cplusplus
extern "C" {
#endif

#include "c_utils.h"

int32_t c_wy_music_analyze_get_token(uint8_t *rsp, uint32_t len, void *param);
int32_t c_wy_music_analyze_common(uint8_t *rsp, uint32_t len, void *param);

#ifdef __cplusplus
}
#endif
#endif