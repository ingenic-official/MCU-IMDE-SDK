/** GC9B72 320x386 one-lane RGB888 MIPI video panel. */
#include "lcd_gc9b72.h"

#include "im_check.h"
#include "im_log.h"
#include "os/thread.h"

/* Power/reset waits used by the validated module bring-up sequence. */
#define GC9B72_POWER_SETTLE_MS      20U
#define GC9B72_RESET_RELEASE_MS    120U

#define GC9B72_DSI_SHORT1(command, value)                                    \
    {                                                                       \
        .packet_type    = LCD_PANEL_DSI_PACKET_DCS_SHORT_WRITE_1_PARAM,     \
        .cmd0_or_wc_lsb = (command),                                        \
        .cmd1_or_wc_msb = (value),                                          \
    }

/* Use only in file-scope packet tables so the payload has static storage. */
#define GC9B72_DSI_LONG(...)                                                                     \
    {                                                                                           \
        .packet_type    = LCD_PANEL_DSI_PACKET_DCS_LONG_WRITE,                                  \
        .cmd0_or_wc_lsb = (uint8_t)(sizeof((const uint8_t[]){__VA_ARGS__}) & 0xFFU),            \
        .cmd1_or_wc_msb = (uint8_t)((sizeof((const uint8_t[]){__VA_ARGS__}) >> 8U) & 0xFFU),    \
        .payload        = (const uint8_t[]){__VA_ARGS__},                                       \
        .payload_len    = sizeof((const uint8_t[]){__VA_ARGS__}),                               \
    }

typedef struct {
    lcd_gc9b72_pin_config_t pins;
    bool pins_configured;
} gc9b72_state_t;

static gc9b72_state_t s_state;

static bool gc9b72_signal_is_valid(const im_gpio_signal_t *signal)
{
    /* im_gpio_port_t defines A through E; the GPIO API has no port count. */
    return ((signal->port >= IM_GPIO_PORT_A) && (signal->port <= IM_GPIO_PORT_E) &&
            (signal->pin_index < IM_GPIO_PIN_COUNT));
}

error_code_t lcd_gc9b72_set_pins(const lcd_gc9b72_pin_config_t *cfg)
{
    IM_PARAM_CHECK(cfg != NULL);
    IM_PARAM_CHECK(gc9b72_signal_is_valid(&cfg->rst) && !cfg->rst.active_level);
    IM_PARAM_CHECK((cfg->pwr.port == IM_GPIO_PORT_INVALID) ||
                   gc9b72_signal_is_valid(&cfg->pwr));

    if (s_state.pins_configured) {
        return IM_ERR_ALREADY_EXISTS;
    }

    s_state.pins = *cfg;
    s_state.pins_configured = true;
    return IM_OK;
}

static error_code_t gc9b72_init(const lcd_panel_t *panel)
{
    (void)panel;
    return IM_OK;
}

static error_code_t gc9b72_power_off(const lcd_panel_t *panel)
{
    error_code_t ret;

    (void)panel;
    IM_STATE_CHECK_RETURN(IM_CHECK_SCOPE_STATE, s_state.pins_configured, IM_ERR_NOT_READY);

    ret = im_gpio_signal_enable(&s_state.pins.rst);
    if (s_state.pins.pwr.port != IM_GPIO_PORT_INVALID) {
        const error_code_t pwr_ret = im_gpio_signal_disable(&s_state.pins.pwr);

        if (ret == IM_OK) {
            ret = pwr_ret;
        }
    }
    return ret;
}

static error_code_t gc9b72_power_on(const lcd_panel_t *panel)
{
    error_code_t ret;

    IM_STATE_CHECK_RETURN(IM_CHECK_SCOPE_STATE, s_state.pins_configured, IM_ERR_NOT_READY);

    /* Hold active-low RESET while the module's 3.3 V supply settles. */
    ret = im_gpio_signal_enable(&s_state.pins.rst);
    if ((ret == IM_OK) && (s_state.pins.pwr.port != IM_GPIO_PORT_INVALID)) {
        ret = im_gpio_signal_enable(&s_state.pins.pwr);
    }
    if (ret == IM_OK) {
        os_msleep(GC9B72_POWER_SETTLE_MS);
        ret = im_gpio_signal_disable(&s_state.pins.rst);
    }
    if (ret != IM_OK) {
        (void)gc9b72_power_off(panel);
        IM_LOGE("GC9B72: power/reset failed ret=%d", (int)ret);
        return ret;
    }

    os_msleep(GC9B72_RESET_RELEASE_MS);
    return IM_OK;
}

static const lcd_panel_ops_t s_gc9b72_ops = {
    .init      = gc9b72_init,
    .power_on  = gc9b72_power_on,
    .power_off = gc9b72_power_off,
};

