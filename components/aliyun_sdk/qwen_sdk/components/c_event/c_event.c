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

#include "util_msg.h"
#include "c_event.h"

// 配置子模块log等级
#ifndef CONFIG_LOG_C_EVENT
#define CONFIG_LOG_C_EVENT UTIL_LOG_LV_WARN
#endif
static uint8_t _log_level = UTIL_LOG_LV_INFO;

// #define C_EVENT_TIMEOUT  (20000) // ms
#define C_EVENT_TIMEOUT  (1000) // ms

typedef struct _c_event_t {
    uint8_t group_id;
    uint8_t event;
    void* p_args;
} c_event_t;

static c_event_callback _event_cb_list[C_EVENT_GROUP_MAX];

static bool _event_match(void *p_evt1, void *p_evt2)
{
    c_event_t *event1 = p_evt1;
    c_event_t *event2 = p_evt2;

    if (event1->group_id == event2->group_id && event1->event == event2->event) {
        // UTIL_LOG_D("match (%d/%d)", event1->group_id, event1->event);
        return true;
    } else {
        // UTIL_LOG_D("no match (%d/%d) != (%d/%d)", event1->group_id, event1->event, event2->group_id, event2->event);
        return false;
    }

}

static void _event_free(void *p_evt)
{
    c_event_t *event = p_evt;

    if (event) {
        if (event->p_args) {
            // for data asyn start
            // uint8_t conn_index;
            // uint8_t event;

            // conn_index = event->event >> 6;
            // event = event->event & 0x3F;

            // if (event->group_id == UTIL_EVENT_GROUP_DATA && event == UTIL_EVENT_DATA_ASYN) {
            //     ublue_data_asyn_req_t *req = event->p_args;
            //     if (req->recv_frame) {
            //         ublue_cache_recv_frame_free(conn_index, req->recv_frame);
            //     } else {
            //         if (req->data) {
            //             util_free(req->data);
            //         }
            //     }
            // }
            // for data asyn end

            util_free(event->p_args);
        }
        util_free(event);
    }
}

static void _event_callback(void *p_evt)
{
    if (p_evt) {
        c_event_t *event = p_evt;
        c_event_callback callback = NULL;

        UTIL_LOG_D("event is (%d/%d)", event->group_id, event->event);
        if (event->group_id < C_EVENT_GROUP_MAX) {
            if (_event_cb_list[event->group_id]) {
                callback = _event_cb_list[event->group_id];
                // UTIL_LOG_D("cb is %08p", callback);
                callback(event->event, event->p_args);
                UTIL_LOG_D("cb done");
            } else {
                UTIL_LOG_E("group[%d] cb is null", event->group_id);
            }
        } else {
            UTIL_LOG_E("group[%d] err", event->group_id);
        }

        util_free(p_evt);
    }
}

// static int32_t _msg_timeout_callback(int32_t timeout)
// {
//     UTIL_LOG_D("");
//     return timeout;
// }

int32_t c_event_init(void)
{
    int32_t err;

    err = util_msg_init(C_EVENT_TIMEOUT);

    if (err) {
        UTIL_LOG_E("failed");
        return -UTIL_ERR_INIT_FAIL;
    }

    util_msg_register_match_func(_event_match);
    util_msg_register_free_func(_event_free);
    util_msg_register_callback(_event_callback);
    // util_msg_register_timeout_callback(_msg_timeout_callback);

    UTIL_LOG_D("done");

    return UTIL_SUCCESS;
}

int32_t c_event_register(uint8_t group_id, c_event_callback callback)
{
    if (group_id >= C_EVENT_GROUP_MAX) {
        return -UTIL_ERR_INVALID_PARAM;
    }

    _event_cb_list[group_id] = callback;

    return UTIL_SUCCESS;
}

int32_t c_event_unregister(uint8_t group_id)
{
    if (group_id >= C_EVENT_GROUP_MAX) {
        return -UTIL_ERR_INVALID_PARAM;
    }

    _event_cb_list[group_id] = NULL;

    return UTIL_SUCCESS;
}

int32_t c_event_post(uint8_t group_id, uint8_t event, void *p_args)
{
    return c_event_post_delay(group_id, event, p_args, 0);
}

int32_t c_event_post_delay(uint8_t group_id, uint8_t event, void *p_args, int32_t timeout)
{
    int32_t err;
    c_event_t *msg = NULL;
    
    // UTIL_LOG_D("start %d %d", group_id, event);
    msg = util_malloc(sizeof(c_event_t));
    if (msg == NULL) {
        UTIL_LOG_E("no memory");
        return -UTIL_ERR_NO_MEMORY;
    }

    msg->group_id = group_id;
    msg->event = event;
    msg->p_args = p_args;

    err = util_msg_queue_post_delayed(msg, timeout);
    if (err) {
        util_free(msg);
        return -UTIL_ERR_UNEXPECT;
    }

    return UTIL_SUCCESS;
}

int32_t c_event_update(uint8_t group_id, uint8_t event, void *p_args)
{
    return c_event_update_delay(group_id, event, p_args, 0);
}

int32_t c_event_update_delay(uint8_t group_id, uint8_t event, void *p_args, int32_t timeout)
{
    int32_t err;
    c_event_t *msg = NULL;
    
    // UTIL_LOG_D("start %d %d", group_id, event);
    msg = util_malloc(sizeof(c_event_t));
    if (msg == NULL) {
        UTIL_LOG_E("no memory");
        return -UTIL_ERR_NO_MEMORY;
    }

    msg->group_id = group_id;
    msg->event = event;
    msg->p_args = p_args;

    err = util_msg_queue_update_delayed(msg, timeout);
    if (err) {
        util_free(msg);
        return -UTIL_ERR_UNEXPECT;
    }

    return UTIL_SUCCESS;
}

int32_t c_event_remove(uint8_t group_id, uint8_t event)
{
    c_event_t msg;
    int32_t err;

    msg.group_id = group_id;
    msg.event = event;

    err = util_msg_queue_post_remove(&msg);
    if (err) {
        return -UTIL_ERR_FAIL;
    }

    return UTIL_SUCCESS;
}

/*
 * sch test func
 */
#define TEST_USER_SCH_REQ0     0
#define TEST_USER_SCH_REQ1     1
#define TEST_USER_SYNC_TIME    1000

static void _user_callback(uint8_t event, void *pMsg)
{
    UTIL_LOG_D("event %d %p", event, pMsg);

    switch (event) {
    case TEST_USER_SCH_REQ0:
        {
            // sync_proc();
            UTIL_LOG_D("call %d in 500ms", event);
            c_event_post_delay(C_EVENT_GROUP_USER, TEST_USER_SCH_REQ0, NULL, 500);
        }
        break;
    case TEST_USER_SCH_REQ1:
        {
            // sync_proc();
            UTIL_LOG_D("call %d in 200ms", event);
            c_event_post_delay(C_EVENT_GROUP_USER, TEST_USER_SCH_REQ1, NULL, 200);
        }
        break;
    }
}

void c_event_test(void)
{
    UTIL_LOG_D("start");
    c_event_init();

    c_event_register(C_EVENT_GROUP_USER, _user_callback);
    c_event_post_delay(C_EVENT_GROUP_USER, TEST_USER_SCH_REQ0, NULL, TEST_USER_SYNC_TIME);
    c_event_post_delay(C_EVENT_GROUP_USER, TEST_USER_SCH_REQ1, NULL, TEST_USER_SYNC_TIME);

    UTIL_LOG_D("end");
}
