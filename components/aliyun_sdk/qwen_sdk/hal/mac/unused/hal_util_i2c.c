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

#include <nrfx_twim.h>

#include "c_utils.h"
#include "hal_util_i2c.h"

static uint8_t _log_level = UTIL_LOG_LV_NONE;

#define TWIM_INST_IDX       0

// 定义I2C引脚
#define TWIM_SDA_PIN        18    // SDA 引脚
#define TWIM_SCL_PIN        19    // SCL 引脚

#define TWIM_SEM_TIMEOUT    10
#define TWIM_SEM_MAX_COUNT  (1)
#define TWIM_SEM_INIT_COUNT (1)
#define TWIM_MUTEX_TIMEOUT  100

// TWIM实例句柄
static nrfx_twim_t _twim_instance = NRFX_TWIM_INSTANCE(TWIM_INST_IDX);
static util_sem_t *_twi_sem = NULL;

static i2c_trans_cb _trans_cb = NULL;
static void _twim_event_handler(nrfx_twim_evt_t const *p_event, void *p_context)
{
    // 这里处理事件，比如传输完成、错误等
    switch (p_event->type) {
        case NRFX_TWIM_EVT_DONE:         ///< Transfer completed event.
            if (_trans_cb) {
                // UTIL_LOG_D("NRFX_TWIM_EVT_DONE %p", p_event->xfer_desc.p_secondary_buf);
                _trans_cb(p_event->xfer_desc.p_secondary_buf, p_event->xfer_desc.secondary_length);
            }
            break;
        case NRFX_TWIM_EVT_ADDRESS_NACK: ///< Error event: NACK received after sending the address.
        case NRFX_TWIM_EVT_DATA_NACK:    ///< Error event: NACK received after sending a data byte.
        case NRFX_TWIM_EVT_OVERRUN:      ///< Error event: The unread data is replaced by new data.
        case NRFX_TWIM_EVT_BUS_ERROR:     ///< Error event: An unexpected transition occurred on the bus.
        default:
            UTIL_LOG_E("%d", p_event->type);
            break;
    }

    if (_trans_cb) {
        _trans_cb = NULL;
        nrfx_twim_disable(&_twim_instance);
    } else {
        util_sem_give(_twi_sem);
    }
}

int32_t util_i2c_init(void)
{
    int32_t err;
    // TWIM配置结构体
    nrfx_twim_config_t twim_config = {
        .scl_pin            = TWIM_SCL_PIN,
        .sda_pin            = TWIM_SDA_PIN,
        .interrupt_priority = NRFX_TWI_DEFAULT_CONFIG_IRQ_PRIORITY,
        .frequency          = NRF_TWIM_FREQ_400K,        // 设置I2C频率
        .hold_bus_uninit    = false,
        .skip_gpio_cfg      = false,                    // 是否在初始化时跳过配置GPIO
        .skip_psel_cfg      = false,                    // 是否在初始化时跳过选择GPIO
    };

    if (_twi_sem) {
        UTIL_LOG_W("already");
        return UTIL_ERR_ALREADY;
    }

    _twi_sem = util_sem_create(TWIM_SEM_MAX_COUNT, TWIM_SEM_INIT_COUNT);
    if (!_twi_sem) {
        UTIL_LOG_E("create sem err");
        return UTIL_ERR_FAIL;
    }

    IRQ_CONNECT(NRFX_IRQ_NUMBER_GET(NRF_TWIM_INST_GET(TWIM_INST_IDX)), IRQ_PRIO_LOWEST,
            NRFX_TWIM_INST_HANDLER_GET(TWIM_INST_IDX), 0, 0);

    // 初始化TWIM驱动
    err = nrfx_twim_init(&_twim_instance, &twim_config, _twim_event_handler, NULL);
    // if (err != NRFX_SUCCESS) {
    //     if (err == NRFX_ERROR_ALREADY) {
    //         UTIL_LOG_I("reinit");
    //         nrfx_twim_uninit(&_twim_instance);
    //         err = nrfx_twim_init(&_twim_instance, &twim_config, _twim_event_handler, NULL);
    //     }
        if (err != NRFX_SUCCESS) {
            UTIL_LOG_E("err %d", err);
            util_sem_delete(_twi_sem);
            return UTIL_ERR_INIT_FAIL;
        }
    // }

    UTIL_LOG_D("done");
    return UTIL_SUCCESS;
}

int32_t util_i2c_read(uint8_t i2c_addr, uint8_t *data_r, uint32_t len_r)
{
    if (!_twi_sem) {
        UTIL_LOG_E("no inited");
        return UTIL_ERR_NO_INIT;
    }

    return UTIL_SUCCESS;
}

int32_t util_i2c_write(uint8_t i2c_addr, uint8_t *data_w, uint32_t len_w)
{
    if (!_twi_sem) {
        UTIL_LOG_E("no inited");
        return UTIL_ERR_NO_INIT;
    }

    return UTIL_SUCCESS;
}

int32_t util_i2c_write_read(uint8_t i2c_addr, uint8_t *data_w, uint32_t len_w, uint8_t *data_r, uint32_t len_r)
{
    int32_t err;

    if (!_twi_sem) {
        UTIL_LOG_E("no inited");
        return UTIL_ERR_NO_INIT;
    }

    if (nrfx_twim_is_busy(&_twim_instance)) {
        UTIL_LOG_E("i2c is busy");
        return UTIL_ERR_BUSY;
    }

	nrfx_twim_enable(&_twim_instance);

    // 创建传输描述符，先发送寄存器地址，再接收数据
    nrfx_twim_xfer_desc_t xfer = NRFX_TWIM_XFER_DESC_TXRX(i2c_addr, data_w, len_w, data_r, len_r);

    // 执行传输
    err = nrfx_twim_xfer(&_twim_instance, &xfer, 0);
    if (err != NRFX_SUCCESS) {
        UTIL_LOG_E("trans err %d", err);
        return UTIL_ERR_FAIL;
    }

    // 等待i2c执行完成
    err = util_sem_take(_twi_sem, TWIM_SEM_TIMEOUT);
    nrfx_twim_disable(&_twim_instance);
    if (err) {
        UTIL_LOG_E("i2c trans err %d", err);
        return UTIL_ERR_BUSY;
    }

    return UTIL_SUCCESS;
}

int32_t util_i2c_write_read_async(uint8_t i2c_addr, uint8_t *data_w, uint32_t len_w, uint8_t *data_r, uint32_t len_r, i2c_trans_cb trans_cb)
{
    int32_t err;

    if (!_twi_sem) {
        UTIL_LOG_E("no inited");
        return UTIL_ERR_NO_INIT;
    }

    if (nrfx_twim_is_busy(&_twim_instance)) {
        UTIL_LOG_E("i2c is busy");
        return UTIL_ERR_BUSY;
    }

	nrfx_twim_enable(&_twim_instance);

    // 创建传输描述符，先发送寄存器地址，再接收数据
    nrfx_twim_xfer_desc_t xfer = NRFX_TWIM_XFER_DESC_TXRX(i2c_addr, data_w, len_w, data_r, len_r);

    // 执行传输
    err = nrfx_twim_xfer(&_twim_instance, &xfer, 0);
    if (err != NRFX_SUCCESS) {
        UTIL_LOG_E("trans err %d", err);
        return UTIL_ERR_FAIL;
    }
    _trans_cb = trans_cb;
    // UTIL_LOG_D("transing");

    return UTIL_SUCCESS;
}
