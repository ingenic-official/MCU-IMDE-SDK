/**
 * @file lcd_kwh035.c
 * @brief KWH035 3.5" 320x480 Smart LCD panel driver (8080 DBI, MCU 8/16-bit).
 */

#include "lcd_kwh035.h"

#include "im_check.h"
#include "os/thread.h"

/* Driver state -- BSP-provided signal mapping. */
typedef struct {
    lcd_kwh035_pin_config_t pin_cfg;
    bool pins_configured;
} kwh035_state_t;

static kwh035_state_t s_state = {0};

static bool kwh035_signal_is_valid(const im_gpio_signal_t *signal)
{
    return signal->port == IM_GPIO_PORT_INVALID ||
           ((signal->port >= IM_GPIO_PORT_A) &&
            (signal->port <= IM_GPIO_PORT_E) &&
            (signal->pin_index < IM_GPIO_PIN_COUNT));
}

error_code_t lcd_kwh035_set_pins(const lcd_kwh035_pin_config_t *cfg)
{
    IM_PARAM_CHECK(cfg != NULL);

    if (s_state.pins_configured)
        return IM_ERR_ALREADY_EXISTS;

    IM_PARAM_CHECK(kwh035_signal_is_valid(&cfg->cs));
    IM_PARAM_CHECK(kwh035_signal_is_valid(&cfg->rst));
    IM_PARAM_CHECK(kwh035_signal_is_valid(&cfg->pwr));

    s_state.pin_cfg = *cfg;
    s_state.pins_configured = true;
    return IM_OK;
}

static error_code_t kwh035_init(const lcd_panel_t *panel)
{
    (void)panel;
    return IM_OK;
}

static error_code_t kwh035_power_on(const lcd_panel_t *panel)
{
    (void)panel;

    IM_STATE_CHECK_RETURN(IM_CHECK_SCOPE_STATE, s_state.pins_configured, IM_ERR_NOT_READY);

    /* CS inactive before power sequence. */
    if (s_state.pin_cfg.cs.port != IM_GPIO_PORT_INVALID)
        im_gpio_signal_disable(&s_state.pin_cfg.cs);

    /* PWR active */
    if (s_state.pin_cfg.pwr.port != IM_GPIO_PORT_INVALID) {
        im_gpio_signal_disable(&s_state.pin_cfg.pwr);
        im_gpio_signal_enable(&s_state.pin_cfg.pwr);
    }

    /* RST inactive */
    if (s_state.pin_cfg.rst.port != IM_GPIO_PORT_INVALID)
        im_gpio_signal_disable(&s_state.pin_cfg.rst);

    os_msleep(20U);

    /* RST active -> reset pulse */
    if (s_state.pin_cfg.rst.port != IM_GPIO_PORT_INVALID)
        im_gpio_signal_enable(&s_state.pin_cfg.rst);

    os_msleep(120U);

    /* RST inactive -- release reset */
    if (s_state.pin_cfg.rst.port != IM_GPIO_PORT_INVALID)
        im_gpio_signal_disable(&s_state.pin_cfg.rst);

    /* CS active -- panel selected. */
    if (s_state.pin_cfg.cs.port != IM_GPIO_PORT_INVALID)
        im_gpio_signal_enable(&s_state.pin_cfg.cs);

    return IM_OK;
}

static error_code_t kwh035_power_off(const lcd_panel_t *panel)
{
    (void)panel;

    /* CS inactive. */
    if (s_state.pin_cfg.cs.port != IM_GPIO_PORT_INVALID)
        im_gpio_signal_disable(&s_state.pin_cfg.cs);

    /* PWR inactive. */
    if (s_state.pin_cfg.pwr.port != IM_GPIO_PORT_INVALID)
        im_gpio_signal_disable(&s_state.pin_cfg.pwr);

    return IM_OK;
}

static const lcd_panel_ops_t kwh035_ops = {
    .init      = kwh035_init,
    .power_on  = kwh035_power_on,
    .power_off = kwh035_power_off,
};

