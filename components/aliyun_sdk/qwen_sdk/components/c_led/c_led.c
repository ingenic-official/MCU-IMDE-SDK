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
#include "c_led.h"

#define DEFAULT_BRIGHTNESS 255

enum {
    LED_TYPE_NONE = 0,    // 未注册
    LED_TYPE_SINGLE,      // 单色LED
    LED_TYPE_RGB,         // RGB LED
};

typedef struct {
    uint8_t _led_type;
    uint8_t is_registered;
    void * _led_status; // 指向 _led_status_t 或 _rgb_led_status_t
} _led_info_t;

typedef struct {
    uint8_t is_on;
    uint32_t hal_pin;
    uint8_t brightness;
} _led_status_t;

typedef struct{
        // RGB LEDs
    _led_status_t red;
    _led_status_t green;
    _led_status_t blue;
}_rgb_led_status_t;

static uint8_t _log_level = UTIL_LOG_LV_DEFAULT;

static _led_info_t _leds[C_LED_MAX] = {0}; // 主句柄数组

//辅助函数
static _led_info_t* _get_led_info(uint8_t led_id) {
    if (led_id >= C_LED_MAX) {
        UTIL_LOG_E("Invalid led_id: %d", led_id);
        return NULL;
    }
    _led_info_t* led_info = &_leds[led_id];
    if (!led_info->is_registered) {
        UTIL_LOG_E("LED %d is not registered", led_id);
        return NULL;
    }
    return led_info;
}

static int32_t _set_single_led_brightness(_led_status_t *status, uint8_t brightness) {
    if (status == NULL) 
    {
        UTIL_LOG_E("Invalid status pointer");
        return UTIL_ERR_INVALID_PARAM;
    }

    if(hal_led_set_brightness(status->hal_pin, brightness) != UTIL_SUCCESS)
    {
        UTIL_LOG_E("hal_led_set_brightness failed for pin %lu", status->hal_pin);
        return UTIL_ERR_FAIL;
    }
    status->brightness = brightness;
    status->is_on = (brightness > 0);

    return UTIL_SUCCESS;
}


//外部接口
// 注册灯
int32_t c_led_register(uint8_t led_id, uint32_t led_pin) {
    if (led_id >= C_LED_MAX) {
        UTIL_LOG_E("invalid led_id: %d", led_id);
        return UTIL_ERR_INVALID_PARAM;
    }

    if (_leds[led_id].is_registered) {
        UTIL_LOG_E("led_id %d is already registered", led_id);
        return UTIL_ERR_FAIL; 
    }

    if (hal_led_register(led_pin) != UTIL_SUCCESS) {
        UTIL_LOG_E("hal_led_register failed for pin %lu", led_pin);
        return UTIL_ERR_INIT_FAIL;
    }

    _led_status_t* status = (_led_status_t*)malloc(sizeof(_led_status_t));
    if (status == NULL) {
        UTIL_LOG_E("malloc for _led_status_t failed");
        return UTIL_ERR_FAIL;
    }
    memset(status, 0, sizeof(_led_status_t));

    status->hal_pin = led_pin;
    status->is_on = 0;
    status->brightness = 0;

    _leds[led_id]._led_type = LED_TYPE_SINGLE;
    _leds[led_id]._led_status = status;
    _leds[led_id].is_registered = 1;

    UTIL_LOG_I("LED %d (single) registered on pin %lu", led_id, led_pin);
    return UTIL_SUCCESS;
}

// 注册RGB灯
int32_t c_led_rgb_register(uint8_t led_id, uint32_t red_pin, uint32_t green_pin, uint32_t blue_pin) {
    if (led_id >= C_LED_MAX) {
        UTIL_LOG_E("invalid led_id: %d", led_id);
        return UTIL_ERR_INVALID_PARAM;
    }

    if (_leds[led_id].is_registered) {
        UTIL_LOG_E("led_id %d is already registered", led_id);
        return UTIL_ERR_FAIL;
    }

    if (hal_led_register(red_pin) != UTIL_SUCCESS ||
        hal_led_register(green_pin) != UTIL_SUCCESS ||
        hal_led_register(blue_pin) != UTIL_SUCCESS) {
        UTIL_LOG_E("hal_led_register for RGB pins failed");
        return UTIL_ERR_INIT_FAIL;
    }

    _rgb_led_status_t* rgb_status = (_rgb_led_status_t*)malloc(sizeof(_rgb_led_status_t));
    if (rgb_status == NULL) {
        UTIL_LOG_E("malloc for _rgb_led_status_t failed");
        return UTIL_ERR_FAIL;
    }
    
    rgb_status->red   = (_led_status_t){.is_on = 0, .hal_pin = red_pin,   .brightness = 0};
    rgb_status->green = (_led_status_t){.is_on = 0, .hal_pin = green_pin, .brightness = 0};
    rgb_status->blue  = (_led_status_t){.is_on = 0, .hal_pin = blue_pin,  .brightness = 0};


    _leds[led_id]._led_type = LED_TYPE_RGB;
    _leds[led_id]._led_status = rgb_status;

    _leds[led_id].is_registered = 1;

    UTIL_LOG_I("LED %d (RGB) registered on pins R:%lu G:%lu B:%lu", led_id, red_pin, green_pin, blue_pin);
    return UTIL_SUCCESS;
}

