/**
 * @file lcd_st7102.c
 * @brief ST7102 480x854 MIPI DSI panel driver.
 *
 * Ported from the vendor FreeRTOS G32S10X driver onto the lcd_panel_t API.
 * The vendor init sequence includes sleep-out/display-on, so the fb
 * middleware must not append those commands a second time.
 */
#include "lcd_st7102.h"

#include "im_check.h"
#include "im_log.h"
#include "os/thread.h"

#define ST7102_DSI_LONG(delay_us, ...)                                                       \
    {                                                                                        \
        .packet_type    = LCD_PANEL_DSI_PACKET_DCS_LONG_WRITE,                               \
        .cmd0_or_wc_lsb = (uint8_t)(sizeof((const uint8_t[]){__VA_ARGS__}) & 0xFFU),         \
        .cmd1_or_wc_msb = (uint8_t)((sizeof((const uint8_t[]){__VA_ARGS__}) >> 8U) & 0xFFU), \
        .payload        = (const uint8_t[]){__VA_ARGS__},                                    \
        .payload_len    = sizeof((const uint8_t[]){__VA_ARGS__}),                            \
        .delay_after_us = (delay_us),                                                        \
    }

#define ST7102_DSI_SHORT0(delay_us, command)                                                \
    {                                                                                       \
        .packet_type    = LCD_PANEL_DSI_PACKET_DCS_SHORT_WRITE_0_PARAM,                     \
        .cmd0_or_wc_lsb = (command),                                                        \
        .payload_len    = 0U,                                                               \
        .delay_after_us = (delay_us),                                                       \
    }

#define ST7102_DSI_SHORT1(delay_us, command, value)                                         \
    {                                                                                       \
        .packet_type    = LCD_PANEL_DSI_PACKET_DCS_SHORT_WRITE_1_PARAM,                     \
        .cmd0_or_wc_lsb = (command),                                                        \
        .cmd1_or_wc_msb = (value),                                                          \
        .payload_len    = 0U,                                                               \
        .delay_after_us = (delay_us),                                                       \
    }

typedef struct {
    lcd_st7102_pin_config_t pin_cfg;
    bool pins_configured;
} st7102_state_t;

static st7102_state_t s_state;

static bool st7102_signal_is_valid(const im_gpio_signal_t *signal)
{
    return signal->port == IM_GPIO_PORT_INVALID ||
           ((signal->port >= IM_GPIO_PORT_A) &&
            (signal->port <= IM_GPIO_PORT_E) &&
            (signal->pin_index < IM_GPIO_PIN_COUNT));
}

error_code_t lcd_st7102_set_pins(const lcd_st7102_pin_config_t *cfg)
{
    IM_PARAM_CHECK(cfg != NULL);

    if (s_state.pins_configured) {
        return IM_ERR_ALREADY_EXISTS;
    }

    IM_PARAM_CHECK(st7102_signal_is_valid(&cfg->rst));
    IM_PARAM_CHECK(cfg->rst.port != IM_GPIO_PORT_INVALID);
    IM_PARAM_CHECK(st7102_signal_is_valid(&cfg->pwr));

    s_state.pin_cfg = *cfg;
    s_state.pins_configured = true;
    return IM_OK;
}

static error_code_t st7102_init(const lcd_panel_t *panel)
{
    (void)panel;
    return IM_OK;
}

/* Vendor sequence from the G32S10X ST7102 driver.  GPIO_PB(16),0 and
 * GPIO_PB(21),0 select active-low reset and power, so "enable" asserts them
 * and "disable" releases them. */
static error_code_t st7102_power_on(const lcd_panel_t *panel)
{
    error_code_t ret;

    (void)panel;

    IM_STATE_CHECK_RETURN(IM_CHECK_SCOPE_STATE, s_state.pins_configured, IM_ERR_NOT_READY);

    if (s_state.pin_cfg.pwr.port != IM_GPIO_PORT_INVALID) {
        ret = im_gpio_signal_disable(&s_state.pin_cfg.pwr);
        if (ret == IM_OK) {
            ret = im_gpio_signal_enable(&s_state.pin_cfg.pwr);
        }
        if (ret != IM_OK) {
            IM_LOGE("ST7102: LCD power switch failed ret=%d", (int)ret);
            return ret;
        }
        os_msleep(10U);
    }

    ret = im_gpio_signal_disable(&s_state.pin_cfg.rst);
    if (ret != IM_OK) {
        IM_LOGE("ST7102: reset release failed ret=%d", (int)ret);
        return ret;
    }
    os_msleep(100U);

    ret = im_gpio_signal_enable(&s_state.pin_cfg.rst);
    if (ret != IM_OK) {
        IM_LOGE("ST7102: reset assert failed ret=%d", (int)ret);
        return ret;
    }
    os_msleep(100U);

    ret = im_gpio_signal_disable(&s_state.pin_cfg.rst);
    if (ret != IM_OK) {
        IM_LOGE("ST7102: final reset release failed ret=%d", (int)ret);
        return ret;
    }
    os_msleep(120U);

    return IM_OK;
}

