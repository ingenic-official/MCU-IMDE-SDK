/**
 * @file lcd_tft050_v30a05t.c
 * @brief TFT050_V30A05T 480x854 MIPI DSI panel driver (ST7701S controller).
 *
 * Ported from the vendor G32S10X driver
 * (devices/lcd/g32s10x/lcd_tft050_v30a05t.c). The panel runs its own
 * sleep-out/display-on sequence, so the init table contains 0x11 and 0x29 and
 * declares that with LCD_PANEL_DSI_INIT_INCLUDES_*; the fb middleware then
 * only enters video mode after the table has been sent.
 */
#include "lcd_tft050_v30a05t.h"

#include "im_check.h"
#include "im_log.h"
#include "os/thread.h"

#define TFT050_DSI_LONG(delay_us, ...)                                                            \
    {                                                                                             \
        .packet_type    = LCD_PANEL_DSI_PACKET_DCS_LONG_WRITE,                                    \
        .cmd0_or_wc_lsb = (uint8_t)(sizeof((const uint8_t[]){__VA_ARGS__}) & 0xFFU),              \
        .cmd1_or_wc_msb = (uint8_t)((sizeof((const uint8_t[]){__VA_ARGS__}) >> 8U) & 0xFFU),      \
        .payload        = (const uint8_t[]){__VA_ARGS__},                                         \
        .payload_len    = sizeof((const uint8_t[]){__VA_ARGS__}),                                 \
        .delay_after_us = (delay_us),                                                             \
    }

#define TFT050_DSI_SHORT0(delay_us, command)                                                      \
    {                                                                                             \
        .packet_type    = LCD_PANEL_DSI_PACKET_DCS_SHORT_WRITE_0_PARAM,                           \
        .cmd0_or_wc_lsb = (command),                                                              \
        .payload_len    = 0U,                                                                     \
        .delay_after_us = (delay_us),                                                             \
    }

#define TFT050_DSI_SHORT1(delay_us, command, value)                                               \
    {                                                                                             \
        .packet_type    = LCD_PANEL_DSI_PACKET_DCS_SHORT_WRITE_1_PARAM,                           \
        .cmd0_or_wc_lsb = (command),                                                              \
        .cmd1_or_wc_msb = (value),                                                                \
        .payload_len    = 0U,                                                                     \
        .delay_after_us = (delay_us),                                                             \
    }

typedef struct {
    lcd_tft050_v30a05t_pin_config_t pin_cfg;
    bool pins_configured;
} tft050_state_t;

static tft050_state_t s_state;

static bool tft050_signal_is_valid(const im_gpio_signal_t *signal)
{
    return signal->port == IM_GPIO_PORT_INVALID ||
           ((signal->port >= IM_GPIO_PORT_A) &&
            (signal->port <= IM_GPIO_PORT_E) &&
            (signal->pin_index < IM_GPIO_PIN_COUNT));
}

error_code_t lcd_tft050_v30a05t_set_pins(const lcd_tft050_v30a05t_pin_config_t *cfg)
{
    IM_PARAM_CHECK(cfg != NULL);

    if (s_state.pins_configured) {
        return IM_ERR_ALREADY_EXISTS;
    }

    IM_PARAM_CHECK(tft050_signal_is_valid(&cfg->rst));
    IM_PARAM_CHECK(cfg->rst.port != IM_GPIO_PORT_INVALID);
    IM_PARAM_CHECK(tft050_signal_is_valid(&cfg->pwr));

    s_state.pin_cfg = *cfg;
    s_state.pins_configured = true;
    return IM_OK;
}

static error_code_t tft050_init(const lcd_panel_t *panel)
{
    (void)panel;
    return IM_OK;
}

/*
 * Vendor power-on: power rail on, then reset high 5 ms, low 5 ms, high 120 ms.
 * The reset signal is active low (enable drives low), so "disable" releases it.
 */
static error_code_t tft050_power_on(const lcd_panel_t *panel)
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
            IM_LOGE("TFT050: LCD power switch failed ret=%d", (int)ret);
            return ret;
        }
        os_msleep(5U);
    }

    ret = im_gpio_signal_disable(&s_state.pin_cfg.rst);
    if (ret != IM_OK) {
        IM_LOGE("TFT050: reset release failed ret=%d", (int)ret);
        return ret;
    }
    os_msleep(5U);
    ret = im_gpio_signal_enable(&s_state.pin_cfg.rst);
    if (ret != IM_OK) {
        IM_LOGE("TFT050: reset assert failed ret=%d", (int)ret);
        return ret;
    }
    os_msleep(5U);
    ret = im_gpio_signal_disable(&s_state.pin_cfg.rst);
    if (ret != IM_OK) {
        IM_LOGE("TFT050: reset release failed ret=%d", (int)ret);
        return ret;
    }
    os_msleep(120U);

    return IM_OK;
}

