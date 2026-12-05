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

#include "c_wy_music.h"
#include "lib_c_mm_music.h"

static uint8_t _log_level = UTIL_LOG_LV_DEFAULT;

static wy_music_event_callback _wy_music_evt_cb = NULL;

static int32_t _wy_music_token_check(void)
{
    uint8_t get_token_flag = 0;
    uint8_t token_state;

    if (c_wy_music_app_id() == NULL) {
        c_wy_music_action_add(WY_MUSIC_ACTION_GET_TOKEN, NULL);
        c_wy_music_action_add(WY_MUSIC_ACTION_REFRESH_TOKEN, NULL);
        get_token_flag = 1;
    }

    token_state = c_wy_music_token_state();
    UTIL_LOG_I("token_state %d", token_state);
    switch (token_state) {
        case WY_MUSIC_TOKEN_STATE_NONE:
            c_wy_music_action_add(WY_MUSIC_ACTION_ANONYMOUS, NULL);
        case WY_MUSIC_TOKEN_STATE_ANONYMOUS:
        case WY_MUSIC_TOKEN_STATE_REFRESH:
            if (get_token_flag == 0) {
                // c_wy_music_action_add(WY_MUSIC_ACTION_GET_TOKEN, NULL);
                c_wy_music_action_add(WY_MUSIC_ACTION_REFRESH_TOKEN, NULL);
            }
            break;
        case WY_MUSIC_TOKEN_STATE_ACCESS:
            UTIL_LOG_D("get access token");
            if (get_token_flag == 0) {
                c_wy_music_action_add(WY_MUSIC_ACTION_REFRESH_TOKEN, NULL);
            }
            break;
        default:
            UTIL_LOG_E("invalid token state");
            break;
    }
    
    return UTIL_SUCCESS;
}

int32_t c_wy_music_play_daily(void)
{
    c_wy_music_action_clear();

    // 首先检查token
    _wy_music_token_check();
    // 获取每日歌单，直接返回歌曲列表
    c_wy_music_action_add(WY_MUSIC_ACTION_GET_DAILY_PLAYLIST, NULL);
    // 获取歌曲播放链接
    c_wy_music_action_add(WY_MUSIC_ACTION_GET_PLAY_URL, NULL);

    //g_wyy_cb(HTTPS_REQUEST, g_http_request_url);
    return UTIL_SUCCESS;
}

int32_t c_wy_music_my_collection(void)
{
    c_wy_music_action_clear();

    // 首先检查token
    _wy_music_token_check();
    // 获取收藏歌单第一个
    c_wy_music_action_add(WY_MUSIC_ACTION_GET_MY_COLLECTION, NULL);
    // 获取歌单歌曲id
    c_wy_music_action_add(WY_MUSIC_ACTION_GET_SONG_BY_LIST, NULL);
    // 获取歌曲播放链接
    c_wy_music_action_add(WY_MUSIC_ACTION_GET_PLAY_URL, NULL);

    //g_wyy_cb(HTTPS_REQUEST, g_http_request_url);
    return UTIL_SUCCESS;
}

int32_t c_wy_music_search_by_artist(char *artist)
{
    uint32_t param_len;
    char *param;

    if (artist == NULL) {
        UTIL_LOG_E("artist is NULL");
        return UTIL_ERR_INVALID_PARAM;
    }
    param_len = strlen(artist);
    if (param_len == 0) {
        UTIL_LOG_E("artist is zero");
        return UTIL_ERR_INVALID_PARAM;
    }
    param = util_malloc(param_len +1);
    if (param == NULL) {
        UTIL_LOG_E("malloc failed");
        return UTIL_ERR_NO_MEMORY;
    }
    memcpy(param, artist, param_len + 1);

    c_wy_music_action_clear();
    // 首先检查token
    _wy_music_token_check();
    // 根据歌手名搜索歌曲
    c_wy_music_action_add(WY_MUSIC_ACTION_SEARCH_BY_ARTIST, param);
    // 获取歌曲播放链接
    c_wy_music_action_add(WY_MUSIC_ACTION_GET_PLAY_URL, NULL);

    return UTIL_SUCCESS;
}

