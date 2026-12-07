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

#ifndef __C_WY_MUSIC_ACTION_H__
#define __C_WY_MUSIC_ACTION_H__

#ifdef __cplusplus
extern "C" {
#endif

#include "c_utils.h"

enum {
    WY_MUSIC_ACTION_GET_TOKEN,
    WY_MUSIC_ACTION_ANONYMOUS,
    WY_MUSIC_ACTION_REFRESH_TOKEN,

    WY_MUSIC_ACTION_GET_DAILY_PLAYLIST,
    WY_MUSIC_ACTION_GET_MY_COLLECTION,
    WY_MUSIC_ACTION_GET_PLAY_URL,
    WY_MUSIC_ACTION_GET_SONG_BY_LIST,
    WY_MUSIC_ACTION_GET_SONG_BY_ALBUM,

    WY_MUSIC_ACTION_SEARCH_BY_ARTIST,
    WY_MUSIC_ACTION_SEARCH_BY_SONG,
    WY_MUSIC_ACTION_SEARCH_BY_ALBUM,
    WY_MUSIC_ACTION_SEARCH_BY_ARTIST_SONG,
    WY_MUSIC_ACTION_SEARCH_BY_ARTIST_ALBUM,
    WY_MUSIC_ACTION_SEARCH_BY_TAG,

    WY_MUSIC_ACTION_MAX
};

typedef int32_t(*https_analyze_func_func)(uint8_t *rsp, uint32_t len, void *user_data);

typedef struct _wy_music_req_info_t {
    char *method;
    char *host;
    char *api;
    char *port;
    char *ca_data;
    char *req_str;

    void *user_data;

    https_analyze_func_func analyze_func;
} wy_music_req_info_t;

typedef struct _wy_music_action_t {
    uint8_t execute;
    uint8_t expired;
    uint32_t action_id;
    void *param;
    wy_music_req_info_t req;
} wy_music_action_t;

int32_t c_wy_music_action_clear(void);
int32_t c_wy_music_action_add(uint32_t action_id, void *param);
int32_t c_wy_music_action_remove(wy_music_action_t *action);

int32_t c_wy_music_action_init(void);

wy_music_req_info_t *c_wy_music_get_https_req(void);
uint8_t *c_wy_music_get_last_nonce(void);

#ifdef __cplusplus
}
#endif
#endif