static error_code_t tft050_power_off(const lcd_panel_t *panel)
{
    error_code_t ret;
    error_code_t pwr_ret = IM_OK;

    (void)panel;

    IM_STATE_CHECK_RETURN(IM_CHECK_SCOPE_STATE, s_state.pins_configured, IM_ERR_NOT_READY);

    ret = im_gpio_signal_enable(&s_state.pin_cfg.rst);
    if (s_state.pin_cfg.pwr.port != IM_GPIO_PORT_INVALID) {
        pwr_ret = im_gpio_signal_disable(&s_state.pin_cfg.pwr);
    }
    if (ret != IM_OK) {
        IM_LOGE("TFT050: reset assert failed ret=%d", (int)ret);
        return ret;
    }
    if (pwr_ret != IM_OK) {
        IM_LOGE("TFT050: LCD power switch failed ret=%d", (int)pwr_ret);
    }

    return pwr_ret;
}

static const lcd_panel_ops_t tft050_ops = {
    .init      = tft050_init,
    .power_on  = tft050_power_on,
    .power_off = tft050_power_off,
};

/*
 * Vendor init sequence, kept byte-for-byte:
 *   cmd_list  (22 packets) -> 10 ms
 *   cmd_list1 (17 packets, ends with DCS 0x11) -> 120 ms
 *   cmd_list2 (2 packets) -> 10 ms
 *   display_on (3 packets, ends with DCS 0x29)
 */
