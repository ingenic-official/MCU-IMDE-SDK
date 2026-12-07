/**
 * @file main.c
 * @brief u8g2 SSD1306 128x64 example for the G32S103 EVB.
 */
#include <stdint.h>

#include "drivers/g32s10/cpm/hal_cpm.h"
#include "im_error.h"
#include "im_hal_i2c_bus.h"
#include "im_i2c_dev.h"
#include "im_log.h"
#include "im_u8g2_ssd1306.h"

#define U8G2_EXAMPLE_I2C_BUS_ID          1U
#define U8G2_EXAMPLE_I2C_BUS_NAME        "u8g2-i2c1"
#define U8G2_EXAMPLE_I2C_DEVICE_NAME     "ssd1306"
#define U8G2_EXAMPLE_I2C_ADDRESS         0x3CU
#define U8G2_EXAMPLE_I2C_INPUT_CLOCK_HZ  24000000U
#define U8G2_EXAMPLE_I2C_BITRATE_HZ      400000U

static hal_i2c_init_t s_i2c_init;
static im_i2c_bus_t s_i2c_bus;
static im_i2c_device_t *s_i2c_device;
static im_u8g2_ssd1306_t s_display;

static uint32_t u8g2_example_i2c_clock_hz(void)
{
    uint32_t clock_hz = 0U;

    if ((hal_cpm_clk_get_rate_hz(HAL_CPM_ID_CLK_PCLK, &clock_hz) != IM_OK) ||
        (clock_hz == 0U)) {
        return U8G2_EXAMPLE_I2C_INPUT_CLOCK_HZ;
    }
    return clock_hz;
}

static error_code_t u8g2_example_i2c_register(void)
{
    error_code_t ret;

    hal_i2c_struct_init(&s_i2c_init);
    s_i2c_init.i2cx = I2C1;
    s_i2c_init.role = HAL_I2C_ROLE_MASTER;
    s_i2c_init.address_mode = HAL_I2C_ADDRESS_MODE_7BIT;
    s_i2c_init.speed = HAL_I2C_SPEED_FAST;
    s_i2c_init.input_clock_hz = u8g2_example_i2c_clock_hz();
    s_i2c_init.bitrate_hz = U8G2_EXAMPLE_I2C_BITRATE_HZ;
    s_i2c_init.restart_enable = true;

    ret = im_hal_i2c_bus_register(&s_i2c_bus,
                                  U8G2_EXAMPLE_I2C_BUS_ID,
                                  U8G2_EXAMPLE_I2C_BUS_NAME,
                                  &s_i2c_init);
    if (ret != IM_OK) {
        return ret;
    }

    ret = im_i2c_device_register(&s_i2c_device,
                                 U8G2_EXAMPLE_I2C_BUS_ID,
                                 U8G2_EXAMPLE_I2C_ADDRESS,
                                 U8G2_EXAMPLE_I2C_DEVICE_NAME);
    if (ret != IM_OK) {
        (void)im_hal_i2c_bus_unregister(&s_i2c_bus);
    }
    return ret;
}

static void u8g2_example_draw(im_u8g2_ssd1306_t *display,
                              const char *title,
                              const char *line1,
                              const char *line2)
{
    u8g2_t *u8g2 = im_u8g2_ssd1306_get_context(display);

    if (u8g2 == NULL) {
        return;
    }

    u8g2_ClearBuffer(u8g2);
    u8g2_SetFont(u8g2, u8g2_font_5x7_tf);
    u8g2_DrawFrame(u8g2, 0U, 0U, IM_U8G2_SSD1306_WIDTH,
                   IM_U8G2_SSD1306_HEIGHT);
    u8g2_DrawStr(u8g2, 8U, 13U, title);
    u8g2_DrawHLine(u8g2, 4U, 18U, IM_U8G2_SSD1306_WIDTH - 8U);
    u8g2_DrawStr(u8g2, 8U, 34U, line1);
    u8g2_DrawStr(u8g2, 8U, 48U, line2);
}

int main(void)
{
    im_u8g2_ssd1306_config_t display_config;
    error_code_t ret;
    error_code_t cleanup_ret;

    IM_LOGI("u8g2 example: I2C1 PB24/PB25 SSD1306 address=0x%02x",
            U8G2_EXAMPLE_I2C_ADDRESS);

    ret = u8g2_example_i2c_register();
    if (ret == IM_OK) {
        im_u8g2_ssd1306_config_init(&display_config);
        display_config.i2c_device = s_i2c_device;
        ret = im_u8g2_ssd1306_init(&s_display, &display_config);
    }

    if (ret == IM_OK) {
        u8g2_example_draw(&s_display,
                          "G32S103 EVB",
                          "u8g2 SSD1306",
                          "I2C1 128x64");
        ret = im_u8g2_ssd1306_refresh(&s_display);
    }

    if (ret != IM_OK) {
        IM_LOGE("u8g2 example: failed ret=%d", (int)ret);
    } else {
        IM_LOGI("u8g2 example: SSD1306 frame sent");
    }

    if (s_display.initialized) {
        cleanup_ret = im_u8g2_ssd1306_deinit(&s_display);
        if ((ret == IM_OK) && (cleanup_ret != IM_OK)) {
            ret = cleanup_ret;
        }
    }
    if (s_i2c_device != NULL) {
        cleanup_ret = im_i2c_device_unregister(s_i2c_device);
        s_i2c_device = NULL;
        if ((ret == IM_OK) && (cleanup_ret != IM_OK)) {
            ret = cleanup_ret;
        }
    }
    if (s_i2c_bus.is_registered) {
        cleanup_ret = im_hal_i2c_bus_unregister(&s_i2c_bus);
        if ((ret == IM_OK) && (cleanup_ret != IM_OK)) {
            ret = cleanup_ret;
        }
    }

    return (int)ret;
}
