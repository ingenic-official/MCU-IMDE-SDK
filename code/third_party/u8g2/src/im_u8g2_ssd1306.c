/**
 * @file im_u8g2_ssd1306.c
 * @brief SSD1306 128x64 u8g2 adapter on top of im_i2c_device_t.
 */
#include "im_u8g2_ssd1306.h"

#include <string.h>

#include "im_log.h"
#include "im_time.h"

#define IM_U8G2_DEFAULT_POWER_SETTLE_MS 20U

static bool im_u8g2_signal_is_valid(const im_gpio_signal_t *signal)
{
    return (signal != NULL) &&
           (signal->port != IM_GPIO_PORT_INVALID) &&
           (signal->pin_index < IM_GPIO_PIN_COUNT);
}

static const u8g2_cb_t *im_u8g2_rotation_cb(uint8_t rotation)
{
    switch (rotation) {
    case 1U:
        return U8G2_R1;
    case 2U:
        return U8G2_R2;
    case 3U:
        return U8G2_R3;
    case 0U:
    default:
        return U8G2_R0;
    }
}

static error_code_t im_u8g2_flush_tx(im_u8g2_ssd1306_t *display)
{
    const im_i2c_msg_t msg = {
        .direction = IM_I2C_DIRECTION_WRITE,
        .write_data = display->tx_buffer,
        .read_data = NULL,
        .data_len = display->tx_len,
    };
    error_code_t ret;

    if (display->tx_len == 0U) {
        return IM_OK;
    }

    display->tx_len = 0U;
    ret = im_i2c_device_transfer(display->i2c_device,
                                 &msg,
                                 1U,
                                 display->i2c_timeout_ms);
    if (ret != IM_OK) {
        display->last_error = ret;
    }
    return ret;
}

static uint8_t im_u8g2_byte_cb(u8x8_t *u8x8,
                               uint8_t msg,
                               uint8_t arg_int,
                               void *arg_ptr)
{
    im_u8g2_ssd1306_t *display = u8x8_GetUserPtr(u8x8);
    const uint8_t *data = arg_ptr;

    if (display == NULL) {
        return 0U;
    }

    switch (msg) {
    case U8X8_MSG_BYTE_INIT:
    case U8X8_MSG_BYTE_START_TRANSFER:
        display->tx_len = 0U;
        return 1U;
    case U8X8_MSG_BYTE_SET_DC:
        return 1U;
    case U8X8_MSG_BYTE_SEND:
        if (arg_int == 0U) {
            return 1U;
        }
        if ((data == NULL) ||
            ((uint32_t)display->tx_len + arg_int >
             IM_U8G2_I2C_TX_BUFFER_SIZE)) {
            display->last_error = IM_ERR_NO_SPACE;
            return 0U;
        }
        memcpy(&display->tx_buffer[display->tx_len], data, arg_int);
        display->tx_len = (uint8_t)(display->tx_len + arg_int);
        return 1U;
    case U8X8_MSG_BYTE_END_TRANSFER:
        return (im_u8g2_flush_tx(display) == IM_OK) ? 1U : 0U;
    default:
        return 0U;
    }
}