static error_code_t st7102_power_off(const lcd_panel_t *panel)
{
    error_code_t ret;
    error_code_t pwr_ret = IM_OK;

    (void)panel;

    IM_STATE_CHECK_RETURN(IM_CHECK_SCOPE_STATE, s_state.pins_configured, IM_ERR_NOT_READY);

    ret = im_gpio_signal_enable(&s_state.pin_cfg.rst);
    if (s_state.pin_cfg.pwr.port != IM_GPIO_PORT_INVALID) {
        pwr_ret = im_gpio_signal_disable(&s_state.pin_cfg.pwr);
    }
    if (ret == IM_OK) {
        ret = pwr_ret;
    }
    if (ret != IM_OK) {
        IM_LOGE("ST7102: power-off step failed ret=%d", (int)ret);
    }

    return ret;
}

static const lcd_panel_ops_t st7102_ops = {
    .init      = st7102_init,
    .power_on  = st7102_power_on,
    .power_off = st7102_power_off,
};

/* Vendor sequence: sleep-in 5 ms, display-off 5 ms, register table,
 * sleep-out 150 ms, display-on 50 ms. */
static const lcd_panel_dsi_packet_t st7102_init_packets[] = {
    ST7102_DSI_SHORT0(5000U, 0x10U),
    ST7102_DSI_SHORT0(5000U, 0x28U),
    ST7102_DSI_LONG(0U, 0x99U, 0x71U, 0x02U, 0xA2U),
    ST7102_DSI_LONG(0U, 0x99U, 0x71U, 0x02U, 0xA3U),
    ST7102_DSI_LONG(0U, 0x99U, 0x71U, 0x02U, 0xA4U),
    ST7102_DSI_SHORT1(0U, 0xA4U, 0x31U),
    ST7102_DSI_LONG(0U, 0xB0U, 0x22U, 0x6BU, 0x1EU, 0x75U, 0x2FU, 0x39U, 0x43U),
    ST7102_DSI_LONG(0U, 0xB7U, 0x7DU, 0x7DU),
    ST7102_DSI_LONG(0U, 0xBFU, 0x90U, 0x90U),
    ST7102_DSI_LONG(0U, 0xBAU, 0x72U, 0x76U, 0x52U, 0xD6U, 0xC0U, 0x20U, 0x00U, 0x00U),
    ST7102_DSI_LONG(0U, 0xD7U, 0x00U, 0x0BU, 0xC6U, 0x19U, 0xABU, 0xABU),
    ST7102_DSI_LONG(0U, 0xA3U, 0x51U, 0x03U, 0x88U, 0x00U, 0x44U, 0x00U, 0x00U, 0x00U,
                    0x00U, 0x04U, 0x5CU, 0xCFU, 0x00U, 0x1AU, 0x00U, 0x45U, 0x05U,
                    0x00U, 0x00U, 0x00U, 0x00U, 0x46U, 0x00U, 0x00U, 0x02U, 0x20U,
                    0x52U, 0x00U, 0x00U, 0x00U, 0x00U, 0xFFU),
    ST7102_DSI_LONG(0U, 0xA7U, 0x19U, 0x19U, 0x00U, 0x64U, 0x40U, 0x05U, 0x14U, 0x40U,
                    0x00U, 0x04U, 0x03U, 0xCFU, 0xCFU, 0x00U, 0x64U, 0x40U, 0x23U,
                    0x67U, 0x01U, 0x00U, 0x02U, 0x00U, 0xCFU, 0xCFU, 0x00U, 0x64U,
                    0x40U, 0x4BU, 0x5AU, 0x00U, 0x00U, 0x02U, 0x01U, 0xCFU, 0xCFU,
                    0x00U, 0x24U, 0x40U, 0x69U, 0x78U, 0x00U, 0x00U, 0x00U, 0x00U,
                    0xCFU, 0xCFU, 0x00U, 0x44U),
    ST7102_DSI_LONG(0U, 0xA6U, 0x30U, 0x00U, 0x24U, 0x77U, 0x36U, 0x00U, 0x37U, 0x00U,
                    0x5CU, 0xCFU, 0x02U, 0xE4U, 0x99U, 0x00U, 0x0BU, 0x00U, 0x0BU,
                    0xCFU, 0x5CU, 0x02U, 0xA4U, 0x11U, 0x00U, 0x00U, 0x00U, 0x00U,
                    0x5CU, 0xCFU, 0x00U, 0xACU, 0x11U, 0x00U, 0x00U, 0x00U, 0x00U,
                    0x5CU, 0xCFU, 0x00U, 0x00U, 0x06U, 0x00U, 0x00U, 0x00U, 0x00U),
    ST7102_DSI_LONG(0U, 0xA7U, 0x19U, 0x19U, 0x00U, 0x64U, 0x40U, 0x05U, 0x14U, 0x40U,
                    0x00U, 0x04U, 0x03U, 0x5CU, 0xCFU, 0x00U, 0x64U, 0x40U, 0x23U,
                    0x67U, 0x01U, 0x00U, 0x02U, 0x00U, 0x5CU, 0xCFU, 0x00U, 0x64U,
                    0x40U, 0x4BU, 0x5AU, 0x00U, 0x00U, 0x02U, 0x01U, 0x5CU, 0xCFU,
                    0x00U, 0x24U, 0x40U, 0x69U, 0x78U, 0x00U, 0x00U, 0x00U, 0x00U,
                    0x5CU, 0xCFU, 0x00U, 0x44U),
    ST7102_DSI_LONG(0U, 0xACU, 0x13U, 0x10U, 0x01U, 0x00U, 0x1CU, 0x12U, 0x02U, 0x1BU,
                    0x18U, 0x09U, 0x19U, 0x1AU, 0x1BU, 0x1BU, 0x18U, 0x1BU, 0x0BU,
                    0x11U, 0x00U, 0x02U, 0x1CU, 0x0AU, 0x02U, 0x18U, 0x18U, 0x08U,
                    0x19U, 0x1AU, 0x1BU, 0x1BU, 0x18U, 0x1BU, 0xFFU, 0xFFU, 0xFFU,
                    0xFFU, 0x00U),
    ST7102_DSI_LONG(0U, 0xADU, 0xCCU, 0x40U, 0x46U, 0x11U, 0x04U, 0x5CU, 0xCFU),
    ST7102_DSI_LONG(0U, 0xE8U, 0x30U, 0x07U, 0x00U, 0xEBU, 0xEBU, 0x9CU, 0x00U, 0xE2U,
                    0x04U, 0x00U, 0x00U, 0x00U, 0x00U, 0xEFU),
    ST7102_DSI_LONG(0U, 0xE9U, 0x3CU, 0x7FU, 0x08U, 0x0CU, 0x1AU, 0x7AU, 0x22U, 0x1AU,
                    0x33U),
    ST7102_DSI_LONG(0U, 0x75U, 0x03U, 0x04U),
    ST7102_DSI_LONG(0U, 0xE7U, 0x8BU, 0x3CU, 0x00U, 0x0CU, 0xF0U, 0x5DU, 0x00U, 0x5DU,
                    0x05U, 0x5DU, 0x00U, 0x5DU, 0x00U, 0xFFU, 0x00U, 0x08U, 0x7BU,
                    0x00U, 0x00U, 0xC8U, 0x6AU, 0x5AU, 0x08U, 0x1AU, 0x3CU, 0x00U,
                    0x91U, 0x01U, 0xCCU, 0x01U, 0x7FU, 0xF0U, 0x22U),
    ST7102_DSI_LONG(0U, 0xC8U, 0x00U, 0x00U, 0x15U, 0x26U, 0x44U, 0x00U, 0x78U, 0x03U,
                    0xBEU, 0x06U, 0x11U, 0x1CU, 0x09U, 0x8AU, 0x03U, 0x21U, 0xD4U,
                    0x01U, 0x11U, 0x0FU, 0x22U, 0x4AU, 0x0FU, 0x8FU, 0x0AU, 0x32U,
                    0xF0U, 0x0AU, 0x41U, 0x0DU, 0xF3U, 0x80U, 0x0DU, 0xAEU, 0xC5U,
                    0x03U, 0xC4U),
    ST7102_DSI_LONG(0U, 0xC9U, 0x00U, 0x00U, 0x15U, 0x26U, 0x44U, 0x00U, 0x78U, 0x03U,
                    0xBEU, 0x06U, 0x11U, 0x1CU, 0x09U, 0x8AU, 0x03U, 0x21U, 0xD4U,
                    0x01U, 0x11U, 0x0FU, 0x22U, 0x4AU, 0x0FU, 0x8FU, 0x0AU, 0x32U,
                    0xF0U, 0x0AU, 0x41U, 0x0DU, 0xF3U, 0x80U, 0x0DU, 0xAEU, 0xC5U,
                    0x03U, 0xC4U),
    ST7102_DSI_SHORT0(150000U, 0x11U),
    ST7102_DSI_SHORT0(50000U, 0x29U),
};

