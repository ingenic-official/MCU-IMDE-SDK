/**
 * @file lcd_fl7707n.c
 * @brief FL7707N panel power sequencing, reset control, native scan timing and
 *        the DSI initialization packet table.
 */
#include "lcd_fl7707n.h"

#include "im_check.h"
#include "im_log.h"
#include "im_time.h"
#include "im_utils.h"

#define FL7707N_DCS_LONG(...)                                                          \
    {                                                                                  \
        .packet_type    = LCD_PANEL_DSI_PACKET_DCS_LONG_WRITE,                         \
        .cmd0_or_wc_lsb = (uint8_t)(sizeof((const uint8_t[]){__VA_ARGS__}) & 0xFFU),    \
        .cmd1_or_wc_msb = (uint8_t)(sizeof((const uint8_t[]){__VA_ARGS__}) >> 8U),      \
        .payload        = (const uint8_t[]){__VA_ARGS__},                              \
        .payload_len    = sizeof((const uint8_t[]){__VA_ARGS__}),                      \
    }

#define FL7707N_DCS_SHORT1(command, value)                                             \
    {                                                                                  \
        .packet_type    = LCD_PANEL_DSI_PACKET_DCS_SHORT_WRITE_1_PARAM,                \
        .cmd0_or_wc_lsb = (command),                                                   \
        .cmd1_or_wc_msb = (value),                                                     \
    }

#define FL7707N_DCS_SHORT0(command, delay_us)                                          \
    {                                                                                  \
        .packet_type    = LCD_PANEL_DSI_PACKET_DCS_SHORT_WRITE_0_PARAM,                \
        .cmd0_or_wc_lsb = (command),                                                   \
        .delay_after_us = (delay_us),                                                  \
    }

static const lcd_panel_dsi_packet_t s_fl7707n_init[] = {
    FL7707N_DCS_LONG(0xB9U, 0xF1U, 0x12U, 0x87U),
    FL7707N_DCS_LONG(0xB2U, 0xE0U, 0x05U, 0x78U),
    FL7707N_DCS_LONG(0xB3U, 0x10U, 0x10U, 0x28U, 0x28U, 0x03U, 0xFFU, 0x00U, 0x00U, 0x00U, 0x00U),
    FL7707N_DCS_SHORT1(0xB4U, 0x80U),
    FL7707N_DCS_LONG(0xB5U, 0x12U, 0x12U),
    FL7707N_DCS_LONG(0xB6U, 0x60U, 0x60U),
    FL7707N_DCS_LONG(0xB8U, 0x26U, 0x22U, 0xF0U, 0x13U),
    FL7707N_DCS_LONG(0xBAU, FL7707N_2LANE_BA, 0x81U, 0x05U, 0xF9U, 0x0EU, 0x0EU, 0x20U, 0x00U,
                     0x00U, 0x00U, 0x00U, 0x00U, 0x00U, 0x00U, 0x44U, 0x25U, 0x00U, 0x91U, 0x0AU,
                     0x00U, 0x00U, 0x01U, 0x4FU, 0x01U, 0x00U, 0x00U, 0x37U),
    FL7707N_DCS_SHORT1(0xBCU, 0x47U),
    FL7707N_DCS_LONG(0xBFU, 0x02U, 0x10U, 0x00U, 0x80U, 0x04U),
    FL7707N_DCS_LONG(0xC0U, 0x73U, 0x73U, 0x50U, 0x50U, 0xA0U, 0x00U, 0x12U, 0x70U, 0x00U),
    FL7707N_DCS_LONG(0xC1U, 0x86U, 0x80U, 0x32U, 0x32U, 0x77U, 0xF2U, 0x77U, 0x77U, 0xCCU, 0xCCU,
                     0xFFU, 0xFFU, 0x11U, 0x11U, 0x00U, 0x00U, 0x32U),
    FL7707N_DCS_LONG(0xC7U, 0x10U, 0x00U, 0x0AU, 0x00U, 0x00U, 0x00U, 0x00U, 0x00U, 0xEDU, 0xC5U,
                     0x00U, 0xA5U),
    FL7707N_DCS_LONG(0xC8U, 0x10U, 0x40U, 0x1EU, 0x03U),
    FL7707N_DCS_SHORT1(0xCCU, 0x0BU),
    FL7707N_DCS_LONG(0xE0U, 0x00U, 0x0CU, 0x12U, 0x2CU, 0x3DU, 0x3FU, 0x4BU, 0x41U, 0x07U, 0x0CU,
                     0x0EU, 0x12U, 0x14U, 0x13U, 0x14U, 0x13U, 0x1BU, 0x00U, 0x0CU, 0x12U, 0x2CU,
                     0x3DU, 0x3FU, 0x4BU, 0x41U, 0x07U, 0x0CU, 0x0EU, 0x12U, 0x14U, 0x13U, 0x14U,
                     0x13U, 0x1BU),
    FL7707N_DCS_LONG(0xE1U, 0x11U, 0x11U, 0x91U, 0x00U, 0x00U, 0x00U, 0x00U),
    FL7707N_DCS_LONG(0xE3U, 0x07U, 0x07U, 0x0BU, 0x0BU, 0x0BU, 0x0BU, 0x00U, 0x00U, 0x00U, 0x00U,
                     0xFFU, 0x04U, 0xC0U, 0x10U),
    FL7707N_DCS_LONG(0xE9U, 0xC8U, 0x10U, 0x08U, 0x07U, 0x86U, 0x80U, 0x40U, 0x12U, 0x31U, 0x23U,
                     0x4FU, 0x86U, 0x80U, 0x40U, 0x47U, 0x08U, 0x00U, 0x00U, 0x00U, 0x00U, 0x00U,
                     0x00U, 0x00U, 0x02U, 0x66U, 0x00U, 0x00U, 0x00U, 0x88U, 0x88U, 0x88U, 0x88U,
                     0x88U, 0x88U, 0x88U, 0x88U, 0x88U, 0x88U, 0x88U, 0x80U, 0x1FU, 0x82U, 0x3BU,
                     0xA4U, 0x88U, 0x32U, 0x10U, 0x76U, 0x54U, 0x88U, 0x00U, 0x00U, 0x00U, 0x01U,
                     0x00U, 0x00U, 0x00U, 0x00U, 0x00U, 0x00U, 0x00U, 0x00U, 0x00U),
    FL7707N_DCS_LONG(0xEAU, 0x96U, 0x12U, 0x00U, 0x00U, 0x00U, 0xB4U, 0x00U, 0x00U, 0x00U, 0x00U,
                     0x00U, 0x00U, 0x88U, 0x88U, 0x88U, 0x88U, 0x88U, 0x88U, 0x88U, 0x88U, 0x88U,
                     0x88U, 0x88U, 0x83U, 0x28U, 0xF1U, 0x0BU, 0xA4U, 0x88U, 0x45U, 0x67U, 0x01U,
                     0x23U, 0x88U, 0x23U, 0x20U, 0x00U, 0x00U, 0x57U, 0x00U, 0x00U, 0x00U, 0x00U,
                     0x00U, 0x00U, 0x00U, 0x00U, 0x00U, 0x00U, 0x00U, 0x00U, 0x00U, 0x00U, 0x00U,
                     0x40U, 0x80U, 0x40U, 0x40U, 0x80U, 0x40U, 0x00U),
    FL7707N_DCS_LONG(0xEFU, 0xFFU, 0xFFU, 0x01U),
    FL7707N_DCS_SHORT0(0x11U, 250000U),
    FL7707N_DCS_SHORT0(0x29U, 50000U),
};

