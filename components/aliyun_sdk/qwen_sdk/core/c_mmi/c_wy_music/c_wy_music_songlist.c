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

// #include "mbedtls/entropy.h"
// #include "mbedtls/ctr_drbg.h"
// #include "mbedtls/rsa.h"

#include "c_utils.h"
#include "c_wy_music.h"

static uint8_t _log_level = UTIL_LOG_LV_DEFAULT;

enum {
    LIST_ID_TYPE_NONE,
    LIST_ID_TYPE_SONGLIST,
    LIST_ID_TYPE_ALBUMLIST,
};

typedef struct _wy_music_song_info_t {
    void *user_data;
    char song_id[];
} wy_music_song_info_t;

typedef struct _wy_music_songlist_t {
    util_list_t *list;
    int32_t  cur_index;
    char temp_list_id[33];
    uint8_t list_id_type;
} wy_music_songlist_t;

static wy_music_songlist_t _songlist = { 0 };
int32_t c_wy_music_songlist_init(void)
{
    if (_songlist.list == NULL) {
        _songlist.list = util_list_init(LIST_MAX_COUNT);
        if (_songlist.list == NULL) {
            return UTIL_ERR_NO_MEMORY;
        }
        _songlist.cur_index = 0;
    } else {
        c_wy_music_songlist_clear();
    }

    return UTIL_SUCCESS;
}

int32_t c_wy_music_songlist_deinit(void)
{
    if (_songlist.list) {
        c_wy_music_songlist_clear();
        util_list_destroy(_songlist.list);
        _songlist.cur_index = 0;
    }

    return UTIL_SUCCESS;
}

// 该函数为song_id申请内存空间
int32_t c_wy_music_songlist_add(char *song_id, void *user_data)
{
    wy_music_song_info_t *song_info;

    if (_songlist.list == NULL) {
        UTIL_LOG_E("songlist is NULL");
        return UTIL_ERR_NO_INIT;
    }
    if (song_id == NULL) {
        UTIL_LOG_E("song_id is NULL");
        return UTIL_ERR_INVALID_PARAM;
    }

    song_info = util_malloc(sizeof(wy_music_song_info_t) + strlen(song_id) + 1);
    if (song_info == NULL) {
        UTIL_LOG_E("malloc failed");
        return UTIL_ERR_NO_MEMORY;
    }
    song_info->user_data = user_data;
    memcpy(song_info->song_id, song_id, strlen(song_id) + 1);
    UTIL_LOG_I("add song_id[%d] [%s]", _songlist.list->node_count, song_info->song_id);

    return util_list_add(_songlist.list, song_info);
}

int32_t c_wy_music_songlist_clear(void)
{
    wy_music_song_info_t *song_info;

    if (_songlist.list == NULL) {
        UTIL_LOG_E("songlist is NULL");
        return UTIL_ERR_NO_INIT;
    }

    while (_songlist.list->head) {
        song_info = _songlist.list->head->data;
        util_free(song_info->user_data);
        util_free(song_info);
        util_list_remove(_songlist.list, song_info);
    }

    return UTIL_SUCCESS;
}

// uint8_t c_wy_music_songlist_cur_index(void);
char *c_wy_music_songlist_cur_id(void)
{
    util_list_node_t *node;
    wy_music_song_info_t *song_info;

    if (_songlist.list == NULL) {
        UTIL_LOG_E("songlist is NULL");
        return NULL;
    }

    node = util_list_get_node_by_index(_songlist.list, _songlist.cur_index);
    if (node && node->data) {
        song_info = node->data;
        return song_info->song_id;
    }

    return NULL;
}

char *c_wy_music_songlist_next_id(void)
{
    if (_songlist.list == NULL) {
        UTIL_LOG_E("songlist is NULL");
        return NULL;
    }

    _songlist.cur_index += 1;
    if (_songlist.cur_index >= _songlist.list->node_count) {
        _songlist.cur_index = 0;
    }

    return c_wy_music_songlist_cur_id();
}

char *c_wy_music_songlist_prev_id(void)
{
    if (_songlist.list == NULL || _songlist.list->node_count) {
        UTIL_LOG_E("songlist is NULL or empty");
        return NULL;
    }

    if (_songlist.cur_index == 0 && _songlist.list->node_count) {
        _songlist.cur_index = _songlist.list->node_count - 1;
    } else {
        _songlist.cur_index -= 1;
    }

    return c_wy_music_songlist_cur_id();
}

int32_t c_wy_music_list_id_clear(void)
{
    memset(_songlist.temp_list_id, 0, sizeof(_songlist.temp_list_id));
    return UTIL_SUCCESS;
}

int32_t c_wy_music_set_songlist_id(char *id)
{
    _songlist.list_id_type = LIST_ID_TYPE_SONGLIST;
    memcpy(_songlist.temp_list_id, id, min(strlen(id) + 1, sizeof(_songlist.temp_list_id)));
    return UTIL_SUCCESS;
}

char *c_wy_music_get_songlist_id(void)
{
    if ( _songlist.list_id_type == LIST_ID_TYPE_SONGLIST) {
        return _songlist.temp_list_id;
    } else {
        return NULL;
    }
}

int32_t c_wy_music_set_album_id(char *id)
{
    _songlist.list_id_type = LIST_ID_TYPE_ALBUMLIST;
    memcpy(_songlist.temp_list_id, id, min(strlen(id) + 1, sizeof(_songlist.temp_list_id)));
    return UTIL_SUCCESS;
}

char *c_wy_music_get_album_id(void)
{
    if ( _songlist.list_id_type == LIST_ID_TYPE_ALBUMLIST) {
        return _songlist.temp_list_id;
    } else {
        return NULL;
    }
}