/* Smart LCD initialisation table */
static const lcd_panel_smart_entry_t kwh035_init_table[] = {
    /* Positive Gamma Control */
    { LCD_PANEL_SMART_COMMAND,  0xE0 },
    { LCD_PANEL_SMART_PARAM,    0x00 },
    { LCD_PANEL_SMART_PARAM,    0x07 },
    { LCD_PANEL_SMART_PARAM,    0x10 },
    { LCD_PANEL_SMART_PARAM,    0x09 },
    { LCD_PANEL_SMART_PARAM,    0x17 },
    { LCD_PANEL_SMART_PARAM,    0x0B },
    { LCD_PANEL_SMART_PARAM,    0x40 },
    { LCD_PANEL_SMART_PARAM,    0x8A },
    { LCD_PANEL_SMART_PARAM,    0x4B },
    { LCD_PANEL_SMART_PARAM,    0x0A },
    { LCD_PANEL_SMART_PARAM,    0x0D },
    { LCD_PANEL_SMART_PARAM,    0x0F },
    { LCD_PANEL_SMART_PARAM,    0x15 },
    { LCD_PANEL_SMART_PARAM,    0x16 },
    { LCD_PANEL_SMART_PARAM,    0x0F },

    /* Negative Gamma Control */
    { LCD_PANEL_SMART_COMMAND,  0xE1 },
    { LCD_PANEL_SMART_PARAM,    0x00 },
    { LCD_PANEL_SMART_PARAM,    0x1A },
    { LCD_PANEL_SMART_PARAM,    0x1B },
    { LCD_PANEL_SMART_PARAM,    0x02 },
    { LCD_PANEL_SMART_PARAM,    0x0D },
    { LCD_PANEL_SMART_PARAM,    0x05 },
    { LCD_PANEL_SMART_PARAM,    0x30 },
    { LCD_PANEL_SMART_PARAM,    0x35 },
    { LCD_PANEL_SMART_PARAM,    0x43 },
    { LCD_PANEL_SMART_PARAM,    0x02 },
    { LCD_PANEL_SMART_PARAM,    0x0A },
    { LCD_PANEL_SMART_PARAM,    0x09 },
    { LCD_PANEL_SMART_PARAM,    0x32 },
    { LCD_PANEL_SMART_PARAM,    0x36 },
    { LCD_PANEL_SMART_PARAM,    0x0F },

    /* Frame Rate Control: 60 Hz */
    { LCD_PANEL_SMART_COMMAND,  0xB1 },
    { LCD_PANEL_SMART_PARAM,    0xA0 },

    /* Display Inversion Control: 2-dot inversion */
    { LCD_PANEL_SMART_COMMAND,  0xB4 },
    { LCD_PANEL_SMART_PARAM,    0x02 },

    /* Power Control 1 */
    { LCD_PANEL_SMART_COMMAND,  0xC0 },
    { LCD_PANEL_SMART_PARAM,    0x17 },
    { LCD_PANEL_SMART_PARAM,    0x15 },

    /* Power Control 2 */
    { LCD_PANEL_SMART_COMMAND,  0xC1 },
    { LCD_PANEL_SMART_PARAM,    0x41 },

    /* VCOM Control */
    { LCD_PANEL_SMART_COMMAND,  0xC5 },
    { LCD_PANEL_SMART_PARAM,    0x00 },
    { LCD_PANEL_SMART_PARAM,    0x0A },
    { LCD_PANEL_SMART_PARAM,    0x80 },

    /* Display Function Control */
    { LCD_PANEL_SMART_COMMAND,  0xB6 },
    { LCD_PANEL_SMART_PARAM,    0x02 },

    /*
     * Column / Page address set.
     *
     *   { LCD_PANEL_SMART_COMMAND,  0x2A },  // Column Address Set
     *   { LCD_PANEL_SMART_PARAM,    0x00 },  // XS[15:8] = 0
     *   { LCD_PANEL_SMART_PARAM,    0x00 },  // XS[7:0]  = 0
     *   { LCD_PANEL_SMART_PARAM,    0x01 },  // XE[15:8] = 1
     *   { LCD_PANEL_SMART_PARAM,    0x3F },  // XE[7:0]  = 0x3F (319)
     *
     *   { LCD_PANEL_SMART_COMMAND,  0x2B },  // Page Address Set
     *   { LCD_PANEL_SMART_PARAM,    0x00 },  // YS[15:8] = 0
     *   { LCD_PANEL_SMART_PARAM,    0x00 },  // YS[7:0]  = 0
     *   { LCD_PANEL_SMART_PARAM,    0x01 },  // YE[15:8] = 1
     *   { LCD_PANEL_SMART_PARAM,    0xDF },  // YE[7:0]  = 0xDF (479)
     *
     *   { LCD_PANEL_SMART_COMMAND,  0x36 },  // Memory Access Control
     *   { LCD_PANEL_SMART_PARAM,    0x28 },  // MX | BGR (alternative)
     */

    /* Memory Access Control: MX | BGR */
    { LCD_PANEL_SMART_COMMAND,  0x36 },
    { LCD_PANEL_SMART_PARAM,    0x48 },

    /* Pixel Format: 16-bit (RGB565) */
    { LCD_PANEL_SMART_COMMAND,  0x3A },
    { LCD_PANEL_SMART_PARAM,    0x55 },

    { LCD_PANEL_SMART_COMMAND,  0xE9 },
    { LCD_PANEL_SMART_PARAM,    0x00 },

    { LCD_PANEL_SMART_COMMAND,  0xF7 },
    { LCD_PANEL_SMART_PARAM,    0xA9 },
    { LCD_PANEL_SMART_PARAM,    0x51 },
    { LCD_PANEL_SMART_PARAM,    0x2C },
    { LCD_PANEL_SMART_PARAM,    0x82 },

#ifdef CONFIG_DEVICE_LCD_KWH035_USE_TE
    /* Tearing Effect Line ON */
    { LCD_PANEL_SMART_COMMAND,  0x35 },
    { LCD_PANEL_SMART_PARAM,    0x00 },
#endif

    /* Sleep Out */
    { LCD_PANEL_SMART_COMMAND,  0x11 },
    { LCD_PANEL_SMART_DELAY_US, 120000 },

    /* Display ON */
    { LCD_PANEL_SMART_COMMAND,  0x29 },
};

