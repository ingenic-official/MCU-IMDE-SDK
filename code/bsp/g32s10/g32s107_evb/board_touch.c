/**
 * @file board_touch.c
 * @brief G32S107 EVB touch panel board resources.
 *
 * Binds the touch controller on the panel FPC to the device layer: I2C0 on
 * PD02/PD03 (TP_SDA/TP_SCK, function 3, already muxed by board_pinmux.c),
 * reset PA01 and interrupt PA00. The controller VDD is LCD_3V3, which the
 * panel driver turns on in fb_enable(), so this layer deliberately carries no
 * power-enable signal.
 */
#include "board_touch.h"

#include "board_pins.h"

#include "drivers/g32s10/cpm/hal_cpm.h"
#include "im_config.h"
#include "im_hal_i2c_bus.h"
#include "im_gpio.h"
#include "im_i2c_dev.h"
#include "im_log.h"
#if defined(CONFIG_DEVICE_TOUCH_ST7102)
#include "touch_st7102.h"
#define BOARD_TOUCH_I2C_ADDRESS         0x55U
#else
#include "touch_gt9xx.h"
#define BOARD_TOUCH_I2C_ADDRESS         0x5DU
#endif

#define BOARD_TOUCH_I2C_DEVICE_NAME     BOARD_TOUCH_INPUT_NAME
#define BOARD_TOUCH_I2C_BUS_ID          0U
#define BOARD_TOUCH_I2C_BUS_NAME        "touch-i2c0"
/* Fallback only: the real clock is queried from CPM at register time. */
#define BOARD_TOUCH_I2C_INPUT_CLOCK_HZ  24000000U
#define BOARD_TOUCH_I2C_BITRATE_HZ      100000U
/* Use the coordinate range of the single panel enabled for the EVB. */
#if defined(CONFIG_DEVICE_LCD_FW070TFT_V40M12)
#define BOARD_TOUCH_X_RES                1024U
#define BOARD_TOUCH_Y_RES                600U
#else
#define BOARD_TOUCH_X_RES                480U
#define BOARD_TOUCH_Y_RES                854U
#endif
#define BOARD_TOUCH_MAX_TOUCHES          5U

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

/* I2C0 is the LP-domain controller (SMB0), so its functional clock is LPCLK,
 * not PCLK: the SCL counts must be computed from the rate CPM actually feeds
 * it. A 24 MHz assumption against a 400 MHz LPCLK would put SCL far above the
 * GT911's 400 kHz limit. */
static uint32_t board_touch_i2c_clock_hz(void)
{
    uint32_t clock_hz = 0U;

    if ((hal_cpm_clk_get_rate_hz(HAL_CPM_ID_CLK_LPCLK, &clock_hz) != IM_OK) ||
        (clock_hz == 0U)) {
        return BOARD_TOUCH_I2C_INPUT_CLOCK_HZ;
    }
    return clock_hz;
}

static error_code_t board_touch_i2c_register(void)
{
    error_code_t ret;

    if (!s_touch_i2c_bus.is_registered) {
        hal_i2c_struct_init(&s_touch_i2c_init);
        s_touch_i2c_init.i2cx = I2C0;
        s_touch_i2c_init.role = HAL_I2C_ROLE_MASTER;
        s_touch_i2c_init.address_mode = HAL_I2C_ADDRESS_MODE_7BIT;
        s_touch_i2c_init.speed = HAL_I2C_SPEED_STANDARD;
        s_touch_i2c_init.input_clock_hz = board_touch_i2c_clock_hz();
        s_touch_i2c_init.bitrate_hz = BOARD_TOUCH_I2C_BITRATE_HZ;
        s_touch_i2c_init.restart_enable = true;

        ret = im_hal_i2c_bus_register(&s_touch_i2c_bus,
                                      BOARD_TOUCH_I2C_BUS_ID,
                                      BOARD_TOUCH_I2C_BUS_NAME,
                                      &s_touch_i2c_init);
        if (ret == IM_OK) {
            s_touch_i2c_bus_owned = true;
        } else if (ret != IM_ERR_ALREADY_EXISTS) {
            /* IM_ERR_ALREADY_EXISTS means another component (for example the
             * shell i2c command) already owns I2C0; use that bus instead. */
            IM_LOGE("EVB touch: I2C0 register failed ret=%d", (int)ret);
            return ret;
        }
    }

    if (s_touch_i2c_device == NULL) {
        ret = im_i2c_device_register(&s_touch_i2c_device,
                                     BOARD_TOUCH_I2C_BUS_ID,
                                     BOARD_TOUCH_I2C_ADDRESS,
                                     BOARD_TOUCH_I2C_DEVICE_NAME);
        if (ret != IM_OK) {
            IM_LOGE("EVB touch: I2C device register failed ret=%d", (int)ret);
            return ret;
        }
    }

    return IM_OK;
}