#undef FL7707N_DCS_LONG
#undef FL7707N_DCS_SHORT1
#undef FL7707N_DCS_SHORT0

typedef struct {
    im_gpio_signal_t power;
    im_gpio_signal_t reset;
} fl7707n_pins_t;

static fl7707n_pins_t s_panel_pins;
static bool s_pins_bound;

error_code_t lcd_fl7707n_set_pins(const lcd_fl7707n_pin_config_t *cfg)
{
    IM_PARAM_CHECK(cfg != NULL);
    IM_PARAM_CHECK(cfg->rst.port >= IM_GPIO_PORT_A && cfg->rst.port <= IM_GPIO_PORT_E);
    IM_PARAM_CHECK(cfg->rst.pin_index < IM_GPIO_PIN_COUNT);
    IM_PARAM_CHECK(cfg->pwr.port >= IM_GPIO_PORT_A && cfg->pwr.port <= IM_GPIO_PORT_E);
    IM_PARAM_CHECK(cfg->pwr.pin_index < IM_GPIO_PIN_COUNT);
    if (s_pins_bound) { return IM_ERR_ALREADY_EXISTS; }
    s_panel_pins.reset = cfg->rst;
    s_panel_pins.power = cfg->pwr;
    s_pins_bound = true;
    return IM_OK;
}

error_code_t lcd_fl7707n_cut_panel_power(const lcd_panel_t *panel)
{
    const fl7707n_pins_t *pins;
    error_code_t ret;

    IM_PARAM_CHECK(panel != NULL);
    IM_STATE_CHECK_RETURN(IM_CHECK_SCOPE_STATE, s_pins_bound, IM_ERR_NOT_READY);
    pins = panel->user_ctx;
    IM_PARAM_CHECK(pins != NULL);
    ret = im_gpio_signal_enable(&pins->reset);

    /* Hold RSTB low so the panel is not back-powered through the reset pin. */
    return ret == IM_OK ? im_gpio_signal_disable(&pins->power) : ret;
}

