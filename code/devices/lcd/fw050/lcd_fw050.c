/**
 * @file lcd_fw050.c
 * @brief FW050 720x1280 MIPI DSI panel driver.
 */
#include "lcd_fw050.h"

#include "im_check.h"
#include "os/thread.h"

#define FW050_DSI_COMMAND_DELAY_US 10U

#define FW050_DSI_LONG2(command, value)                                                           \
    {                                                                                             \
        .packet_type = LCD_PANEL_DSI_PACKET_DCS_LONG_WRITE, .cmd0_or_wc_lsb = 2U, .cmd1_or_wc_msb = 0U, \
        .payload = (const uint8_t[]){(command), (value)}, .payload_len = 2U                       \
    }

#define FW050_DSI_LONG4(command, value0, value1, value2)                                          \
    {                                                                                             \
        .packet_type = LCD_PANEL_DSI_PACKET_DCS_LONG_WRITE, .cmd0_or_wc_lsb = 4U, .cmd1_or_wc_msb = 0U, \
        .payload = (const uint8_t[]){(command), (value0), (value1), (value2)}, .payload_len = 4U  \
    }

typedef struct {
    lcd_fw050_pin_config_t pin_cfg;
    bool pins_configured;
} fw050_state_t;

static fw050_state_t s_state;

static bool fw050_signal_is_valid(const im_gpio_signal_t *signal)
{
    return signal->port == IM_GPIO_PORT_INVALID ||
           ((signal->port >= IM_GPIO_PORT_A) &&
            (signal->port <= IM_GPIO_PORT_E) &&
            (signal->pin_index < IM_GPIO_PIN_COUNT));
}

error_code_t lcd_fw050_set_pins(const lcd_fw050_pin_config_t *cfg)
{
    IM_PARAM_CHECK(cfg != NULL);

    if (s_state.pins_configured) {
        return IM_ERR_ALREADY_EXISTS;
    }

    IM_PARAM_CHECK(fw050_signal_is_valid(&cfg->rst));
    IM_PARAM_CHECK(cfg->rst.port != IM_GPIO_PORT_INVALID);
    IM_PARAM_CHECK(fw050_signal_is_valid(&cfg->pwr));

    s_state.pin_cfg = *cfg;
    s_state.pins_configured = true;
    return IM_OK;
}

static error_code_t fw050_init(const lcd_panel_t *panel)
{
    (void)panel;
    return IM_OK;
}

static error_code_t fw050_power_on(const lcd_panel_t *panel)
{
    (void)panel;

    IM_STATE_CHECK_RETURN(IM_CHECK_SCOPE_STATE, s_state.pins_configured, IM_ERR_NOT_READY);

    if (s_state.pin_cfg.pwr.port != IM_GPIO_PORT_INVALID) {
        im_gpio_signal_disable(&s_state.pin_cfg.pwr);
        im_gpio_signal_enable(&s_state.pin_cfg.pwr);
        os_msleep(5U);
    }

    im_gpio_signal_disable(&s_state.pin_cfg.rst);
    os_msleep(5U);
    im_gpio_signal_enable(&s_state.pin_cfg.rst);
    os_msleep(5U);
    im_gpio_signal_disable(&s_state.pin_cfg.rst);
    os_msleep(120U);

    return IM_OK;
}

static error_code_t fw050_power_off(const lcd_panel_t *panel)
{
    (void)panel;

    IM_STATE_CHECK_RETURN(IM_CHECK_SCOPE_STATE, s_state.pins_configured, IM_ERR_NOT_READY);

    im_gpio_signal_disable(&s_state.pin_cfg.rst);
    if (s_state.pin_cfg.pwr.port != IM_GPIO_PORT_INVALID) {
        im_gpio_signal_disable(&s_state.pin_cfg.pwr);
    }

    return IM_OK;
}