/* Release the I2C device and, when this layer registered it, the bus. */
static void board_touch_i2c_release(void)
{
    error_code_t ret;

    if (s_touch_i2c_device != NULL) {
        (void)im_i2c_device_unregister(s_touch_i2c_device);
        s_touch_i2c_device = NULL;
    }

    if (s_touch_i2c_bus_owned) {
        ret = im_hal_i2c_bus_unregister(&s_touch_i2c_bus);
        if (ret == IM_OK) {
            s_touch_i2c_bus_owned = false;
        } else {
            IM_LOGW("EVB touch: I2C0 unregister failed ret=%d", (int)ret);
        }
    }
}

error_code_t board_touch_register(void)
{
    error_code_t ret;

    if (s_touch_state == BOARD_TOUCH_STOP_PENDING) {
        return IM_ERR_BUSY;
    }

    ret = board_touch_i2c_register();
    if (ret != IM_OK) {
        return ret;
    }

#if defined(CONFIG_DEVICE_TOUCH_ST7102)
    s_touch_panel = st7102_touch_get_panel();
#else
    s_touch_panel = gt9xx_touch_get_panel();
#endif
    if ((s_touch_panel == NULL) || (s_touch_panel->ops == NULL) ||
        (s_touch_panel->ops->init == NULL)) {
        board_touch_i2c_release();
        return IM_ERR_UNSUPPORTED;
    }

    s_touch_config = (touch_panel_config_t){
        .i2c_device = s_touch_i2c_device,
        .i2c_address = BOARD_TOUCH_I2C_ADDRESS,
        /* VDD is LCD_3V3, owned by the panel driver. */
        .power_signal = IM_GPIO_SIGNAL(IM_GPIO_PORT_INVALID, 0U, false),
        .reset_signal = BOARD_TP_RST,
        .irq_signal = BOARD_TP_INT,
        .input_name = BOARD_TOUCH_INPUT_NAME,
        .x_res = BOARD_TOUCH_X_RES,
        .y_res = BOARD_TOUCH_Y_RES,
        .max_touches = BOARD_TOUCH_MAX_TOUCHES,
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
    /* The driver is a singleton: already running means the LVGL touch port
     * (or another caller) started it, which is the state wanted here. */
    if ((ret != IM_OK) && (ret != IM_ERR_ALREADY_REGISTERED)) {
        IM_LOGE("EVB touch: %s init failed ret=%d", BOARD_TOUCH_I2C_DEVICE_NAME, (int)ret);
        return ret;
    }

    s_touch_state = BOARD_TOUCH_STARTED;
    IM_LOGI("EVB touch: %s on I2C0 addr=0x%02x",
            BOARD_TOUCH_I2C_DEVICE_NAME, BOARD_TOUCH_I2C_ADDRESS);
    return IM_OK;
}

void board_touch_deinit(void)
{
#if defined(CONFIG_DEVICE_TOUCH_ST7102)
    /* The void callback cannot report whether I2C is safe to release. */
    error_code_t ret = st7102_touch_deinit();

    if (ret != IM_OK) {
        s_touch_state = BOARD_TOUCH_STOP_PENDING;
        IM_LOGW("EVB touch: ST7102 deinit failed ret=%d; I2C retained, retry deinit",
                (int)ret);
        return;
    }
#else
    /* The driver's deinit is a no-op when the controller is not running, so this
     * also stops one started through the LVGL touch port. */
    if ((s_touch_panel != NULL) && (s_touch_panel->ops != NULL) &&
        (s_touch_panel->ops->deinit != NULL)) {
        s_touch_panel->ops->deinit(s_touch_panel);
    }
#endif

    board_touch_i2c_release();
    s_touch_state = BOARD_TOUCH_IDLE;
}