static const lcd_panel_t lcd_panel_kwh035 = {
    .name = "kwh035",
    .timing = {
        .refresh_hz   = 60,
        .pixclock_hz  = 0, /* auto-calculated */
        .hactive      = 320,
        .vactive      = 480,
        .hfront_porch = 0, /* SLCD: not used */
        .hback_porch  = 0,
        .hsync_len    = 0,
        .vfront_porch = 0,
        .vback_porch  = 0,
        .vsync_len    = 0,
    },
    .default_fb_format = FB_PIXEL_FORMAT_ARGB8888,
    .interface         = LCD_PANEL_IF_SLCD,
    .output_format     = LCD_PANEL_OUT_RGB565,
    .slcd = {
        .pixclock_when_init_hz = 320U * 480U * 3U, /* 460800 */
        .te_gpio               = -1,               /* TE via LCDC, not GPIO */
        .start_frame_command   = 0x2C,
        .dbi_type              = LCD_PANEL_DBI_8080,
#ifdef CONFIG_DEVICE_LCD_KWH035_DATA_WIDTH_16
        .data_width = LCD_PANEL_MCU_WIDTH_16BITS,
#else
        .data_width = LCD_PANEL_MCU_WIDTH_8BITS,
#endif
        .command_width     = LCD_PANEL_MCU_WIDTH_8BITS,
        .write_sample_edge = LCD_PANEL_EDGE_RISING,
        .dc_polarity       = LCD_PANEL_DC_CMD_LOW_DATA_HIGH,
#ifdef CONFIG_DEVICE_LCD_KWH035_USE_TE
        .te_mode = LCD_PANEL_TE_LCDC,
#else
        .te_mode = LCD_PANEL_TE_DISABLED,
#endif
        .te_active_edge    = LCD_PANEL_TE_EDGE_BACK,
        .te_inactive_level = LCD_PANEL_LEVEL_LOW,
    },
    .physical_width_mm      = 48,
    .physical_height_mm     = 73,
    .smart_init_table       = kwh035_init_table,
    .smart_init_table_count = sizeof(kwh035_init_table) / sizeof(kwh035_init_table[0]),
    .dsi_init_packets       = NULL,
    .dsi_init_packet_count  = 0,
    .ops                    = &kwh035_ops,
    .user_ctx               = NULL,
};

const lcd_panel_t *lcd_kwh035_get_panel(void)
{
    return &lcd_panel_kwh035;
}
