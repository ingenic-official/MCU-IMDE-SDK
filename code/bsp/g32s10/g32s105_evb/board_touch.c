/**
 * @file board_touch.c
 * @brief G32S105 EVB touch panel board resources.
 *
 * Binds GT9xx to I2C2 on PA14/PA15, reset PA13 and interrupt PA12.
 * The panel driver owns the shared LCD_3V3 rail.
 */
#include "board_touch.h"

#include "board_pins.h"

#include "drivers/g32s10/cpm/hal_cpm.h"
#include "im_hal_i2c_bus.h"
#include "im_i2c_dev.h"
#include "im_log.h"
#include "touch_gt9xx.h"

/* CON4 uses I2C2 on PA14/PA15. */
#define BOARD_TOUCH_I2C_BUS_ID  2U
#define BOARD_TOUCH_I2C_ADDRESS 0x5DU

typedef enum {
    BOARD_TOUCH_IDLE = 0,
    BOARD_TOUCH_STARTED,
    BOARD_TOUCH_STOP_PENDING,
} board_touch_state_t;

static hal_i2c_init_t s_touch_i2c_init;
static im_i2c_bus_t s_touch_i2c_bus;
static im_i2c_device_t *s_touch_i2c_device;
static const touch_panel_t *s_touch_panel;
static touch_panel_config_t s_touch_config;
static bool s_touch_i2c_bus_owned;
static board_touch_state_t s_touch_state;

error_code_t board_touch_register(void)
{
    uint32_t input_clock_hz;
    error_code_t ret;

    if (s_touch_state == BOARD_TOUCH_STOP_PENDING) {
        return IM_ERR_BUSY;
    }
    if (s_touch_i2c_device != NULL) {
        return IM_OK;
    }

    if (!s_touch_i2c_bus.is_registered) {
        /* I2C2 is in the HP domain; derive its timing from the actual PCLK. */
        ret = hal_cpm_clk_get_rate_hz(HAL_CPM_ID_CLK_PCLK, &input_clock_hz);
        if (ret != IM_OK) {
            return ret;
        }
        if (input_clock_hz == 0U) {
            return IM_ERR_NOT_READY;
        }

        hal_i2c_struct_init(&s_touch_i2c_init);
        s_touch_i2c_init.i2cx = I2C2;
        s_touch_i2c_init.role = HAL_I2C_ROLE_MASTER;
        s_touch_i2c_init.address_mode = HAL_I2C_ADDRESS_MODE_7BIT;
        s_touch_i2c_init.speed = HAL_I2C_SPEED_STANDARD;
        s_touch_i2c_init.input_clock_hz = input_clock_hz;
        s_touch_i2c_init.bitrate_hz = 100000U;
        s_touch_i2c_init.restart_enable = true;

        ret = im_hal_i2c_bus_register(&s_touch_i2c_bus,
                                      BOARD_TOUCH_I2C_BUS_ID,
                                      "touch-i2c2",
                                      &s_touch_i2c_init);
        if (ret == IM_OK) {
            s_touch_i2c_bus_owned = true;
        } else if (ret != IM_ERR_ALREADY_EXISTS) {
            IM_LOGE("EVB touch: I2C2 register failed ret=%d", (int)ret);
            return ret;
        }
    }

    ret = im_i2c_device_register(&s_touch_i2c_device,
                                 BOARD_TOUCH_I2C_BUS_ID,
                                 BOARD_TOUCH_I2C_ADDRESS,
                                 BOARD_TOUCH_INPUT_NAME);
    if (ret != IM_OK) {
        IM_LOGE("EVB touch: device register failed ret=%d", (int)ret);
        board_touch_deinit();
        return ret;
    }

    s_touch_panel = gt9xx_touch_get_panel();
    s_touch_config = (touch_panel_config_t){
        .i2c_device = s_touch_i2c_device,
        .i2c_address = BOARD_TOUCH_I2C_ADDRESS,
        .power_signal = IM_GPIO_SIGNAL(IM_GPIO_PORT_INVALID, 0U, false),
        .reset_signal = BOARD_TP_RST,
        .irq_signal = BOARD_TP_INT,
        .input_name = BOARD_TOUCH_INPUT_NAME,
        /* Native dimensions of the FW070 panel fitted to this board. */
        .x_res = 1024U,
        .y_res = 600U,
        /* Protocol capacity; the firmware reports the active touch count. */
        .max_touches = 10U,
        .event_capacity = 0U,
    };
    return IM_OK;
}

const touch_panel_t *board_touch_get_panel(void)
{
    return s_touch_panel;
}

const touch_panel_config_t *board_touch_get_config(void)
{
    return &s_touch_config;
}

error_code_t board_touch_init(void)
{
    error_code_t ret;

    if (s_touch_state == BOARD_TOUCH_STARTED) {
        return IM_OK;
    }

    ret = board_touch_register();
    if (ret != IM_OK) {
        return ret;
    }

    ret = s_touch_panel->ops->init(s_touch_panel, &s_touch_config);
    if ((ret != IM_OK) && (ret != IM_ERR_ALREADY_REGISTERED)) {
        IM_LOGE("EVB touch: GT9xx init failed ret=%d", (int)ret);
        board_touch_deinit();
        return ret;
    }

    s_touch_state = BOARD_TOUCH_STARTED;
    IM_LOGI("EVB touch: GT9xx on I2C2 addr=0x%02x", BOARD_TOUCH_I2C_ADDRESS);
    return IM_OK;
}

error_code_t board_touch_deinit(void)
{
    error_code_t ret;

    /* Stop the worker and IRQ before releasing the I2C resources they use.
     * Clear the descriptor first so a retry after a failed unregister below
     * cannot run the panel teardown a second time. */
    if (s_touch_panel != NULL) {
        s_touch_panel->ops->deinit(s_touch_panel);
        s_touch_panel = NULL;
    }

    if (s_touch_i2c_device != NULL) {
        ret = im_i2c_device_unregister(s_touch_i2c_device);
        if (ret != IM_OK) {
            s_touch_state = BOARD_TOUCH_STOP_PENDING;
            IM_LOGW("EVB touch: device unregister failed ret=%d", (int)ret);
            return IM_ERR_BUSY;
        }
        s_touch_i2c_device = NULL;
    }

    if (s_touch_i2c_bus_owned) {
        ret = im_hal_i2c_bus_unregister(&s_touch_i2c_bus);
        if (ret != IM_OK) {
            s_touch_state = BOARD_TOUCH_STOP_PENDING;
            IM_LOGW("EVB touch: I2C2 unregister failed ret=%d", (int)ret);
            return IM_ERR_BUSY;
        }
        s_touch_i2c_bus_owned = false;
    }

    s_touch_state = BOARD_TOUCH_IDLE;
    return IM_OK;
}