static error_code_t fl7707n_power_on(const lcd_panel_t *panel)
{
    IM_PARAM_CHECK(panel != NULL);
    IM_STATE_CHECK_RETURN(IM_CHECK_SCOPE_STATE, s_pins_bound, IM_ERR_NOT_READY);
    const fl7707n_pins_t *pins = panel->user_ctx;
    IM_PARAM_CHECK(pins != NULL);
    error_code_t ret = im_gpio_signal_enable(&pins->reset);

    if (ret != IM_OK) {
        return ret;
    }
    ret = im_gpio_signal_enable(&pins->power);
    if (ret != IM_OK) {
        return ret;
    }
    /* Keep reset asserted while power rises, then leave the panel time to
     * accept its first packet. */
    sys_time_delay_ms(5U);
    ret = im_gpio_signal_disable(&pins->reset);
    if (ret != IM_OK) {
        error_code_t off = lcd_fl7707n_cut_panel_power(panel);
        if (off != IM_OK) {
            IM_LOGE("FL7707N: power rollback ret=%d", (int)off);
        }
        return ret;
    }
    sys_time_delay_ms(5U);
    return IM_OK;
}

static error_code_t fl7707n_power_off(const lcd_panel_t *panel)
{
    /* The framebuffer has already sent Sleep In; wait for the panel to leave
     * scan before the supply is cut. */
    sys_time_delay_ms(120U);
    return lcd_fl7707n_cut_panel_power(panel);
}

static const lcd_panel_ops_t s_panel_ops = {
    .power_on  = fl7707n_power_on,
    .power_off = fl7707n_power_off,
};

static const lcd_panel_t s_panel = {
    .name = "FL7707N",
    /* Diagnostic input format; DSI transport remains RGB888. */
    .default_fb_format = FB_PIXEL_FORMAT_ARGB8888,
    .interface         = LCD_PANEL_IF_DSI,
    .output_format     = LCD_PANEL_OUT_RGB888,
    /* 600 transmitted columns: 84 black + 432 visible + 84 black. */
    .timing = {
        /* Customer porch timing; pixel clock is derived from the refresh
         * rate: 690 * 1968 * 25 = 33948000 Hz. */
        .pixclock_hz  = 0U,
        .refresh_hz   = 25U,
        .hactive      = LCD_FL7707N_HOST_WIDTH,
        .vactive      = 1920U,
        .hfront_porch = 40U,
        .hback_porch  = 40U,
        .hsync_len    = 10U,
        .vfront_porch = 20U,
        .vback_porch  = 20U,
        .vsync_len    = 8U,
    },
    .tft = {
        .mode               = LCD_PANEL_TFT_24BITS,
        .even_line_order    = LCD_PANEL_ORDER_RGB,
        .odd_line_order     = LCD_PANEL_ORDER_RGB,
        .pixclk_edge        = LCD_PANEL_EDGE_RISING,
        .data_enable_active = LCD_PANEL_LEVEL_HIGH,
        .hsync_active       = LCD_PANEL_LEVEL_HIGH,
        .vsync_active       = LCD_PANEL_LEVEL_HIGH,
    },
    .dsi = {
        .lane_count           = 2U,
        .color_coding         = LCD_PANEL_DSI_COLOR_24BIT,
        .video_mode           = LCD_PANEL_DSI_VIDEO_BURST_SYNC_PULSES,
        .clk_mode             = LCD_PANEL_DSI_CLK_CONTINUOUS,
        .data_enable_polarity = LCD_PANEL_EDGE_RISING,
        .hsync_active         = LCD_PANEL_LEVEL_LOW,
        .vsync_active         = LCD_PANEL_LEVEL_LOW,
        .color_mode_polarity  = LCD_PANEL_EDGE_RISING,
        .shutdown_polarity    = LCD_PANEL_EDGE_RISING,
        .max_hs_to_lp_cycles  = 100U,
        .max_lp_to_hs_cycles  = 40U,
        .max_bta_cycles       = 4095U,
    },
    .dsi_init_packets      = s_fl7707n_init,
    .dsi_init_packet_count = IM_ARRAY_SIZE(s_fl7707n_init),
    .dsi_init_includes     = LCD_PANEL_DSI_INIT_INCLUDES_SLEEP_OUT |
                             LCD_PANEL_DSI_INIT_INCLUDES_DISPLAY_ON,
    .ops                   = &s_panel_ops,
    .user_ctx              = &s_panel_pins,
};

const lcd_panel_t *lcd_fl7707n_get_panel(void)
{
    return &s_panel;
}
