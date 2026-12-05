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
#include "c_wy_music.h"

#include "cJSON.h"

static uint8_t _log_level = UTIL_LOG_LV_DEFAULT;

#define C_WY_MUSIC_API_STR_LEN          1024

#define C_WY_MUSIC_API_ANONYMOUS                    "/openapi/music/basic/oauth2/login/anonymous"
#define C_WY_MUSIC_API_TOKEN_REFRESH                "/openapi/music/basic/user/oauth2/token/refresh/v2"
// #define C_WY_MUSIC_API_PLAYLIST                  "/openapi/music/basic/recommend/playlist/get"
#define C_WY_MUSIC_API_DAILY_PLAYLIST               "/openapi/music/basic/recommend/songlist/get/v2"
#define C_WY_MUSIC_API_MY_COLLECTION                "/openapi/music/basic/playlist/star/get/v2"
#define C_WY_MUSIC_API_PLAY_URL                     "/openapi/music/basic/song/playurl/get/v2"
#define C_WY_MUSIC_API_SEARCH_BY_ARTIST             "/openapi/music/basic/search/song/byartist/get/v2"
#define C_WY_MUSIC_API_SEARCH_BY_SONG               "/openapi/music/basic/search/song/get/v3"
#define C_WY_MUSIC_API_SEARCH_BY_ALBUM              "/openapi/music/basic/search/album/get/v2"
#define C_WY_MUSIC_API_SEARCH_BY_ARTIST_SONG        "/openapi/music/basic/search/song/by/artist/song/get/v2"
#define C_WY_MUSIC_API_SEARCH_BY_ARTIST_ALBUM       "/openapi/music/basic/search/song/by/album/artist/get/v2"
#define C_WY_MUSIC_API_SEARCH_BY_TAG                "/openapi/music/basic/search/playlist/bytag/get/v2"
#define C_WY_MUSIC_API_GET_SONG_BY_LIST             "/openapi/music/basic/playlist/song/list/get/v3"
static char *_wy_music_api_anonymous(void)
{
    char *api_str;
    uint8_t *app_id;            // size = 16, str_size = 32
    int64_t timestamp;
    // char bizcontent_str[] = "bizContent={\"clientId\":\"a301020000000000746f96a196e52e07\"}";
    char biz_content[48] = { 0 };
    char *sign = NULL;       // size = 256
    uint32_t offset = 0;

    api_str = util_malloc(C_WY_MUSIC_API_STR_LEN);
    if (api_str == NULL) {
        UTIL_LOG_E("malloc failed");
        return NULL;
    }

    app_id = c_wy_music_app_id();
    if (app_id == NULL) {
        UTIL_LOG_E("get app_id err");
        goto exit;
    }
    timestamp = util_get_timestamp();

    snprintf(biz_content, sizeof(biz_content), "{\"clientId\":\"%s\"}", hex_str(app_id, WY_MUSIC_APP_ID_SIZE));
    sign = wy_music_sign_rsa(NULL, biz_content, timestamp);
    if (sign == NULL) {
        UTIL_LOG_E("get sign err");
        goto exit;
    }

    offset = snprintf(api_str, C_WY_MUSIC_API_STR_LEN, "%s", C_WY_MUSIC_API_ANONYMOUS);
    offset += snprintf(api_str + offset, C_WY_MUSIC_API_STR_LEN - offset, "?appId=%s", hex_str(app_id, WY_MUSIC_APP_ID_SIZE));
    offset += snprintf(api_str + offset, C_WY_MUSIC_API_STR_LEN - offset, "&bizContent=%s", http_escape(biz_content));
    offset += snprintf(api_str + offset, C_WY_MUSIC_API_STR_LEN - offset, "&device=%s", http_escape(c_wy_music_device_info()));
    offset += snprintf(api_str + offset, C_WY_MUSIC_API_STR_LEN - offset, "&signType=RSA_SHA256");
    offset += snprintf(api_str + offset, C_WY_MUSIC_API_STR_LEN - offset, "&timestamp=%" PRId64, timestamp);
    offset += snprintf(api_str + offset, C_WY_MUSIC_API_STR_LEN - offset, "&sign=%s", http_escape(sign));

    UTIL_LOG_I("api str [%s]", api_str);

    return api_str;

exit:
    if (api_str) util_free(api_str);
    return NULL;
}

