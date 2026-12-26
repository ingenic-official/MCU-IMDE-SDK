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

#ifndef __C_WY_MUSIC_H__
#define __C_WY_MUSIC_H__

#ifdef __cplusplus
extern "C" {
#endif

#include "c_utils.h"
#include "lib_c_wy_music.h"
#include "c_wy_music_mmi_storage.h"
#include "c_wy_music_ca.h"
#include "c_wy_music_api.h"
#include "c_wy_music_action.h"
#include "c_wy_music_sign.h"
#include "c_wy_music_analyze.h"
#include "c_wy_music_songlist.h"

typedef struct _c_wy_music_artist_song_t {
    char *song;
    char *artist;
} c_wy_music_artist_song_t;

typedef struct _c_wy_music_artist_album_t {
    char *album;
    char *artist;
} c_wy_music_artist_album_t;

// enum {
//    C_MMI_WY_MUSIC_SONG_URL,
//    C_MMI_WY_MUSIC_ERROR,
// };

// typedef int32_t(*wy_music_event_callback)(uint32_t event, void *param);

// 播放每日推荐歌曲
int32_t c_wy_music_play_daily(void);
// 根据歌手名获取歌曲
int32_t c_wy_music_search_by_artist(char *artist);
// 根据歌名获取歌曲
int32_t c_wy_music_search_by_song(char *song);
// 根据专辑名称获取歌曲
int32_t c_wy_music_search_by_album(char *album);
// 根据歌曲名称和歌手名称获取歌曲
int32_t c_wy_music_search_by_artist_song(char *artist, char *song);
// 根据专辑名称和歌手名称获取歌曲
int32_t c_wy_music_search_by_artist_album(char *artist, char *album);
// 根据关键字获取歌曲
int32_t c_wy_music_search_by_tag(char *tag);

int32_t c_wy_music_play_next(void);
int32_t c_wy_music_play_prev(void);

// int32_t c_wy_music_init(wy_music_event_callback callback);
int32_t c_wy_music_play_song_url(char *url);
int32_t c_wy_music_error_msg(char *msg);

#ifdef __cplusplus
}
#endif
#endif