// 根据歌名获取歌曲
int32_t c_wy_music_search_by_song(char *song)
{
    uint32_t param_len;
    char *param;

    if (song == NULL) {
        UTIL_LOG_E("song is NULL");
        return UTIL_ERR_INVALID_PARAM;
    }
    param_len = strlen(song);
    if (param_len == 0) {
        UTIL_LOG_E("song is zero");
        return UTIL_ERR_INVALID_PARAM;
    }
    param = util_malloc(param_len +1);
    if (param == NULL) {
        UTIL_LOG_E("malloc failed");
        return UTIL_ERR_NO_MEMORY;
    }
    memcpy(param, song, param_len + 1);

    c_wy_music_action_clear();
    // 首先检查token
    _wy_music_token_check();
    // 根据歌名搜索歌曲
    c_wy_music_action_add(WY_MUSIC_ACTION_SEARCH_BY_SONG, param);
    // 获取歌曲播放链接
    c_wy_music_action_add(WY_MUSIC_ACTION_GET_PLAY_URL, NULL);

    return UTIL_SUCCESS;
}

// 根据专辑名称获取歌曲
int32_t c_wy_music_search_by_album(char *album)
{
    uint32_t param_len;
    char *param;

    if (album == NULL) {
        UTIL_LOG_E("album is NULL");
        return UTIL_ERR_INVALID_PARAM;
    }
    param_len = strlen(album);
    if (param_len == 0) {
        UTIL_LOG_E("album is zero");
        return UTIL_ERR_INVALID_PARAM;
    }
    param = util_malloc(param_len +1);
    if (param == NULL) {
        UTIL_LOG_E("malloc failed");
        return UTIL_ERR_NO_MEMORY;
    }
    memcpy(param, album, param_len + 1);

    c_wy_music_action_clear();
    // 首先检查token
    _wy_music_token_check();
    // 根据名字搜索专辑
    c_wy_music_action_add(WY_MUSIC_ACTION_SEARCH_BY_ALBUM, param);
    // 获取专辑歌曲id
    c_wy_music_action_add(WY_MUSIC_ACTION_GET_SONG_BY_ALBUM, param);
    // 获取歌曲播放链接
    c_wy_music_action_add(WY_MUSIC_ACTION_GET_PLAY_URL, NULL);

    return UTIL_SUCCESS;
}

// 根据歌曲名称和歌手名称获取歌曲
int32_t c_wy_music_search_by_artist_song(char *artist, char *song)
{
    uint32_t song_len;
    uint32_t artist_len;
    c_wy_music_artist_song_t *param;

    if (song == NULL || artist == NULL) {
        UTIL_LOG_E("params err %p %p", song, artist);
        return UTIL_ERR_INVALID_PARAM;
    }
    song_len = strlen(song);
    artist_len = strlen(artist);
    if (song_len == 0 || artist_len == 0) {
        UTIL_LOG_E("len is zero %d %d", song_len, artist_len);
        return UTIL_ERR_INVALID_PARAM;
    }
    param = util_malloc(sizeof(c_wy_music_artist_song_t));
    if (param == NULL) {
        UTIL_LOG_E("malloc failed");
        return UTIL_ERR_NO_MEMORY;
    }
    param->song = util_malloc(song_len + 1);
    param->artist = util_malloc(artist_len + 1);
    if (param->song == NULL || param->artist == NULL) {
        UTIL_LOG_E("malloc 2 failed");
        if (param->song) util_free(param->song);
        if (param->artist) util_free(param->artist);
        util_free(param);
        return UTIL_ERR_NO_MEMORY;
    }
    memcpy(param->song, song, song_len + 1);
    memcpy(param->artist, artist, artist_len + 1);

    c_wy_music_action_clear();
    // 首先检查token
    _wy_music_token_check();
    // 根据歌手名和歌名搜索歌曲
    c_wy_music_action_add(WY_MUSIC_ACTION_SEARCH_BY_ARTIST_SONG, param);
    // 获取歌曲播放链接
    c_wy_music_action_add(WY_MUSIC_ACTION_GET_PLAY_URL, NULL);

    return UTIL_SUCCESS;
}