static char *_wy_music_api_refresh(void)
{
    uint8_t state;
    int64_t expire_time;
    int64_t cur_time;
    char *access_token;
    char *refresh_token;
    
    char *api_str;
    uint8_t *app_id;            // size = 16, str_size = 32
    char biz_content[600] = { 0 };
    char *sign = NULL;       // size = 256
    uint32_t offset = 0;

    state = c_wy_music_token_state();
    if (state != WY_MUSIC_TOKEN_STATE_ACCESS && state != WY_MUSIC_TOKEN_STATE_REFRESH) {
        UTIL_LOG_D("no access token, state: %d", state);
        return NULL;
    }
    expire_time = c_wy_music_get_token_expired_time();
    cur_time = util_get_timestamp();
    UTIL_LOG_D("expire_time: %lld, cur_time: %lld", expire_time, cur_time);
    if (cur_time < expire_time && (expire_time - cur_time) > 3 * 24 * 60 * 60 * 1000) {
        UTIL_LOG_W("no fresh");
        return NULL;
    }
    access_token = (char *)c_wy_music_get_access_token();
    refresh_token = (char *)c_wy_music_get_refresh_token();
    if (access_token == NULL || refresh_token == NULL) {
        UTIL_LOG_E("no token, %p %p", access_token, refresh_token);
        return NULL;
    }

    api_str = util_malloc(C_WY_MUSIC_API_STR_LEN);
    if (api_str == NULL) {
        UTIL_LOG_E("malloc failed");
        return NULL;
    }

    app_id = c_wy_music_app_id();
    if (app_id == NULL) {
        UTIL_LOG_E("get app_id err");
        goto exit;
    }

    snprintf(biz_content, sizeof(biz_content), "{\"clientId\":\"%s\",\"refreshToken\":\"%s\"}", hex_str(app_id, WY_MUSIC_APP_ID_SIZE), refresh_token);
    sign = wy_music_sign_rsa(access_token, biz_content, cur_time);
    if (sign == NULL) {
        UTIL_LOG_E("get sign err");
        goto exit;
    }

    offset = snprintf(api_str, C_WY_MUSIC_API_STR_LEN, "%s", C_WY_MUSIC_API_TOKEN_REFRESH);
    offset += snprintf(api_str + offset, C_WY_MUSIC_API_STR_LEN - offset, "?accessToken=%s", access_token);
    offset += snprintf(api_str + offset, C_WY_MUSIC_API_STR_LEN - offset, "&appId=%s", hex_str(app_id, WY_MUSIC_APP_ID_SIZE));
    offset += snprintf(api_str + offset, C_WY_MUSIC_API_STR_LEN - offset, "&bizContent=%s", http_escape(biz_content));
    offset += snprintf(api_str + offset, C_WY_MUSIC_API_STR_LEN - offset, "&device=%s", http_escape(c_wy_music_device_info()));
    offset += snprintf(api_str + offset, C_WY_MUSIC_API_STR_LEN - offset, "&signType=RSA_SHA256");
    offset += snprintf(api_str + offset, C_WY_MUSIC_API_STR_LEN - offset, "&timestamp=%" PRId64, cur_time);
    offset += snprintf(api_str + offset, C_WY_MUSIC_API_STR_LEN - offset, "&sign=%s", http_escape(sign));

    UTIL_LOG_I("api str [%s]", api_str);

    return api_str;

exit:
    if (api_str) util_free(api_str);
    return NULL;
}