static uint8_t im_u8g2_gpio_delay_cb(u8x8_t *u8x8,
                                     uint8_t msg,
                                     uint8_t arg_int,
                                     void *arg_ptr)
{
    im_u8g2_ssd1306_t *display = u8x8_GetUserPtr(u8x8);
    error_code_t ret;

    (void)arg_ptr;
    if (display == NULL) {
        return 0U;
    }

    switch (msg) {
    case U8X8_MSG_GPIO_AND_DELAY_INIT:
        if (!im_u8g2_signal_is_valid(&display->reset_signal)) {
            return 1U;
        }
        ret = im_gpio_signal_init(&display->reset_signal);
        if (ret != IM_OK) {
            display->last_error = ret;
            return 0U;
        }
        display->reset_initialized = true;
        return 1U;
    case U8X8_MSG_GPIO_RESET:
        if (!im_u8g2_signal_is_valid(&display->reset_signal)) {
            return 1U;
        }
        /* SSD1306 RESET# is active low. arg 1 means deassert. */
        ret = arg_int != 0U ?
              im_gpio_signal_disable(&display->reset_signal) :
              im_gpio_signal_enable(&display->reset_signal);
        if (ret != IM_OK) {
            display->last_error = ret;
            return 0U;
        }
        return 1U;
    case U8X8_MSG_DELAY_MILLI:
        sys_time_delay_ms(arg_int);
        return 1U;
    case U8X8_MSG_DELAY_10MICRO:
        sys_time_delay_us((uint32_t)arg_int * 10U);
        return 1U;
    case U8X8_MSG_DELAY_100NANO:
    case U8X8_MSG_DELAY_NANO:
    case U8X8_MSG_DELAY_I2C:
        /* Hardware I2C owns bit timing; no host delay is required. */
        return 1U;
    default:
        /* CS/DC and menu-pin messages are unused in I2C mode. */
        return 1U;
    }
}

static void im_u8g2_release_signals(im_u8g2_ssd1306_t *display)
{
    if (display->reset_initialized) {
        (void)im_gpio_signal_deinit(&display->reset_signal);
        display->reset_initialized = false;
    }
    if (display->power_initialized) {
        (void)im_gpio_signal_disable(&display->power_signal);
        (void)im_gpio_signal_deinit(&display->power_signal);
        display->power_initialized = false;
    }
}

void im_u8g2_ssd1306_config_init(im_u8g2_ssd1306_config_t *config)
{
    if (config == NULL) {
        return;
    }

    memset(config, 0, sizeof(*config));
    config->reset_signal =
        (im_gpio_signal_t)IM_GPIO_SIGNAL(IM_GPIO_PORT_INVALID, 0U, false);
    config->power_signal =
        (im_gpio_signal_t)IM_GPIO_SIGNAL(IM_GPIO_PORT_INVALID, 0U, true);
    config->i2c_timeout_ms = IM_U8G2_I2C_DEFAULT_TIMEOUT_MS;
    config->power_settle_ms = IM_U8G2_DEFAULT_POWER_SETTLE_MS;
    config->rotation = 0U;
}

error_code_t im_u8g2_ssd1306_init(im_u8g2_ssd1306_t *display,
                                  const im_u8g2_ssd1306_config_t *config)
{
    error_code_t ret;

    if ((display == NULL) || (config == NULL) ||
        (config->i2c_device == NULL) || (config->rotation > 3U)) {
        return IM_ERR_INVALID_PARAM;
    }
    if (display->initialized) {
        return IM_ERR_ALREADY_REGISTERED;
    }

    memset(display, 0, sizeof(*display));
    display->i2c_device = config->i2c_device;
    display->reset_signal = config->reset_signal;
    display->power_signal = config->power_signal;
    display->i2c_timeout_ms = config->i2c_timeout_ms != 0U ?
                              config->i2c_timeout_ms :
                              IM_U8G2_I2C_DEFAULT_TIMEOUT_MS;
    display->power_settle_ms = config->power_settle_ms;
    display->last_error = IM_OK;

    if (im_u8g2_signal_is_valid(&display->power_signal)) {
        ret = im_gpio_signal_init(&display->power_signal);
        if (ret != IM_OK) {
            goto fail;
        }
        display->power_initialized = true;

        ret = im_gpio_signal_enable(&display->power_signal);
        if (ret != IM_OK) {
            goto fail;
        }
        if (display->power_settle_ms != 0U) {
            sys_time_delay_ms(display->power_settle_ms);
        }
    }

    u8g2_Setup_ssd1306_i2c_128x64_noname_f(
        &display->u8g2,
        im_u8g2_rotation_cb(config->rotation),
        im_u8g2_byte_cb,
        im_u8g2_gpio_delay_cb);
    u8x8_SetUserPtr(u8g2_GetU8x8(&display->u8g2), display);
    u8g2_SetBufferPtr(&display->u8g2, display->buffer);

    display->last_error = IM_OK;
    u8g2_InitDisplay(&display->u8g2);
    if (display->last_error != IM_OK) {
        ret = display->last_error;
        goto fail;
    }

    u8g2_SetPowerSave(&display->u8g2, 0U);
    if (display->last_error != IM_OK) {
        ret = display->last_error;
        goto fail;
    }

    /* The public lock is intended to cover draw + refresh. Refresh takes the
     * same lock, so it must be recursive. */
    os_mutex_init_recursive(&display->lock);
    display->lock_initialized = true;
    display->initialized = true;
    IM_LOGI("u8g2 SSD1306: ready %ux%u rotation=%u timeout=%ums",
            IM_U8G2_SSD1306_WIDTH,
            IM_U8G2_SSD1306_HEIGHT,
            (unsigned int)config->rotation,
            (unsigned int)display->i2c_timeout_ms);
    return IM_OK;

fail:
    im_u8g2_release_signals(display);
    display->last_error = ret;
    return ret;
}