/* Vendor GC9B72+1.85IPS_20230810_AN_For_ Mipi Video.C.
 * Keep this sequence intact for first light (including 0x84=0x33).
 * The alternate sunxi reference uses different tuning and is not mixed in.
 */
static const lcd_panel_dsi_packet_t s_gc9b72_init_packets[] = {
    { .packet_type = LCD_PANEL_DSI_PACKET_DCS_SHORT_WRITE_0_PARAM,
      .cmd0_or_wc_lsb = 0xfeU, .delay_after_us = 0U },
    { .packet_type = LCD_PANEL_DSI_PACKET_DCS_SHORT_WRITE_0_PARAM,
      .cmd0_or_wc_lsb = 0xefU, .delay_after_us = 0U },
    GC9B72_DSI_SHORT1(0x80, 0x19),
    GC9B72_DSI_SHORT1(0x81, 0x30),
    GC9B72_DSI_SHORT1(0x82, 0x09),
    GC9B72_DSI_SHORT1(0x83, 0x03),
    GC9B72_DSI_SHORT1(0x84, 0x33),
    GC9B72_DSI_SHORT1(0x89, 0x18),
    GC9B72_DSI_SHORT1(0x8A, 0x40),
    GC9B72_DSI_SHORT1(0x8B, 0x0A),
    GC9B72_DSI_SHORT1(0x3a, 0x07),
    GC9B72_DSI_SHORT1(0x36, 0x40),
    GC9B72_DSI_SHORT1(0xEC, 0x07),
    GC9B72_DSI_LONG(0x74, 0x00, 0x8f, 0x00, 0x00, 0x00, 0x00),
    GC9B72_DSI_SHORT1(0x98, 0x3E),
    GC9B72_DSI_SHORT1(0x99, 0x3E),
    GC9B72_DSI_LONG(0xA1, 0x01, 0x04),
    GC9B72_DSI_LONG(0xA2, 0x01, 0x04),
    GC9B72_DSI_SHORT1(0xCB, 0x02),
    GC9B72_DSI_LONG(0x7C, 0xB6, 0x24),
    GC9B72_DSI_SHORT1(0xAC, 0x44),
    GC9B72_DSI_SHORT1(0xF6, 0xC8),
    GC9B72_DSI_LONG(0xB5, 0x09, 0x09),
    GC9B72_DSI_LONG(0xEB, 0x01, 0x81),
    GC9B72_DSI_LONG(0x60, 0x38, 0x06, 0x13, 0x56),
    GC9B72_DSI_LONG(0x63, 0x38, 0x08, 0x13, 0x56),
    GC9B72_DSI_LONG(0x61, 0x3B, 0x1b, 0x58, 0x38),
    GC9B72_DSI_LONG(0x62, 0x3B, 0x1b, 0x58, 0x38),
    GC9B72_DSI_LONG(0x64, 0x38, 0x0a, 0x73, 0x16, 0x13, 0x56),
    GC9B72_DSI_LONG(0x66, 0x38, 0x0b, 0x73, 0x17, 0x13, 0x56),
    GC9B72_DSI_LONG(0x68, 0x00, 0x0B, 0x22, 0x0B, 0x22, 0x1C, 0x1C),
    GC9B72_DSI_LONG(0x69, 0x00, 0x0B, 0x26, 0x0B, 0x26, 0x1C, 0x1C),
    GC9B72_DSI_LONG(0x6A, 0x15, 0x00),
    GC9B72_DSI_LONG(0x6E, 0x08, 0x02, 0x1a, 0x00, 0x12, 0x12, 0x11, 0x11, 0x14, 0x14, 0x13, 0x13, 0x04, 0x19, 0x1e, 0x1d, 0x1d, 0x1e, 0x19, 0x04, 0x0b, 0x0b, 0x0c, 0x0c, 0x09, 0x09, 0x0a, 0x0a, 0x00, 0x1a, 0x01, 0x07),
    GC9B72_DSI_LONG(0x6C, 0xCC, 0x0C, 0xCC, 0x84, 0xCC, 0x04, 0x5F),
    GC9B72_DSI_SHORT1(0x7D, 0x72),
    GC9B72_DSI_LONG(0x70, 0x02, 0x03, 0x09, 0x07, 0x09, 0x03, 0x09, 0x07, 0x09, 0x03),
    GC9B72_DSI_LONG(0x90, 0x06, 0x06, 0x05, 0x06),
    GC9B72_DSI_LONG(0x93, 0x45, 0xFF, 0x00),
    GC9B72_DSI_SHORT1(0xC3, 0x15),
    GC9B72_DSI_SHORT1(0xC4, 0x36),
    GC9B72_DSI_SHORT1(0xC9, 0x3d),
    GC9B72_DSI_LONG(0xF0, 0x47, 0x07, 0x0A, 0x0A, 0x00, 0x29),
    GC9B72_DSI_LONG(0xF2, 0x47, 0x07, 0x0a, 0x0A, 0x00, 0x29),
    GC9B72_DSI_LONG(0xF1, 0x42, 0x91, 0x10, 0x2D, 0x2F, 0x6F),
    GC9B72_DSI_LONG(0xF3, 0x42, 0x91, 0x10, 0x2D, 0x2F, 0x6F),
    GC9B72_DSI_SHORT1(0xF9, 0x30),
    GC9B72_DSI_SHORT1(0xBE, 0x11),
    GC9B72_DSI_LONG(0xFB, 0x00, 0x00),
    GC9B72_DSI_LONG(0x73, 0x10, 0x03),
    GC9B72_DSI_SHORT1(0xB0, 0x81),
    GC9B72_DSI_SHORT1(0x35, 0x00),
    GC9B72_DSI_SHORT1(0xB4, 0x0A),
    { .packet_type = LCD_PANEL_DSI_PACKET_DCS_SHORT_WRITE_0_PARAM,
      .cmd0_or_wc_lsb = 0xFEU, .delay_after_us = 0U },
    { .packet_type = LCD_PANEL_DSI_PACKET_DCS_SHORT_WRITE_0_PARAM,
      .cmd0_or_wc_lsb = 0xEEU, .delay_after_us = 0U },
    { .packet_type = LCD_PANEL_DSI_PACKET_DCS_SHORT_WRITE_0_PARAM,
      .cmd0_or_wc_lsb = 0x11U, .delay_after_us = 120000U },
    { .packet_type = LCD_PANEL_DSI_PACKET_DCS_SHORT_WRITE_0_PARAM,
      .cmd0_or_wc_lsb = 0x29U, .delay_after_us = 120000U },
};