// 获取推荐歌单api
// static char *_wy_music_api_daily_playlist(void)
// {
//     char *token;
    
//     char *api_str;
//     uint8_t *app_id;            // size = 16, str_size = 32
//     int64_t timestamp;

//     char biz_content[30] = { 0 };
//     char *sign = NULL;          // size = 256
//     uint32_t offset = 0;

//     token = c_wy_music_get_token();
//     if (token == NULL) {
//         UTIL_LOG_D("no token");
//         return NULL;
//     }

//     api_str = util_malloc(C_WY_MUSIC_API_STR_LEN);
//     if (api_str == NULL) {
//         UTIL_LOG_E("malloc failed");
//         return NULL;
//     }

//     app_id = c_wy_music_app_id();
//     if (app_id == NULL) {
//         UTIL_LOG_E("get app_id err");
//         goto exit;
//     }
//     timestamp = util_get_timestamp();

//     snprintf(biz_content, sizeof(biz_content), "{\"limit\":\"10\",\"offset\":\"0\"}");
//     sign = wy_music_sign_rsa(token, biz_content, timestamp);
//     if (sign == NULL) {
//         UTIL_LOG_E("get sign err");
//         goto exit;
//     }

//     offset = snprintf(api_str, C_WY_MUSIC_API_STR_LEN, "%s", C_WY_MUSIC_API_DAILY_PLAYLIST);
//     offset += snprintf(api_str + offset, C_WY_MUSIC_API_STR_LEN - offset, "?accessToken=%s", token);
//     offset += snprintf(api_str + offset, C_WY_MUSIC_API_STR_LEN - offset, "&appId=%s", hex_str(app_id, WY_MUSIC_APP_ID_SIZE));
//     offset += snprintf(api_str + offset, C_WY_MUSIC_API_STR_LEN - offset, "&bizContent=%s", http_escape(biz_content));
//     offset += snprintf(api_str + offset, C_WY_MUSIC_API_STR_LEN - offset, "&device=%s", http_escape(c_wy_music_device_info()));
//     offset += snprintf(api_str + offset, C_WY_MUSIC_API_STR_LEN - offset, "&signType=RSA_SHA256");
//     offset += snprintf(api_str + offset, C_WY_MUSIC_API_STR_LEN - offset, "&timestamp=%" PRId64, timestamp);
//     offset += snprintf(api_str + offset, C_WY_MUSIC_API_STR_LEN - offset, "&sign=%s", http_escape(sign));

//     UTIL_LOG_I("api str [%s]", api_str);

//     return api_str;

// exit:
//     if (api_str) util_free(api_str);
//     return NULL;
// }

static char *_wy_music_gen_api_str(char *wy_music_api, char *biz_content)
{
    char *token;
    
    char *api_str;
    uint8_t *app_id;            // size = 16, str_size = 32
    int64_t timestamp;

    char *sign = NULL;          // size = 256
    uint32_t offset = 0;

    token = c_wy_music_get_token();
    if (token == NULL) {
        UTIL_LOG_D("no token");
        return NULL;
    }
    api_str = util_malloc(C_WY_MUSIC_API_STR_LEN);
    if (api_str == NULL) {
        UTIL_LOG_E("malloc failed");
        return NULL;
    }
    app_id = c_wy_music_app_id();
    if (app_id == NULL) {
        UTIL_LOG_E("get app_id err");
        goto exit;
    }
    timestamp = util_get_timestamp();

    sign = wy_music_sign_rsa(token, biz_content, timestamp);
    if (sign == NULL) {
        UTIL_LOG_E("get sign err");
        goto exit;
    }

    offset = snprintf(api_str, C_WY_MUSIC_API_STR_LEN, "%s", wy_music_api);
    offset += snprintf(api_str + offset, C_WY_MUSIC_API_STR_LEN - offset, "?accessToken=%s", token);
    offset += snprintf(api_str + offset, C_WY_MUSIC_API_STR_LEN - offset, "&appId=%s", hex_str(app_id, WY_MUSIC_APP_ID_SIZE));
    offset += snprintf(api_str + offset, C_WY_MUSIC_API_STR_LEN - offset, "&bizContent=%s", http_escape(biz_content));
    offset += snprintf(api_str + offset, C_WY_MUSIC_API_STR_LEN - offset, "&device=%s", http_escape(c_wy_music_device_info()));
    offset += snprintf(api_str + offset, C_WY_MUSIC_API_STR_LEN - offset, "&signType=RSA_SHA256");
    offset += snprintf(api_str + offset, C_WY_MUSIC_API_STR_LEN - offset, "&timestamp=%" PRId64, timestamp);
    offset += snprintf(api_str + offset, C_WY_MUSIC_API_STR_LEN - offset, "&sign=%s", http_escape(sign));

    UTIL_LOG_I("api str [%s]", api_str);

    return api_str;

exit:
    if (api_str) util_free(api_str);
    return NULL;
}