// 根据专辑名称和歌手名称获取歌曲
int32_t c_wy_music_search_by_artist_album(char *artist, char *album)
{
    uint32_t album_len;
    uint32_t artist_len;
    c_wy_music_artist_album_t *param;

    if (album == NULL || artist == NULL) {
        UTIL_LOG_E("params err %p %p", album, artist);
        return UTIL_ERR_INVALID_PARAM;
    }
    album_len = strlen(album);
    artist_len = strlen(artist);
    if (album_len == 0 || artist_len == 0) {
        UTIL_LOG_E("len is zero %d %d", album_len, artist_len);
        return UTIL_ERR_INVALID_PARAM;
    }
    param = util_malloc(sizeof(c_wy_music_artist_song_t));
    if (param == NULL) {
        UTIL_LOG_E("malloc failed");
        return UTIL_ERR_NO_MEMORY;
    }
    param->album = util_malloc(album_len + 1);
    param->artist = util_malloc(artist_len + 1);
    if (param->album == NULL || param->artist == NULL) {
        UTIL_LOG_E("malloc 2 failed");
        if (param->album) util_free(param->album);
        if (param->artist) util_free(param->artist);
        util_free(param);
        return UTIL_ERR_NO_MEMORY;
    }
    memcpy(param->album, album, album_len + 1);
    memcpy(param->artist, artist, artist_len + 1);

    c_wy_music_action_clear();
    // 首先检查token
    _wy_music_token_check();
    // 根据歌手名和专辑搜索歌曲
    c_wy_music_action_add(WY_MUSIC_ACTION_SEARCH_BY_ARTIST_ALBUM, param);
    // 获取歌曲播放链接
    c_wy_music_action_add(WY_MUSIC_ACTION_GET_PLAY_URL, NULL);

    return UTIL_SUCCESS;
}

int32_t c_wy_music_search_by_tag(char *tag)
{
    uint32_t param_len;
    char *param;

    if (tag == NULL) {
        UTIL_LOG_E("tag is NULL");
        return UTIL_ERR_INVALID_PARAM;
    }
    param_len = strlen(tag);
    if (param_len == 0) {
        UTIL_LOG_E("tag is zero");
        return UTIL_ERR_INVALID_PARAM;
    }
    param = util_malloc(param_len +1);
    if (param == NULL) {
        UTIL_LOG_E("malloc failed");
        return UTIL_ERR_NO_MEMORY;
    }
    memcpy(param, tag, param_len + 1);

    c_wy_music_action_clear();
    // 首先检查token
    _wy_music_token_check();
    // 根据关键字搜索歌单
    c_wy_music_action_add(WY_MUSIC_ACTION_SEARCH_BY_TAG, param);
    // 获取歌单歌曲id
    c_wy_music_action_add(WY_MUSIC_ACTION_GET_SONG_BY_LIST, NULL);
    // 获取歌曲播放链接
    c_wy_music_action_add(WY_MUSIC_ACTION_GET_PLAY_URL, NULL);

    return UTIL_SUCCESS;
}

int32_t c_wy_music_play_next(void)
{
    char *song = c_wy_music_songlist_next_id();

    if (song) {
        // 获取歌曲播放链接
        c_wy_music_action_add(WY_MUSIC_ACTION_GET_PLAY_URL, NULL);
    } else {
        c_mmi_tts("你想听什么歌呢？");
    }

    return UTIL_SUCCESS;
}

int32_t c_wy_music_play_prev(void)
{
    char *song = c_wy_music_songlist_prev_id();

    if (song) {
        // 获取歌曲播放链接
        c_wy_music_action_add(WY_MUSIC_ACTION_GET_PLAY_URL, NULL);
    } else {
        c_mmi_tts("你想听什么歌呢？");
    }

    return UTIL_SUCCESS;
}