static const lcd_panel_ops_t fw050_ops = {
    .init      = fw050_init,
    .power_on  = fw050_power_on,
    .power_off = fw050_power_off,
};

static const lcd_panel_dsi_packet_t fw050_init_packets[] = {
    FW050_DSI_LONG4(0xFFU, 0x98U, 0x81U, 0x03U),
    FW050_DSI_LONG2(0x01U, 0x00U),
    FW050_DSI_LONG2(0x02U, 0x00U),
    FW050_DSI_LONG2(0x03U, 0x73U),
    FW050_DSI_LONG2(0x04U, 0x00U),
    FW050_DSI_LONG2(0x05U, 0x00U),
    FW050_DSI_LONG2(0x06U, 0x0AU),
    FW050_DSI_LONG2(0x07U, 0x00U),
    FW050_DSI_LONG2(0x08U, 0x00U),
    FW050_DSI_LONG2(0x09U, 0x01U),
    FW050_DSI_LONG2(0x0AU, 0x00U),
    FW050_DSI_LONG2(0x0BU, 0x00U),
    FW050_DSI_LONG2(0x0CU, 0x01U),
    FW050_DSI_LONG2(0x0DU, 0x00U),
    FW050_DSI_LONG2(0x0EU, 0x00U),
    FW050_DSI_LONG2(0x0FU, 0x1DU),
    FW050_DSI_LONG2(0x10U, 0x1DU),
    FW050_DSI_LONG2(0x11U, 0x00U),
    FW050_DSI_LONG2(0x12U, 0x00U),
    FW050_DSI_LONG2(0x13U, 0x00U),
    FW050_DSI_LONG2(0x14U, 0x00U),
    FW050_DSI_LONG2(0x15U, 0x00U),
    FW050_DSI_LONG2(0x16U, 0x00U),
    FW050_DSI_LONG2(0x17U, 0x00U),
    FW050_DSI_LONG2(0x18U, 0x00U),
    FW050_DSI_LONG2(0x19U, 0x00U),
    FW050_DSI_LONG2(0x1AU, 0x00U),
    FW050_DSI_LONG2(0x1BU, 0x00U),
    FW050_DSI_LONG2(0x1CU, 0x00U),
    FW050_DSI_LONG2(0x1DU, 0x00U),
    FW050_DSI_LONG2(0x1EU, 0x40U),
    FW050_DSI_LONG2(0x1FU, 0x80U),
    FW050_DSI_LONG2(0x20U, 0x06U),
    FW050_DSI_LONG2(0x21U, 0x02U),
    FW050_DSI_LONG2(0x22U, 0x00U),
    FW050_DSI_LONG2(0x23U, 0x00U),
    FW050_DSI_LONG2(0x24U, 0x00U),
    FW050_DSI_LONG2(0x25U, 0x00U),
    FW050_DSI_LONG2(0x26U, 0x00U),
    FW050_DSI_LONG2(0x27U, 0x00U),
    FW050_DSI_LONG2(0x28U, 0x33U),
    FW050_DSI_LONG2(0x29U, 0x03U),
    FW050_DSI_LONG2(0x2AU, 0x00U),
    FW050_DSI_LONG2(0x2BU, 0x00U),
    FW050_DSI_LONG2(0x2CU, 0x00U),
    FW050_DSI_LONG2(0x2DU, 0x00U),
    FW050_DSI_LONG2(0x2EU, 0x00U),
    FW050_DSI_LONG2(0x2FU, 0x00U),
    FW050_DSI_LONG2(0x30U, 0x00U),
    FW050_DSI_LONG2(0x31U, 0x00U),
    FW050_DSI_LONG2(0x32U, 0x00U),
    FW050_DSI_LONG2(0x33U, 0x00U),
    FW050_DSI_LONG2(0x34U, 0x04U),
    FW050_DSI_LONG2(0x35U, 0x00U),
    FW050_DSI_LONG2(0x36U, 0x00U),
    FW050_DSI_LONG2(0x37U, 0x00U),
    FW050_DSI_LONG2(0x38U, 0x3CU),
    FW050_DSI_LONG2(0x39U, 0x00U),
    FW050_DSI_LONG2(0x3AU, 0x40U),
    FW050_DSI_LONG2(0x3BU, 0x40U),
    FW050_DSI_LONG2(0x3CU, 0x00U),
    FW050_DSI_LONG2(0x3DU, 0x00U),
    FW050_DSI_LONG2(0x3EU, 0x00U),
    FW050_DSI_LONG2(0x3FU, 0x00U),
    FW050_DSI_LONG2(0x40U, 0x00U),
    FW050_DSI_LONG2(0x41U, 0x00U),
    FW050_DSI_LONG2(0x42U, 0x00U),
    FW050_DSI_LONG2(0x43U, 0x00U),
    FW050_DSI_LONG2(0x44U, 0x00U),
    FW050_DSI_LONG2(0x50U, 0x01U),
    FW050_DSI_LONG2(0x51U, 0x23U),
    FW050_DSI_LONG2(0x52U, 0x45U),
    FW050_DSI_LONG2(0x53U, 0x67U),
    FW050_DSI_LONG2(0x54U, 0x89U),
    FW050_DSI_LONG2(0x55U, 0xABU),
    FW050_DSI_LONG2(0x56U, 0x01U),
    FW050_DSI_LONG2(0x57U, 0x23U),
    FW050_DSI_LONG2(0x58U, 0x45U),
    FW050_DSI_LONG2(0x59U, 0x67U),
    FW050_DSI_LONG2(0x5AU, 0x89U),
    FW050_DSI_LONG2(0x5BU, 0xABU),
    FW050_DSI_LONG2(0x5CU, 0xCDU),
    FW050_DSI_LONG2(0x5DU, 0xEFU),
    FW050_DSI_LONG2(0x5EU, 0x11U),
    FW050_DSI_LONG2(0x5FU, 0x01U),
    FW050_DSI_LONG2(0x60U, 0x00U),
    FW050_DSI_LONG2(0x61U, 0x15U),
    FW050_DSI_LONG2(0x62U, 0x14U),
    FW050_DSI_LONG2(0x63U, 0x0EU),
    FW050_DSI_LONG2(0x64U, 0x0FU),
    FW050_DSI_LONG2(0x65U, 0x0CU),
    FW050_DSI_LONG2(0x66U, 0x0DU),
    FW050_DSI_LONG2(0x67U, 0x06U),
    FW050_DSI_LONG2(0x68U, 0x02U),
    FW050_DSI_LONG2(0x69U, 0x07U),
    FW050_DSI_LONG2(0x6AU, 0x02U),
    FW050_DSI_LONG2(0x6BU, 0x02U),
    FW050_DSI_LONG2(0x6CU, 0x02U),
    FW050_DSI_LONG2(0x6DU, 0x02U),
    FW050_DSI_LONG2(0x6EU, 0x02U),
    FW050_DSI_LONG2(0x6FU, 0x02U),
    FW050_DSI_LONG2(0x70U, 0x02U),
    FW050_DSI_LONG2(0x71U, 0x02U),
    FW050_DSI_LONG2(0x72U, 0x02U),
    FW050_DSI_LONG2(0x73U, 0x02U),
    FW050_DSI_LONG2(0x74U, 0x02U),
    FW050_DSI_LONG2(0x75U, 0x01U),
    FW050_DSI_LONG2(0x76U, 0x00U),
    FW050_DSI_LONG2(0x77U, 0x14U),
    FW050_DSI_LONG2(0x78U, 0x15U),
    FW050_DSI_LONG2(0x79U, 0x0EU),
    FW050_DSI_LONG2(0x7AU, 0x0FU),
    FW050_DSI_LONG2(0x7BU, 0x0CU),
    FW050_DSI_LONG2(0x7CU, 0x0DU),
    FW050_DSI_LONG2(0x7DU, 0x06U),
    FW050_DSI_LONG2(0x7EU, 0x02U),
    FW050_DSI_LONG2(0x7FU, 0x07U),
    FW050_DSI_LONG2(0x80U, 0x02U),
    FW050_DSI_LONG2(0x81U, 0x02U),
    FW050_DSI_LONG2(0x82U, 0x02U),
    FW050_DSI_LONG2(0x83U, 0x02U),
    FW050_DSI_LONG2(0x84U, 0x02U),
    FW050_DSI_LONG2(0x85U, 0x02U),
    FW050_DSI_LONG2(0x86U, 0x02U),
    FW050_DSI_LONG2(0x87U, 0x02U),
    FW050_DSI_LONG2(0x88U, 0x02U),
    FW050_DSI_LONG2(0x89U, 0x02U),
    FW050_DSI_LONG2(0x8AU, 0x02U),
    FW050_DSI_LONG4(0xFFU, 0x98U, 0x81U, 0x04U),
    FW050_DSI_LONG2(0x00U, 0x80U),
    FW050_DSI_LONG2(0x6CU, 0x15U),
    FW050_DSI_LONG2(0x6EU, 0x2AU),
    FW050_DSI_LONG2(0x6FU, 0x33U),
    FW050_DSI_LONG2(0x8DU, 0x14U),
    FW050_DSI_LONG2(0x87U, 0xBAU),
    FW050_DSI_LONG2(0x26U, 0x76U),
    FW050_DSI_LONG2(0xB2U, 0xD1U),
    FW050_DSI_LONG2(0xB5U, 0x06U),
    FW050_DSI_LONG2(0x3AU, 0x24U),
    FW050_DSI_LONG2(0x35U, 0x1FU),
    FW050_DSI_LONG2(0x32U, 0x05U),
    FW050_DSI_LONG2(0x33U, 0x00U),
    FW050_DSI_LONG2(0x7AU, 0x0FU),
    FW050_DSI_LONG4(0xFFU, 0x98U, 0x81U, 0x01U),
    FW050_DSI_LONG2(0x22U, 0x0AU),
    FW050_DSI_LONG2(0x31U, 0x00U),
    FW050_DSI_LONG2(0x53U, 0x9CU),
    FW050_DSI_LONG2(0x55U, 0x9CU),
    FW050_DSI_LONG2(0xB7U, 0x03U),
    FW050_DSI_LONG2(0x50U, 0xA0U),
    FW050_DSI_LONG2(0x51U, 0xA0U),
    FW050_DSI_LONG2(0x60U, 0x22U),
    FW050_DSI_LONG2(0x61U, 0x00U),
    FW050_DSI_LONG2(0x62U, 0x19U),
    FW050_DSI_LONG2(0x63U, 0x00U),
    FW050_DSI_LONG2(0xA0U, 0x08U),
    FW050_DSI_LONG2(0xA1U, 0x19U),
    FW050_DSI_LONG2(0xA2U, 0x20U),
    FW050_DSI_LONG2(0xA3U, 0x12U),
    FW050_DSI_LONG2(0xA4U, 0x13U),
    FW050_DSI_LONG2(0xA5U, 0x24U),
    FW050_DSI_LONG2(0xA6U, 0x19U),
    FW050_DSI_LONG2(0xA7U, 0x19U),
    FW050_DSI_LONG2(0xA8U, 0x6BU),
    FW050_DSI_LONG2(0xA9U, 0x1AU),
    FW050_DSI_LONG2(0xAAU, 0x27U),
    FW050_DSI_LONG2(0xABU, 0x62U),
    FW050_DSI_LONG2(0xACU, 0x18U),
    FW050_DSI_LONG2(0xADU, 0x15U),
    FW050_DSI_LONG2(0xAEU, 0x4CU),
    FW050_DSI_LONG2(0xAFU, 0x22U),
    FW050_DSI_LONG2(0xB0U, 0x25U),
    FW050_DSI_LONG2(0xB1U, 0x5BU),
    FW050_DSI_LONG2(0xB2U, 0x6FU),
    FW050_DSI_LONG2(0xB3U, 0x39U),
    FW050_DSI_LONG2(0xC0U, 0x08U),
    FW050_DSI_LONG2(0xC1U, 0x0DU),
    FW050_DSI_LONG2(0xC2U, 0x19U),
    FW050_DSI_LONG2(0xC3U, 0x0CU),
    FW050_DSI_LONG2(0xC4U, 0x0CU),
    FW050_DSI_LONG2(0xC5U, 0x1FU),
    FW050_DSI_LONG2(0xC6U, 0x13U),
    FW050_DSI_LONG2(0xC7U, 0x1AU),
    FW050_DSI_LONG2(0xC8U, 0x5DU),
    FW050_DSI_LONG2(0xC9U, 0x1BU),
    FW050_DSI_LONG2(0xCAU, 0x26U),
    FW050_DSI_LONG2(0xCBU, 0x5BU),
    FW050_DSI_LONG2(0xCCU, 0x19U),
    FW050_DSI_LONG2(0xCDU, 0x18U),
    FW050_DSI_LONG2(0xCEU, 0x4CU),
    FW050_DSI_LONG2(0xCFU, 0x22U),
    FW050_DSI_LONG2(0xD0U, 0x2DU),
    FW050_DSI_LONG2(0xD1U, 0x5DU),
    FW050_DSI_LONG2(0xD2U, 0x6BU),
    FW050_DSI_LONG2(0xD3U, 0x39U),
    FW050_DSI_LONG4(0xFFU, 0x98U, 0x81U, 0x00U),
};