static char *_wy_music_api_daily_playlist(void)
{
    char biz_content[35] = { 0 };
    
    snprintf(biz_content, sizeof(biz_content), "{\"limit\":\"10\",\"qualityFlag\":false}");
    return _wy_music_gen_api_str(C_WY_MUSIC_API_DAILY_PLAYLIST, biz_content);
}

static char *_wy_music_api_my_collection(void)
{
    char biz_content[35] = { 0 };
    
    snprintf(biz_content, sizeof(biz_content), "{\"limit\":\"1\",\"offset\":\"0\"}");
    return _wy_music_gen_api_str(C_WY_MUSIC_API_MY_COLLECTION, biz_content);
}

static char *_wy_music_api_get_song_by_list(void)
{ 
    char biz_content[98] = { 0 };
    char *songlist = c_wy_music_get_songlist_id();

    if (songlist && songlist[0]) {
        snprintf(biz_content, sizeof(biz_content), "{\"playlistId\":\"%s\",\"limit\":\"10\",\"offset\":\"0\",\"qualityFlag\":false}", c_wy_music_get_songlist_id());
        return _wy_music_gen_api_str(C_WY_MUSIC_API_GET_SONG_BY_LIST, biz_content);
    } else {
        return NULL;
    }
}

static char *_wy_music_api_get_song_by_album(void)
{ 
    char biz_content[75] = { 0 };
    char *songlist = c_wy_music_get_songlist_id();

    if (songlist && songlist[0]) {
        snprintf(biz_content, sizeof(biz_content), "{\"albumId\":\"%s\",\"limit\":\"10\",\"offset\":\"0\"}", c_wy_music_get_album_id());
        return _wy_music_gen_api_str(C_WY_MUSIC_API_GET_SONG_BY_LIST, biz_content);
    } else {
        return NULL;
    }
}

static char *_wy_music_api_play_url(void)
{
    char biz_content[60] = { 0 };
    char *song;

    song = c_wy_music_songlist_cur_id();
    if (song) {
        snprintf(biz_content, sizeof(biz_content), "{\"songId\":\"%s\",\"bitrate\":128}",song);
        return _wy_music_gen_api_str(C_WY_MUSIC_API_PLAY_URL, biz_content);
    } else {
        return NULL;
    }
}

static char *_wy_music_api_search_by_artist(char *artist)
{
    char biz_content[200] = { 0 };
    
    snprintf(biz_content, sizeof(biz_content), "{\"keyword\":\"%s\",\"limit\":\"10\",\"offset\":\"0\"}", artist);
    return _wy_music_gen_api_str(C_WY_MUSIC_API_SEARCH_BY_ARTIST, biz_content);
}

static char *_wy_music_api_search_by_song(char *song)
{
    char biz_content[200] = { 0 };
    
    snprintf(biz_content, sizeof(biz_content), "{\"keyword\":\"%s\",\"limit\":\"10\",\"offset\":\"0\"}", song);
    return _wy_music_gen_api_str(C_WY_MUSIC_API_SEARCH_BY_SONG, biz_content);
}