static const lcd_panel_dsi_packet_t tft050_init_packets[] = {
    /* cmd_list */
    TFT050_DSI_LONG(0U, 0xFFU, 0x77U, 0x01U, 0x00U, 0x00U, 0x13U),
    TFT050_DSI_SHORT1(0U, 0xEFU, 0x08U),
    TFT050_DSI_LONG(0U, 0xFFU, 0x77U, 0x01U, 0x00U, 0x00U, 0x10U),
    TFT050_DSI_LONG(0U, 0xC0U, 0xE9U, 0x03U),
    TFT050_DSI_LONG(0U, 0xC1U, 0x11U, 0x02U),
    TFT050_DSI_LONG(0U, 0xC2U, 0x07U, 0x06U),
    TFT050_DSI_SHORT1(0U, 0xCCU, 0x18U),
    TFT050_DSI_LONG(0U, 0xB0U, 0x00U, 0x0DU, 0x14U, 0x0DU, 0x10U, 0x05U, 0x02U, 0x08U,
                    0x08U, 0x1EU, 0x05U, 0x13U, 0x11U, 0xA3U, 0x29U, 0x18U),
    TFT050_DSI_LONG(0U, 0xB1U, 0x00U, 0x0CU, 0x14U, 0x0CU, 0x10U, 0x05U, 0x03U, 0x08U,
                    0x07U, 0x20U, 0x05U, 0x13U, 0x11U, 0xA4U, 0x29U, 0x18U),
    TFT050_DSI_LONG(0U, 0xFFU, 0x77U, 0x01U, 0x00U, 0x00U, 0x11U),
    TFT050_DSI_SHORT1(0U, 0xB0U, 0x6CU),
    TFT050_DSI_SHORT1(0U, 0xB1U, 0x4DU),
    TFT050_DSI_SHORT1(0U, 0xB2U, 0x89U),
    TFT050_DSI_SHORT1(0U, 0xB3U, 0x80U),
    TFT050_DSI_SHORT1(0U, 0xB5U, 0x4EU),
    TFT050_DSI_SHORT1(0U, 0xB7U, 0x85U),
    TFT050_DSI_SHORT1(0U, 0xB8U, 0x20U),
    TFT050_DSI_LONG(0U, 0xB9U, 0x10U, 0x13U),
    TFT050_DSI_SHORT1(0U, 0xC0U, 0x09U),
    TFT050_DSI_SHORT1(0U, 0xC1U, 0x78U),
    TFT050_DSI_SHORT1(0U, 0xC2U, 0x78U),
    TFT050_DSI_SHORT1(10000U, 0xD0U, 0x88U),

    /* cmd_list1 (gamma, GIP; sleep-out last) */
    TFT050_DSI_LONG(0U, 0xE0U, 0x00U, 0x00U, 0x02U),
    TFT050_DSI_LONG(0U, 0xE1U, 0x08U, 0x00U, 0x0AU, 0x00U, 0x07U, 0x00U, 0x09U, 0x00U,
                    0x00U, 0x33U, 0x33U),
    TFT050_DSI_LONG(0U, 0xE2U, 0x00U, 0x00U, 0x00U, 0x00U, 0x00U, 0x00U, 0x00U, 0x00U,
                    0x00U, 0x00U, 0x00U, 0x00U, 0x00U),
    TFT050_DSI_LONG(0U, 0xE3U, 0x00U, 0x00U, 0x33U, 0x33U),
    TFT050_DSI_LONG(0U, 0xE4U, 0x44U, 0x44U),
    TFT050_DSI_LONG(0U, 0xE5U, 0x0EU, 0x60U, 0xA0U, 0xA0U, 0x10U, 0x60U, 0xA0U, 0xA0U,
                    0x0AU, 0x60U, 0xA0U, 0xA0U, 0x0CU, 0x60U, 0xA0U, 0xA0U),
    TFT050_DSI_LONG(0U, 0xE6U, 0x00U, 0x00U, 0x33U, 0x33U),
    TFT050_DSI_LONG(0U, 0xE7U, 0x44U, 0x44U),
    TFT050_DSI_LONG(0U, 0xE8U, 0x0DU, 0x60U, 0xA0U, 0xA0U, 0x0FU, 0x60U, 0xA0U, 0xA0U,
                    0x09U, 0x60U, 0xA0U, 0xA0U, 0x0BU, 0x60U, 0xA0U, 0xA0U),
    TFT050_DSI_LONG(0U, 0xEBU, 0x02U, 0x01U, 0xE4U, 0xE4U, 0x44U, 0x00U, 0x40U),
    TFT050_DSI_LONG(0U, 0xECU, 0x02U, 0x01U),
    TFT050_DSI_LONG(0U, 0xEDU, 0xABU, 0x89U, 0x76U, 0x54U, 0x01U, 0xFFU, 0xFFU, 0xFFU,
                    0xFFU, 0xFFU, 0xFFU, 0x10U, 0x45U, 0x67U, 0x98U, 0xBAU),
    TFT050_DSI_LONG(0U, 0xEFU, 0x08U, 0x08U, 0x08U, 0x45U, 0x3FU, 0x54U),
    TFT050_DSI_LONG(0U, 0xFFU, 0x77U, 0x01U, 0x00U, 0x00U, 0x13U),
    TFT050_DSI_LONG(0U, 0xE8U, 0x00U, 0x0EU),
    TFT050_DSI_LONG(0U, 0xFFU, 0x77U, 0x01U, 0x00U, 0x00U, 0x00U),
    TFT050_DSI_SHORT0(120000U, 0x11U),

    /* cmd_list2 */
    TFT050_DSI_LONG(0U, 0xFFU, 0x77U, 0x01U, 0x00U, 0x00U, 0x13U),
    TFT050_DSI_LONG(10000U, 0xE8U, 0x00U, 0x0CU),

    /* display_on */
    TFT050_DSI_LONG(0U, 0xE8U, 0x00U, 0x00U),
    TFT050_DSI_LONG(0U, 0xFFU, 0x77U, 0x01U, 0x00U, 0x00U, 0x00U),
    TFT050_DSI_SHORT0(0U, 0x29U),
};

static const lcd_panel_t lcd_panel_tft050_v30a05t = {
    .name = "tft050_v30a05t",
    .timing = {
        .refresh_hz   = 25,
        .pixclock_hz  = 0,
        .hactive      = 480,
        .vactive      = 854,
        .hfront_porch = 60,
        .hback_porch  = 60,
        .hsync_len    = 10,
        .vfront_porch = 5,
        .vback_porch  = 5,
        .vsync_len    = 8,
    },
    .default_fb_format = FB_PIXEL_FORMAT_ARGB8888,
    .interface         = LCD_PANEL_IF_DSI,
    .output_format     = LCD_PANEL_OUT_RGB888,
    /* The vendor leaves the parallel TFT fields at zero: RGB order, pixel
     * clock sampled on the falling edge, DE/HS/VS active low. */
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
    .dsi_init_packets      = tft050_init_packets,
    .dsi_init_packet_count = sizeof(tft050_init_packets) / sizeof(tft050_init_packets[0]),
    .dsi_init_includes     = LCD_PANEL_DSI_INIT_INCLUDES_SLEEP_OUT |
                             LCD_PANEL_DSI_INIT_INCLUDES_DISPLAY_ON,
    .ops                   = &tft050_ops,
    .user_ctx              = NULL,
};

const lcd_panel_t *lcd_tft050_v30a05t_get_panel(void)
{
    return &lcd_panel_tft050_v30a05t;
}