static const lcd_panel_t s_lcd_panel_gc9b72 = {
    .name = "gc9b72",
    .timing = {
        /* Vendor external porches; unlike sunxi, HBP/VBP exclude sync. */
        .refresh_hz   = 60U,
        .pixclock_hz  = 0U,
        .hactive      = 320U,
        .vactive      = 386U,
        .hfront_porch = 57U,
        .hback_porch  = 56U,
        .hsync_len    = 16U,
        .vfront_porch = 5U,
        .vback_porch  = 14U,
        .vsync_len    = 2U,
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
        .hsync_active       = LCD_PANEL_LEVEL_HIGH,
        .vsync_active       = LCD_PANEL_LEVEL_HIGH,
    },
    .dsi = {
        .lane_count           = 1U,
        .virtual_channel      = 0U,
        /* HAL derives the link clock from the actual pixel timing. */
        .byte_clock_hz        = 0U,
        .max_byte_clock_hz    = 0U,
        .command_delay_us     = 10U,
        .max_hs_to_lp_cycles  = 100U,
        .max_lp_to_hs_cycles  = 40U,
        .max_bta_cycles       = 4095U,
        .color_coding         = LCD_PANEL_DSI_COLOR_24BIT,
        /* DSI HAL uses EDGE_RISING for active-high DE, COLOR and SHUTDOWN. */
        .data_enable_polarity = LCD_PANEL_EDGE_RISING,
        .hsync_active         = LCD_PANEL_LEVEL_HIGH,
        .vsync_active         = LCD_PANEL_LEVEL_HIGH,
        .video_mode           = LCD_PANEL_DSI_VIDEO_BURST_SYNC_PULSES,
        .color_mode_polarity  = LCD_PANEL_EDGE_RISING,
        .shutdown_polarity    = LCD_PANEL_EDGE_RISING,
        .clk_mode             = LCD_PANEL_DSI_CLK_CONTINUOUS,
        .color_type_18bit     = LCD_PANEL_DSI_18BIT_PACKED,
        .slcd_te_mode         = LCD_PANEL_TE_DISABLED,
    },
    .physical_width_mm     = 29U,
    .physical_height_mm    = 35U,
    .dsi_init_packets      = s_gc9b72_init_packets,
    .dsi_init_packet_count = sizeof(s_gc9b72_init_packets) / sizeof(s_gc9b72_init_packets[0]),
    /* Vendor table contains both commands and the required waits. */
    .dsi_init_includes     = LCD_PANEL_DSI_INIT_INCLUDES_SLEEP_OUT |
                             LCD_PANEL_DSI_INIT_INCLUDES_DISPLAY_ON,
    .ops                   = &s_gc9b72_ops,
};

const lcd_panel_t *lcd_gc9b72_get_panel(void)
{
    return &s_lcd_panel_gc9b72;
}
