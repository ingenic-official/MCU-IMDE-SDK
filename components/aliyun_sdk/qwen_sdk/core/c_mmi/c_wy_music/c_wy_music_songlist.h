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

#ifndef __C_WY_MUSIC_SONGLIST_H__
#define __C_WY_MUSIC_SONGLIST_H__

#ifdef __cplusplus
extern "C" {
#endif

#include "c_utils.h"

int32_t c_wy_music_songlist_init(void);
int32_t c_wy_music_songlist_deinit(void);
int32_t c_wy_music_songlist_add(char *song_id, void *user_data);
int32_t c_wy_music_songlist_clear(void);

// uint8_t c_wy_music_songlist_cur_index(void);
char *c_wy_music_songlist_cur_id(void);
char *c_wy_music_songlist_next_id(void);
char *c_wy_music_songlist_prev_id(void);

int32_t c_wy_music_list_id_clear(void);
int32_t c_wy_music_set_songlist_id(char *id);
char *c_wy_music_get_songlist_id(void);
int32_t c_wy_music_set_album_id(char *id);
char *c_wy_music_get_album_id(void);

#ifdef __cplusplus
}
#endif
#endif