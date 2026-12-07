/*
 * Copyright C 2024 Alibaba Group Holding Ltd.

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

#ifndef _C_EVENT_H_
#define _C_EVENT_H_

#include "c_utils.h"

enum {
    C_EVENT_GROUP_BUTTON,
    C_EVENT_GROUP_RECORD,
    C_EVENT_GROUP_AI,
    C_EVENT_GROUP_USER,

    C_EVENT_GROUP_MAX,
};

// #define UBLUE_MSG_MAX_MSG           0x100
// #define UBLUE_MSG_MSG_TIMOUT        0xFFFFFFFF

int32_t c_event_init(void);

typedef void (*c_event_callback)(uint8_t event, void *p_args);
int32_t c_event_register(uint8_t group_id, c_event_callback callback);
int32_t c_event_unregister(uint8_t group_id);

int32_t c_event_post(uint8_t group_id, uint8_t event, void *p_args);
int32_t c_event_post_delay(uint8_t group_id, uint8_t event, void *p_args, int32_t timeout);
int32_t c_event_update(uint8_t group_id, uint8_t event, void *p_args);
int32_t c_event_update_delay(uint8_t group_id, uint8_t event, void *p_args, int32_t timeout);
int32_t c_event_remove(uint8_t group_id, uint8_t event);

#endif