static const lcd_panel_t lcd_panel_st7102 = {
    .name = "st7102",
    .timing = {
        .refresh_hz   = 46,
        .pixclock_hz  = 0,
        .hactive      = 480,
        .vactive      = 854,
        .hfront_porch = 40,
        .hback_porch  = 40,
        .hsync_len    = 5,
        .vfront_porch = 112,
        .vback_porch  = 6,
        .vsync_len    = 5,
    },
    .default_fb_format = FB_PIXEL_FORMAT_ARGB8888,
    .interface         = LCD_PANEL_IF_DSI,
    .output_format     = LCD_PANEL_OUT_RGB888,
    /* These parallel fields do not program the DSI link. Keep them consistent
     * with the vendor's zero-initialised TFT fields: RGB order, both edges at
     * the zero value, and all TFT control levels active low. */
    .tft = {
        .mode               = LCD_PANEL_TFT_24BITS,
        .even_line_order    = LCD_PANEL_ORDER_RGB,
        .odd_line_order     = LCD_PANEL_ORDER_RGB,
        .pixclk_edge        = LCD_PANEL_EDGE_FALLING,
        .data_enable_active = LCD_PANEL_LEVEL_LOW,
        .hsync_active       = LCD_PANEL_LEVEL_LOW,
        .vsync_active       = LCD_PANEL_LEVEL_LOW,
    },
    .dsi = {
        .lane_count           = 2,
        .virtual_channel      = 0,
        .byte_clock_hz        = 0,
        .command_delay_us     = 0U,
        .max_hs_to_lp_cycles  = 100,
        .max_lp_to_hs_cycles  = 40,
        .max_bta_cycles       = 4095,
        .color_coding         = LCD_PANEL_DSI_COLOR_24BIT,
        .data_enable_polarity = LCD_PANEL_EDGE_RISING,
        .hsync_active         = LCD_PANEL_LEVEL_LOW,
        .vsync_active         = LCD_PANEL_LEVEL_LOW,
        .video_mode           = LCD_PANEL_DSI_VIDEO_BURST_SYNC_PULSES,
        .color_mode_polarity  = LCD_PANEL_EDGE_RISING,
        .shutdown_polarity    = LCD_PANEL_EDGE_RISING,
        .clk_mode             = LCD_PANEL_DSI_CLK_CONTINUOUS,
        .exit_lp_mode         = 0U,
        .color_type_18bit     = LCD_PANEL_DSI_18BIT_PACKED,
        .slcd_te_mode         = LCD_PANEL_TE_DISABLED,
        .slcd_te_edge         = LCD_PANEL_TE_EDGE_FRONT,
    },
    .physical_width_mm     = 62,
    .physical_height_mm    = 110,
    .dsi_init_packets      = st7102_init_packets,
    .dsi_init_packet_count = sizeof(st7102_init_packets) / sizeof(st7102_init_packets[0]),
    .dsi_init_includes     = LCD_PANEL_DSI_INIT_INCLUDES_SLEEP_OUT |
                             LCD_PANEL_DSI_INIT_INCLUDES_DISPLAY_ON,
    .ops                   = &st7102_ops,
    .user_ctx              = NULL,
};

const lcd_panel_t *lcd_st7102_get_panel(void)
{
    return &lcd_panel_st7102;
}
