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

#include "c_button.h"
#include "c_event.h"

// 配置子模块log等级
static uint8_t _log_level = UTIL_LOG_LV_INFO;

#define C_BUTTON_ID_OFFSET      (4)

typedef struct _c_button_cb_t {
    c_button_down_func func_down;
    c_button_up_func func_up;
    c_button_click_func func_click;
    c_button_longpress_func func_longpress;
} c_button_cb_t;

typedef struct _c_button_detail_t {
    uint32_t last_down_time;
    uint32_t last_up_time;
    uint32_t down_time;
    int8_t last_event;
    int8_t repeat_count;
} c_button_detail_t;

typedef struct _c_button_info_t {
    uint8_t inited;
    uint32_t time_debounce;
    uint32_t time_click;
    uint32_t time_longpress;
    uint32_t time_repeat;
    uint32_t pin[C_BUTTON_COUNT];
    c_button_cb_t func[C_BUTTON_COUNT];
    c_button_detail_t detail[C_BUTTON_COUNT];
} c_button_info_t;

// static c_button_cb_t _button_func[C_BUTTON_COUNT];
static c_button_info_t _button_info = {
    .inited = 0,
    .time_debounce = C_BUTTON_DEFAULT_TIME_DEBOUNCE,
    .time_click = C_BUTTON_DEFAULT_TIME_CLICK,
    .time_longpress = C_BUTTON_DEFAULT_TIME_LONG_PRESS,
    .time_repeat = C_BUTTON_DEFAULT_TIME_REPEAT,
    .pin = {BUTTON_PIN_INVALID, BUTTON_PIN_INVALID, BUTTON_PIN_INVALID, BUTTON_PIN_INVALID},
    .func = { {0} },
};

static int32_t _button_event_post(uint8_t button_id, uint8_t event, void *p_args)
{
    event |= button_id << C_BUTTON_ID_OFFSET;
    return c_event_post(C_EVENT_GROUP_BUTTON, event, p_args);
}

static int32_t _button_event_post_delay(uint8_t button_id, uint8_t event, void *p_args, int32_t timeout)
{
    event |= button_id << C_BUTTON_ID_OFFSET;
    return c_event_post_delay(C_EVENT_GROUP_BUTTON, event, p_args, timeout);
}

static int32_t _button_event_remove(uint8_t button_id, uint8_t event)
{
    event |= button_id << C_BUTTON_ID_OFFSET;
    return c_event_remove(C_EVENT_GROUP_BUTTON, event);
}

static int32_t _button_event_clean(uint8_t button_id)
{
    _button_event_remove(button_id, C_BUTTON_GPIO_DOWN);
    // _button_event_remove(button_id, C_BUTTON_GPIO_UP);
    _button_event_remove(button_id, C_BUTTON_EVENT_DOWN);
    _button_event_remove(button_id, C_BUTTON_EVENT_UP);
    _button_event_remove(button_id, C_BUTTON_EVENT_CLICK);
    _button_event_remove(button_id, C_BUTTON_EVENT_LONGPRESS);

    return UTIL_SUCCESS;
}

int32_t c_button_irq_handle(uint8_t button_id, uint8_t gpio)
{
    uint32_t *time;

    time = util_malloc(sizeof(uint32_t));
    if (time == NULL) {
        // UTIL_LOG_E("no mem");
        return UTIL_ERR_NO_MEMORY;
    }

    // 这里如果会在中断中调用，不可直接push到event task，需要做一个缓冲队列，push event task的时候会有mutex锁
    *time = util_now_ms();
    if (gpio == C_BUTTON_GPIO_HIGH) {
        UTIL_LOG_D("post high");
        _button_event_post(button_id, C_BUTTON_GPIO_UP, time);
    } else {
        UTIL_LOG_D("post low");
        _button_event_post(button_id, C_BUTTON_GPIO_DOWN, time);
    }

    return UTIL_SUCCESS;
}