static char *_wy_music_api_search_by_album(char *album)
{
    char biz_content[200] = { 0 };
    
    snprintf(biz_content, sizeof(biz_content), "{\"keyword\":\"%s\",\"limit\":\"1\",\"offset\":\"0\"}", album);
    return _wy_music_gen_api_str(C_WY_MUSIC_API_SEARCH_BY_ALBUM, biz_content);
}

static char *_wy_music_api_search_by_artist_song(c_wy_music_artist_song_t *param)
{
    char biz_content[300] = { 0 };
    
    snprintf(biz_content, sizeof(biz_content), "{\"artistName\":\"%s\",\"songName\":\"%s\",\"limit\":\"10\",\"offset\":\"0\"}", param->artist, param->song);
    return _wy_music_gen_api_str(C_WY_MUSIC_API_SEARCH_BY_ARTIST_SONG, biz_content);
}

static char *_wy_music_api_search_by_artist_album(c_wy_music_artist_album_t *param)
{
    char biz_content[300] = { 0 };
    
    snprintf(biz_content, sizeof(biz_content), "{\"artistName\":\"%s\",\"albumName\":\"%s\",\"limit\":\"1\",\"offset\":\"0\"}", param->artist, param->album);
    return _wy_music_gen_api_str(C_WY_MUSIC_API_SEARCH_BY_ARTIST_ALBUM, biz_content);
}

static char *_wy_music_api_search_by_tag(char *tag)
{
    char biz_content[200] = { 0 };
    
    snprintf(biz_content, sizeof(biz_content), "{\"tag\":\"%s\",\"limit\":\"1\",\"offset\":\"0\"}", tag);
    return _wy_music_gen_api_str(C_WY_MUSIC_API_SEARCH_BY_TAG, biz_content);
}
char *c_wy_music_get_api(uint32_t action_id, void *param)
{
    UTIL_LOG_D("action id [%d]", action_id);
    switch (action_id) {
        case WY_MUSIC_ACTION_GET_TOKEN:
            UTIL_LOG_E("sth wrong!!!");
            return NULL;
        case WY_MUSIC_ACTION_ANONYMOUS:
            return _wy_music_api_anonymous();
        case WY_MUSIC_ACTION_REFRESH_TOKEN:
            return _wy_music_api_refresh();
        case WY_MUSIC_ACTION_GET_DAILY_PLAYLIST:
            return _wy_music_api_daily_playlist();
        case WY_MUSIC_ACTION_GET_MY_COLLECTION:
            return _wy_music_api_my_collection();
        case WY_MUSIC_ACTION_GET_PLAY_URL:
            return _wy_music_api_play_url();
        case WY_MUSIC_ACTION_GET_SONG_BY_LIST:
            return _wy_music_api_get_song_by_list();
        case WY_MUSIC_ACTION_GET_SONG_BY_ALBUM:
            return _wy_music_api_get_song_by_album();
        case WY_MUSIC_ACTION_SEARCH_BY_ARTIST:
            return _wy_music_api_search_by_artist(param);
        case WY_MUSIC_ACTION_SEARCH_BY_SONG:
            return _wy_music_api_search_by_song(param);
        case WY_MUSIC_ACTION_SEARCH_BY_ALBUM:
            return _wy_music_api_search_by_album(param);
        case WY_MUSIC_ACTION_SEARCH_BY_ARTIST_SONG:
            return _wy_music_api_search_by_artist_song(param);
        case WY_MUSIC_ACTION_SEARCH_BY_ARTIST_ALBUM:
            return _wy_music_api_search_by_artist_album(param);
        case WY_MUSIC_ACTION_SEARCH_BY_TAG:
            return _wy_music_api_search_by_tag(param);
        default:
            return NULL;
    }
}