error_code_t im_u8g2_ssd1306_deinit(im_u8g2_ssd1306_t *display)
{
    error_code_t ret = IM_OK;

    if ((display == NULL) || !display->initialized) {
        return IM_ERR_NOT_READY;
    }

    os_mutex_lock(&display->lock);
    display->last_error = IM_OK;
    u8g2_SetPowerSave(&display->u8g2, 1U);
    ret = display->last_error;
    display->initialized = false;
    os_mutex_unlock(&display->lock);

    im_u8g2_release_signals(display);
    if (display->lock_initialized) {
        os_mutex_uninit(&display->lock);
        display->lock_initialized = false;
    }
    memset(display, 0, sizeof(*display));
    return ret;
}

u8g2_t *im_u8g2_ssd1306_get_context(im_u8g2_ssd1306_t *display)
{
    if ((display == NULL) || !display->initialized) {
        return NULL;
    }
    return &display->u8g2;
}

error_code_t im_u8g2_ssd1306_lock(im_u8g2_ssd1306_t *display)
{
    if ((display == NULL) || !display->initialized) {
        return IM_ERR_NOT_READY;
    }
    os_mutex_lock(&display->lock);
    return IM_OK;
}

void im_u8g2_ssd1306_unlock(im_u8g2_ssd1306_t *display)
{
    if ((display != NULL) && display->initialized) {
        os_mutex_unlock(&display->lock);
    }
}

error_code_t im_u8g2_ssd1306_refresh(im_u8g2_ssd1306_t *display)
{
    error_code_t ret;

    ret = im_u8g2_ssd1306_lock(display);
    if (ret != IM_OK) {
        return ret;
    }

    display->last_error = IM_OK;
    u8g2_SendBuffer(&display->u8g2);
    ret = display->last_error;
    im_u8g2_ssd1306_unlock(display);
    return ret;
}

error_code_t im_u8g2_ssd1306_set_power(im_u8g2_ssd1306_t *display, bool on)
{
    error_code_t ret;

    ret = im_u8g2_ssd1306_lock(display);
    if (ret != IM_OK) {
        return ret;
    }

    display->last_error = IM_OK;
    u8g2_SetPowerSave(&display->u8g2, on ? 0U : 1U);
    ret = display->last_error;
    im_u8g2_ssd1306_unlock(display);
    return ret;
}

error_code_t im_u8g2_ssd1306_get_last_error(im_u8g2_ssd1306_t *display,
                                            error_code_t *error_out)
{
    error_code_t ret;

    if (error_out == NULL) {
        return IM_ERR_INVALID_PARAM;
    }
    ret = im_u8g2_ssd1306_lock(display);
    if (ret != IM_OK) {
        return ret;
    }
    *error_out = display->last_error;
    im_u8g2_ssd1306_unlock(display);
    return IM_OK;
}