static void _button_event_callback(uint8_t event, void *p_args)
{
    uint8_t button_id;
    c_button_detail_t *detail;

    button_id = event >> C_BUTTON_ID_OFFSET;
    event &= (0xff >> C_BUTTON_ID_OFFSET);
    detail = &_button_info.detail[button_id];

    // UTIL_LOG_D("button_id %d, event %d", button_id, event);

    switch (event) {
        case C_BUTTON_GPIO_DOWN:
        {
            uint32_t *time = p_args;
            _button_event_clean(button_id);

            switch (detail->last_event)
            {
                case C_BUTTON_GPIO_UP:
                case C_BUTTON_EVENT_UP:
                    break;
                default:
                    UTIL_LOG_D("lost up, %d",detail->last_event);
                    // set event to last
                    if (detail->last_event == C_BUTTON_EVENT_CLICK || detail->last_event == C_BUTTON_EVENT_DOWN) {
                        event = detail->last_event;
                    }
                    break;
            }
            
            detail->down_time = *time;
            // post already
            if (event != detail->last_event) {
                _button_event_post_delay(button_id, C_BUTTON_EVENT_DOWN, NULL, _button_info.time_debounce);
            }
            UTIL_LOG_D(">>gpio down");

            break;
        }
        case C_BUTTON_GPIO_UP:
        {
            uint32_t *time = p_args;
            _button_event_clean(button_id);
            detail->last_down_time =detail->down_time;
            detail->last_up_time = *time;
            detail->down_time = 0;
            switch (detail->last_event) {
                 case C_BUTTON_EVENT_DOWN:
                    _button_event_callback((button_id << C_BUTTON_ID_OFFSET) | C_BUTTON_EVENT_CLICK, NULL);
                    _button_event_callback((button_id << C_BUTTON_ID_OFFSET) | C_BUTTON_EVENT_UP, NULL);
                    break;
                 case C_BUTTON_EVENT_LONGPRESS:
                 case C_BUTTON_EVENT_CLICK:
                    _button_event_callback((button_id << C_BUTTON_ID_OFFSET) | C_BUTTON_EVENT_UP, NULL);
                    break;
                default:
                    UTIL_LOG_D("last evt %d", detail->last_event);
                    break;
            }

            UTIL_LOG_D(">>gpio up");

            break;
        }
        case C_BUTTON_EVENT_DOWN:   // 该事件由gpio down驱动，在debounce时间后触发
        {
            if (detail->down_time - detail->last_up_time < _button_info.time_repeat) {
                switch (detail->last_event) {
                    case C_BUTTON_EVENT_LONGPRESS:
                        detail->repeat_count = 0;
                        break;
                    default:
                        detail->repeat_count++;
                        break;
                }
            } else {
                detail->repeat_count = 0;
            }
            // UTIL_LOG_D("key %d down, repeat_count %d", button_id, _button_info[button_id].repeat_count);
            _button_event_post_delay(button_id, C_BUTTON_EVENT_CLICK, NULL, _button_info.time_click);
            _button_event_post_delay(button_id, C_BUTTON_EVENT_LONGPRESS, NULL, _button_info.time_longpress);

            if (_button_info.func[button_id].func_down) {
                _button_info.func[button_id].func_down(detail->repeat_count);
            }
            break;
        }
        case C_BUTTON_EVENT_UP:
        {
            UTIL_LOG_D("key %d up, repeat_count %d", button_id, detail->repeat_count);
            UTIL_LOG_D("func_up %p", _button_info.func[button_id].func_up);
            if (_button_info.func[button_id].func_up) {
                _button_info.func[button_id].func_up();
            }
            break;
        }
        case C_BUTTON_EVENT_CLICK:
        {
            UTIL_LOG_D("key %d click, repeat_count %d", button_id, detail->repeat_count);
            UTIL_LOG_D("func_click %p", _button_info.func[button_id].func_click);
            if (_button_info.func[button_id].func_click) {
                _button_info.func[button_id].func_click(detail->repeat_count);
            }
            break;
        }
        case C_BUTTON_EVENT_LONGPRESS:
        {
            detail->repeat_count = 0;
            UTIL_LOG_D("key %d longpress", button_id);

            if (_button_info.func[button_id].func_longpress) {
                _button_info.func[button_id].func_longpress();
            }
            break;
        }
        default:
        {
            break;
        }
    }
    detail->last_event = event;
    // UTIL_LOG_D("button_id %d, last_event %d", button_id, detail->last_event);

    if (p_args) {
        util_free(p_args);
    }
}

