/*
 * Copyright 2025 Alibaba Group Holding Ltd.

 * Licensed under the Apache License, Version 2.0 (the "License");
 * you may not use this file except in compliance with the License.
 * You may obtain a copy of the License at

 *     http: *www.apache.org/licenses/LICENSE-2.0

 * Unless required by applicable law or agreed to in writing, software
 * distributed under the License is distributed on an "AS IS" BASIS,
 * WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
 * See the License for the specific language governing permissions and
 * limitations under the License.
 */
#include "hal_player.h"
#include "c_player.h"

static uint8_t _log_level = UTIL_LOG_LV_DEFAULT;

// typedef struct _player_info_t {
//     uint8_t player_work;
// } player_info_t;

// static player_info_t _player_info = { 0 };

// int32_t c_player_init(void)
// {
//     int32_t err;

//     err = hal_player_init();
//     if (err) {
//         UTIL_LOG_E("player init failed");
//         return err;
//     }
//     UTIL_LOG_D("done");

//     return UTIL_SUCCESS;
// }

// int32_t c_player_deinit(void)
// {
//     hal_player_deinit();

//     return UTIL_SUCCESS;
// }

int32_t c_player_start(void)
{
    // UTIL_LOG_I("player_work %d", _player_info.player_work);

    if (!c_player_is_work()) {
        hal_player_start();
        UTIL_LOG_I("done");
    }

    return UTIL_SUCCESS;
}

int32_t c_player_stop(void)
{
    if (c_player_is_work()) {
        hal_player_stop();
        UTIL_LOG_I("done");
    }

    return UTIL_SUCCESS;
}

uint8_t c_player_is_work(void)
{
    return hal_player_is_work();
}