// cmd回调函数
static int32_t _wy_music_callback(uint32_t event, void *params) {
    switch (event) {
        case C_MM_MUSIC_PLAY:                   // 播放音乐
        {
            c_mm_music_param_t *music_param = params;

            if (strlen(music_param->album)) {
                if (strlen(music_param->artist)) {
                    // 根据专辑和歌手搜索专辑，提取专辑第一首歌
                    UTIL_LOG_I("search by artist [%s] album [%s]", music_param->artist, music_param->album);
                    return c_wy_music_search_by_artist_album(music_param->artist, music_param->album);
                } else {
                    UTIL_LOG_I("search by album [%s]", music_param->album);
                    return c_wy_music_search_by_album(music_param->album);
                }
            }

            if (strlen(music_param->song)) {
                if (strlen(music_param->artist)) {
                    // 根据歌手和歌名搜索音乐
                    UTIL_LOG_I("search by artist [%s] song [%s]", music_param->artist, music_param->song);
                    return c_wy_music_search_by_artist_song(music_param->artist, music_param->song);
                } else {
                    // 根据歌名搜索音乐
                    UTIL_LOG_I("search by song [%s]", music_param->song);
                    return c_wy_music_search_by_song(music_param->song);
                }
            }
            
            if (strlen(music_param->artist)) {
                // 根据歌手搜索音乐
                UTIL_LOG_I("search by artist [%s]", music_param->artist);
                return c_wy_music_search_by_artist(music_param->artist);
            }

            if (strlen(music_param->music_type)) {
                UTIL_LOG_I("search by music_type [%s]", music_param->music_type);
                return c_wy_music_search_by_tag(music_param->music_type);
            } else if (strlen(music_param->style)) {
                UTIL_LOG_I("search by style [%s]", music_param->style);
                return c_wy_music_search_by_tag(music_param->style);
            } else if (strlen(music_param->language)) {
                UTIL_LOG_I("search by language [%s]", music_param->language);
                return c_wy_music_search_by_tag(music_param->language);
            } else if (strlen(music_param->general_tag)) {
                UTIL_LOG_I("search by general_tag [%s]", music_param->general_tag);
                return c_wy_music_search_by_tag(music_param->general_tag);
            } else if (music_param->sort) {
                switch (music_param->sort) {
                    case C_MM_MUSIC_SORT_NEW:
                        UTIL_LOG_I("search by hot");
                        return c_wy_music_search_by_tag("hot");
                    case C_MM_MUSIC_SORT_HOT:
                        UTIL_LOG_I("search by new");
                        return c_wy_music_search_by_tag("new");
                    default:
                        UTIL_LOG_E("sort error");
                        return UTIL_ERR_UNEXPECT;
                }
            } else {
                UTIL_LOG_W("search unsupport");
                UTIL_LOG_W("era %s", music_param->era);
                return UTIL_ERR_UNEXPECT;
            }
        }
        case C_MM_MUSIC_PLAY_DAILY_PLAYLIST:    // 播放每日推荐歌单
        case C_MM_MUSIC_PLAY_RANDOMLY:          // 随机播放
            return c_wy_music_play_daily();
            break;
        case C_MM_MUSIC_PLAY_MY_COLLECTION:     // 播放我喜欢的歌单
            return c_wy_music_my_collection();
            break;
        case C_MM_MUSIC_LIKE:                   // 喜欢/收藏
            break;
        case C_MM_MUSIC_UNLIKE:                 // 不喜欢/取消收藏 仅多模态链路
            break;
        default:
            break;
    }
    return UTIL_SUCCESS;
}

// 注册网易云模块
int32_t c_wy_music_init(wy_music_event_callback evt_cb)
{
    _wy_music_evt_cb = evt_cb;

    c_wy_music_action_init();
    c_wy_music_songlist_init();
    
    c_mm_music_register(_wy_music_callback);
    UTIL_LOG_I("done");

    return UTIL_SUCCESS;
}

int32_t c_wy_music_play_song_url(char *url)
{
    if (_wy_music_evt_cb) {
        _wy_music_evt_cb(C_MMI_WY_MUSIC_SONG_URL, url);
    } else {
        UTIL_LOG_E("_wy_music_evt_cb is null");
    }

    return UTIL_SUCCESS;
}

int32_t c_wy_music_error_msg(char *msg)
{
    if (_wy_music_evt_cb) {
        _wy_music_evt_cb(C_MMI_WY_MUSIC_ERROR, msg);
    } else {
        UTIL_LOG_E("_wy_music_evt_cb is null");
    }

    return UTIL_SUCCESS;
}