// 注销灯，释放资源
int32_t c_led_unregister(uint8_t led_id) {

    _led_info_t* led_info = _get_led_info(led_id);
    if (led_info == NULL) {
        UTIL_LOG_E("LED %d can not get info", led_id);
        return UTIL_ERR_NOT_FOUND;
    }

    c_led_off(led_id);

    if (led_info->_led_status != NULL) {
        free(led_info->_led_status);
    }
    
    // ** MODIFIED: 完全重置主句柄状态 **
    led_info->_led_status = NULL;
    led_info->_led_type = LED_TYPE_NONE;
    led_info->is_registered = 0;
    
    UTIL_LOG_I("LED %d unregistered", led_id);
    return UTIL_SUCCESS;
}

// 指定开灯
int32_t c_led_on(uint8_t led_id) {

    _led_info_t* led_info = _get_led_info(led_id);
    if (led_info == NULL) {
        UTIL_LOG_E("LED %d can not get info", led_id);
        return UTIL_ERR_NOT_FOUND;
    }

    int32_t ret = UTIL_SUCCESS;

    if (led_info->_led_type == LED_TYPE_SINGLE) {
        _led_status_t* status = (_led_status_t*)led_info->_led_status;
        ret = _set_single_led_brightness(status, DEFAULT_BRIGHTNESS);
    } else if (led_info->_led_type == LED_TYPE_RGB) {
        _rgb_led_status_t* rgb_status = (_rgb_led_status_t*)led_info->_led_status;
        ret = _set_single_led_brightness(&rgb_status->red, DEFAULT_BRIGHTNESS);
        if (ret != UTIL_SUCCESS) return ret;
        ret = _set_single_led_brightness(&rgb_status->green, DEFAULT_BRIGHTNESS);
        if (ret != UTIL_SUCCESS) return ret;
        ret = _set_single_led_brightness(&rgb_status->blue, DEFAULT_BRIGHTNESS);
    }

    return ret;
}

// 指定关灯
int32_t c_led_off(uint8_t led_id) {
    // ** INFO: _get_led_info 已经检查了 is_registered **
    _led_info_t* led_info = _get_led_info(led_id);
    if (led_info == NULL) {
        UTIL_LOG_E("LED %d can not get info", led_id);
        return UTIL_ERR_NOT_FOUND;
    }

    int32_t ret = UTIL_SUCCESS;

    if (led_info->_led_type == LED_TYPE_SINGLE) {
        _led_status_t* status = (_led_status_t*)led_info->_led_status;
        ret = _set_single_led_brightness(status, 0);
    } else if (led_info->_led_type == LED_TYPE_RGB) {
        _rgb_led_status_t* rgb_status = (_rgb_led_status_t*)led_info->_led_status;
        ret = _set_single_led_brightness(&rgb_status->red, 0);
        if (ret != UTIL_SUCCESS) return ret;
        ret = _set_single_led_brightness(&rgb_status->green, 0);
        if (ret != UTIL_SUCCESS) return ret;
        ret = _set_single_led_brightness(&rgb_status->blue, 0);
    }

    return ret;
}

// 设置亮度
int32_t c_led_set_brightness(uint8_t led_id, uint8_t brightness) {

    _led_info_t* led_info = _get_led_info(led_id);
    if (led_info == NULL) {
        UTIL_LOG_E("LED %d can not get info", led_id);
        return UTIL_ERR_NOT_FOUND;
    }

    int32_t ret = UTIL_SUCCESS;

    if (led_info->_led_type == LED_TYPE_SINGLE) {
        _led_status_t* status = (_led_status_t*)led_info->_led_status;
        if (!status->is_on) {
            UTIL_LOG_E("LED %d is off, cannot set brightness. Turn it on first.", led_id);
            return UTIL_ERR_FAIL;
        }
        ret = _set_single_led_brightness(status, brightness);
    } else if (led_info->_led_type == LED_TYPE_RGB) {
        _rgb_led_status_t* rgb_status = (_rgb_led_status_t*)led_info->_led_status;
        if (!rgb_status->red.is_on && !rgb_status->green.is_on && !rgb_status->blue.is_on) {
            UTIL_LOG_E("RGB LED %d is off, cannot set brightness. Turn it on first.", led_id);
            return UTIL_ERR_FAIL;
        }
        ret = _set_single_led_brightness(&rgb_status->red, brightness);
        if (ret != UTIL_SUCCESS) return ret;
        ret = _set_single_led_brightness(&rgb_status->green, brightness);
        if (ret != UTIL_SUCCESS) return ret;
        ret = _set_single_led_brightness(&rgb_status->blue, brightness);
    }

    return ret;
}

// 设置颜色
int32_t c_led_set_rgb(uint8_t led_id, uint8_t r, uint8_t g, uint8_t b) {

    _led_info_t* led_info = _get_led_info(led_id);
    if (led_info == NULL) {
        return UTIL_ERR_NOT_FOUND;
        UTIL_LOG_E("LED %d can not get info", led_id);
    }

    if (led_info->_led_type != LED_TYPE_RGB) {
        UTIL_LOG_E("LED %d is not an RGB LED", led_id);
        return UTIL_ERR_FAIL; 
    }

    _rgb_led_status_t* rgb_status = (_rgb_led_status_t*)led_info->_led_status;
    int32_t ret = UTIL_SUCCESS;

    ret = _set_single_led_brightness(&rgb_status->red, r);
    if (ret != UTIL_SUCCESS) return ret;

    ret = _set_single_led_brightness(&rgb_status->green, g);
    if (ret != UTIL_SUCCESS) return ret;

    ret = _set_single_led_brightness(&rgb_status->blue, b);
    return ret;
}