static const lcd_panel_t lcd_panel_fw050 = {
    .name = "fw050",
    .timing = {
        .refresh_hz   = 60,
        .pixclock_hz  = 0,
        .hactive      = 720,
        .vactive      = 1280,
        .hfront_porch = 100,
        .hback_porch  = 120,
        .hsync_len    = 10,
        .vfront_porch = 20,
        .vback_porch  = 25,
        .vsync_len    = 10,
    },
    .default_fb_format = FB_PIXEL_FORMAT_ARGB8888,
    .interface         = LCD_PANEL_IF_DSI,
    .output_format     = LCD_PANEL_OUT_RGB888,
    .tft = {
        .mode               = LCD_PANEL_TFT_24BITS,
        .even_line_order    = LCD_PANEL_ORDER_RGB,
        .odd_line_order     = LCD_PANEL_ORDER_RGB,
        .pixclk_edge        = LCD_PANEL_EDGE_RISING,
        .data_enable_active = LCD_PANEL_LEVEL_HIGH,
        .hsync_active       = LCD_PANEL_LEVEL_LOW,
        .vsync_active       = LCD_PANEL_LEVEL_LOW,
    },
    .dsi = {
        .lane_count           = 2,
        .virtual_channel      = 0,
        .byte_clock_hz        = 0,
        /* ILI9881C limits RGB888 to 850 Mbit/s per lane.  With 2 lanes and
         * 24 bpp the computed byte clock would be 120 MHz (960 Mbit/s), so the
         * link runs at the 100 MHz limit instead: 800 Mbit/s per lane. */
        .max_byte_clock_hz    = 100000000U,
        .command_delay_us     = FW050_DSI_COMMAND_DELAY_US,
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
    .dsi_init_packets      = fw050_init_packets,
    .dsi_init_packet_count = sizeof(fw050_init_packets) / sizeof(fw050_init_packets[0]),
    .ops                   = &fw050_ops,
    .user_ctx              = NULL,
};

const lcd_panel_t *lcd_fw050_get_panel(void)
{
    return &lcd_panel_fw050;
}