int32_t c_button_set_debounce_time(uint32_t time_ms)
{
    if (time_ms) {
        _button_info.time_debounce = time_ms;
    }

    UTIL_LOG_D("debounce time %d ms", _button_info.time_debounce);
    return UTIL_SUCCESS;
}

int32_t c_button_set_click_time(uint32_t time_ms)
{
    if (time_ms) {
        _button_info.time_click = time_ms;
    }

    UTIL_LOG_D("click time %d ms", _button_info.time_click);
    return UTIL_SUCCESS;
}

int32_t c_button_set_longpress_time(uint32_t time_ms)
{
    if (time_ms) {
        _button_info.time_longpress = time_ms;
    }

    UTIL_LOG_D("longpress time %d ms", _button_info.time_longpress);
    return UTIL_SUCCESS;
}

int32_t c_button_set_repeat_time(uint32_t time_ms)
{
    if (time_ms) {
        _button_info.time_repeat = time_ms;
    }

    UTIL_LOG_D("longpress time %d ms", _button_info.time_repeat);
    return UTIL_SUCCESS;
}

int32_t c_button_init_pin(uint8_t button_id, uint32_t button_pin)
{
    if (button_id >= C_BUTTON_COUNT) {
        UTIL_LOG_E("button_id %d err", button_id);
        return UTIL_ERR_INVALID_PARAM;
    }

    memset(&_button_info.func[button_id], 0, sizeof(c_button_cb_t));
    memset(&_button_info.detail[button_id], 0, sizeof(c_button_detail_t));
    _button_info.detail[button_id].last_event = C_BUTTON_EVENT_UP;
    _button_info.pin[button_id] = button_pin;

    hal_c_button_init(button_id, button_pin);

    if (_button_info.inited == 0) {
        c_event_init();
        c_event_register(C_EVENT_GROUP_BUTTON, _button_event_callback);
        _button_info.inited = 1;
    }

    return UTIL_SUCCESS;
}

static int32_t _button_check(uint8_t button_id, uint32_t pin)
{
    if (button_id >= C_BUTTON_COUNT) {
        UTIL_LOG_E("button_id err [%d]", button_id);
        return UTIL_ERR_INVALID_PARAM;
    }

    if (pin == BUTTON_PIN_INVALID) {
        UTIL_LOG_E("pin err [%d]", pin);
        return UTIL_ERR_INVALID_PARAM;
    }

    return UTIL_SUCCESS;
}

int32_t c_button_register_func_down(uint8_t button_id, c_button_down_func func)
{
    int32_t err;

    err = _button_check(button_id, _button_info.pin[button_id]);
    if (err) {
        return err;
    }

    _button_info.func[button_id].func_down = func;

    return UTIL_SUCCESS;
}

int32_t c_button_register_func_up(uint8_t button_id, c_button_up_func func)
{
    int32_t err;

    err = _button_check(button_id, _button_info.pin[button_id]);
    if (err) {
        return err;
    }

    _button_info.func[button_id].func_up = func;

    return UTIL_SUCCESS;
}

int32_t c_button_register_func_click(uint8_t button_id, c_button_click_func func)
{
    int32_t err;

    err = _button_check(button_id, _button_info.pin[button_id]);
    if (err) {
        return err;
    }

    _button_info.func[button_id].func_click = func;

    return UTIL_SUCCESS;
}

int32_t c_button_register_func_longpress(uint8_t button_id, c_button_longpress_func func)
{
    int32_t err;

    err = _button_check(button_id, _button_info.pin[button_id]);
    if (err) {
        return err;
    }

    _button_info.func[button_id].func_longpress = func;

    return UTIL_SUCCESS;
}
