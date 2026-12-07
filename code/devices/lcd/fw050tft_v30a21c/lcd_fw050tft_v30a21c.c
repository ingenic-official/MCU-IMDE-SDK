/**
 * @file lcd_fw050tft_v30a21c.c
 * @brief fw050tft_v30a21c (dsi) 5 inch 1024x600 MIPI DSI panel driver.
 *
 * The module carries a JD9165BA controller.  The board configuration selects
 * whether the module is wired for one or two DSI data lanes.
 * Ported onto the lcd_panel_t API from the vendor driver lcd_jd9165ba.c.
 */
#include "lcd_fw050tft_v30a21c.h"

#include "hal_dsi.h"
#include "im_check.h"
#include "im_log.h"
#include "os/thread.h"

#ifdef CONFIG_DEVICE_LCD_FW050TFT_V30A21C_2LANE
#define FW050TFT_V30A21C_LANE_COUNT        2U
#define FW050TFT_V30A21C_LANE_CFG_VAL      0x11U
#else
#define FW050TFT_V30A21C_LANE_COUNT        1U
#define FW050TFT_V30A21C_LANE_CFG_VAL      0x10U
#endif

/* DCS short write, 1 parameter: Data0 = command, Data1 = parameter. */
#define FW050TFT_V30A21C_DSI_SHORT1(command, value)                            \
    {                                                                          \
        .packet_type = HAL_DSI_PACKET_DCS_SHORT_WRITE_1_PARAM,                 \
        .cmd0_or_wc_lsb = (command),                                           \
        .cmd1_or_wc_msb = (value),                                             \
        .payload = NULL,                                                       \
        .payload_len = 0U                                                      \
    }

/* DCS long write: word_count == payload byte count (first byte is the command). */
#define FW050TFT_V30A21C_DSI_LONG(word_count, ...)                             \
    {                                                                          \
        .packet_type = HAL_DSI_PACKET_DCS_LONG_WRITE,                          \
        .cmd0_or_wc_lsb = (word_count),                                        \
        .cmd1_or_wc_msb = 0U,                                                  \
        .payload = (const uint8_t[]){__VA_ARGS__},                             \
        .payload_len = (word_count)                                            \
    }

typedef struct {
    lcd_fw050tft_v30a21c_pin_config_t pin_cfg;
    bool pins_configured;
} fw050tft_v30a21c_state_t;

static fw050tft_v30a21c_state_t s_state;

static bool fw050tft_v30a21c_signal_is_valid(const im_gpio_signal_t *signal)
{
    return signal->port == IM_GPIO_PORT_INVALID ||
           ((signal->port >= IM_GPIO_PORT_A) &&
            (signal->port <= IM_GPIO_PORT_E) &&
            (signal->pin_index < IM_GPIO_PIN_COUNT));
}

error_code_t lcd_fw050tft_v30a21c_set_pins(const lcd_fw050tft_v30a21c_pin_config_t *cfg)
{
    IM_PARAM_CHECK(cfg != NULL);

    if (s_state.pins_configured) {
        return IM_ERR_ALREADY_EXISTS;
    }

    IM_PARAM_CHECK(fw050tft_v30a21c_signal_is_valid(&cfg->rst));
    IM_PARAM_CHECK(cfg->rst.port != IM_GPIO_PORT_INVALID);
    IM_PARAM_CHECK(fw050tft_v30a21c_signal_is_valid(&cfg->pwr));

    s_state.pin_cfg = *cfg;
    s_state.pins_configured = true;
    return IM_OK;
}

static error_code_t fw050tft_v30a21c_init(const lcd_panel_t *panel)
{
    (void)panel;
    return IM_OK;
}

static error_code_t fw050tft_v30a21c_power_on(const lcd_panel_t *panel)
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
            IM_LOGE("FW050TFT-V30A21C: LCD power switch failed ret=%d", (int)ret);
            return ret;
        }
        os_msleep(5U);
    }

    ret = im_gpio_signal_disable(&s_state.pin_cfg.rst);
    if (ret != IM_OK) {
        IM_LOGE("FW050TFT-V30A21C: reset assert failed ret=%d", (int)ret);
        return ret;
    }
    os_msleep(5U);

    ret = im_gpio_signal_enable(&s_state.pin_cfg.rst);
    if (ret != IM_OK) {
        IM_LOGE("FW050TFT-V30A21C: reset release failed ret=%d", (int)ret);
        return ret;
    }
    os_msleep(5U);

    ret = im_gpio_signal_disable(&s_state.pin_cfg.rst);
    if (ret != IM_OK) {
        IM_LOGE("FW050TFT-V30A21C: reset re-assert failed ret=%d", (int)ret);
        return ret;
    }
    os_msleep(120U);

    return IM_OK;
}

static error_code_t fw050tft_v30a21c_power_off(const lcd_panel_t *panel)
{
    error_code_t ret;
    error_code_t pwr_ret = IM_OK;

    (void)panel;

    IM_STATE_CHECK_RETURN(IM_CHECK_SCOPE_STATE, s_state.pins_configured, IM_ERR_NOT_READY);

    ret = im_gpio_signal_disable(&s_state.pin_cfg.rst);
    if (s_state.pin_cfg.pwr.port != IM_GPIO_PORT_INVALID) {
        pwr_ret = im_gpio_signal_disable(&s_state.pin_cfg.pwr);
    }

    /* Reset is the step that keeps the panel dark; report the power switch
     * failure only when reset itself succeeded, so the return value names the
     * first thing that went wrong. */
    if (ret == IM_OK) {
        ret = pwr_ret;
    }
    if (ret != IM_OK) {
        IM_LOGE("FW050TFT-V30A21C: power-off step failed ret=%d", (int)ret);
    }

    return ret;
}

static const lcd_panel_ops_t fw050tft_v30a21c_ops = {
    .init      = fw050tft_v30a21c_init,
    .power_on  = fw050tft_v30a21c_power_on,
    .power_off = fw050tft_v30a21c_power_off,
};

/* Init sequence copied from the reference driver.  Sleep-out (0x11) and
 * display-on (0x29) are appended by the fb middleware, so they are not listed
 * here (same split as the FW050 panel driver). */
static const lcd_panel_dsi_packet_t fw050tft_v30a21c_init_packets[] = {
    FW050TFT_V30A21C_DSI_SHORT1(0x30U, 0x00U),
    FW050TFT_V30A21C_DSI_LONG(0x05U, 0xF7U, 0x49U, 0x61U, 0x02U, 0x00U),
    FW050TFT_V30A21C_DSI_SHORT1(0x30U, 0x01U),
    FW050TFT_V30A21C_DSI_SHORT1(0x04U, 0x0CU),
    FW050TFT_V30A21C_DSI_SHORT1(0x0BU, FW050TFT_V30A21C_LANE_CFG_VAL),
    FW050TFT_V30A21C_DSI_SHORT1(0x20U, 0x04U),
    FW050TFT_V30A21C_DSI_SHORT1(0x1FU, 0x00U),
    FW050TFT_V30A21C_DSI_SHORT1(0x29U, 0x7EU),
    FW050TFT_V30A21C_DSI_SHORT1(0x2AU, 0x01U),
    FW050TFT_V30A21C_DSI_SHORT1(0x2BU, 0x7EU),
    FW050TFT_V30A21C_DSI_SHORT1(0x2CU, 0x01U),
    FW050TFT_V30A21C_DSI_SHORT1(0x30U, 0x02U),
    FW050TFT_V30A21C_DSI_SHORT1(0x00U, 0x05U),
    FW050TFT_V30A21C_DSI_SHORT1(0x01U, 0x26U),
    FW050TFT_V30A21C_DSI_SHORT1(0x03U, 0x12U),
    FW050TFT_V30A21C_DSI_SHORT1(0x04U, 0x0AU),
    FW050TFT_V30A21C_DSI_SHORT1(0x05U, 0x64U),
    FW050TFT_V30A21C_DSI_SHORT1(0x08U, 0x78U),
    FW050TFT_V30A21C_DSI_LONG(0x0CU, 0x0BU, 0x1FU, 0x1DU, 0x03U, 0x06U, 0x17U, 0x0BU, 0x08U,
                      0x03U, 0x0FU, 0x10U, 0x11U),
    FW050TFT_V30A21C_DSI_LONG(0x0CU, 0x0CU, 0x19U, 0x03U, 0x03U, 0x03U, 0x03U, 0x03U, 0x03U,
                      0x03U, 0x03U, 0x03U, 0x03U),
    FW050TFT_V30A21C_DSI_LONG(0x0CU, 0x0DU, 0x1EU, 0x1CU, 0x03U, 0x07U, 0x05U, 0x0BU, 0x09U,
                      0x03U, 0x0FU, 0x10U, 0x11U),
    FW050TFT_V30A21C_DSI_LONG(0x0CU, 0x0EU, 0x18U, 0x03U, 0x03U, 0x03U, 0x03U, 0x03U, 0x03U,
                      0x03U, 0x03U, 0x03U, 0x03U),
    FW050TFT_V30A21C_DSI_LONG(0x0CU, 0x0FU, 0x09U, 0x07U, 0x0BU, 0x1CU, 0x18U, 0x03U, 0x1EU,
                      0x03U, 0x0FU, 0x10U, 0x11U),
    FW050TFT_V30A21C_DSI_LONG(0x0CU, 0x10U, 0x05U, 0x03U, 0x03U, 0x03U, 0x03U, 0x03U, 0x03U,
                      0x03U, 0x03U, 0x03U, 0x03U),
    FW050TFT_V30A21C_DSI_LONG(0x0CU, 0x11U, 0x08U, 0x06U, 0x0BU, 0x1DU, 0x19U, 0x03U, 0x1FU,
                      0x03U, 0x0FU, 0x10U, 0x11U),
    FW050TFT_V30A21C_DSI_LONG(0x0CU, 0x12U, 0x17U, 0x03U, 0x03U, 0x03U, 0x03U, 0x03U, 0x03U,
                      0x03U, 0x03U, 0x03U, 0x03U),
    FW050TFT_V30A21C_DSI_LONG(0x05U, 0x13U, 0x00U, 0x00U, 0x00U, 0x00U),
    FW050TFT_V30A21C_DSI_LONG(0x05U, 0x14U, 0x00U, 0x00U, 0x00U, 0x00U),
    FW050TFT_V30A21C_DSI_LONG(0x05U, 0x15U, 0x00U, 0x00U, 0x41U, 0x41U),
    FW050TFT_V30A21C_DSI_SHORT1(0x18U, 0x92U),
    FW050TFT_V30A21C_DSI_LONG(0x03U, 0x1BU, 0x0FU, 0x04U),
    FW050TFT_V30A21C_DSI_SHORT1(0x30U, 0x06U),
    FW050TFT_V30A21C_DSI_LONG(0x0FU, 0x12U, 0x3FU, 0x2BU, 0x2DU, 0x3AU, 0x30U, 0x34U, 0x39U,
                      0x3BU, 0x3DU, 0x33U, 0x21U, 0x18U, 0x0DU, 0x00U),
    FW050TFT_V30A21C_DSI_LONG(0x0FU, 0x13U, 0x3FU, 0x2BU, 0x2DU, 0x3AU, 0x30U, 0x34U, 0x39U,
                      0x3CU, 0x3DU, 0x33U, 0x21U, 0x18U, 0x0DU, 0x00U),
    FW050TFT_V30A21C_DSI_SHORT1(0x30U, 0x0AU),
    FW050TFT_V30A21C_DSI_SHORT1(0x02U, 0x4FU),
    FW050TFT_V30A21C_DSI_SHORT1(0x0BU, 0x40U),
    FW050TFT_V30A21C_DSI_SHORT1(0x12U, 0x5AU),
    FW050TFT_V30A21C_DSI_SHORT1(0x13U, 0x3AU),
    FW050TFT_V30A21C_DSI_SHORT1(0x30U, 0x0DU),
    FW050TFT_V30A21C_DSI_SHORT1(0x0DU, 0x04U),
    FW050TFT_V30A21C_DSI_SHORT1(0x10U, 0x0CU),
    FW050TFT_V30A21C_DSI_SHORT1(0x11U, 0x16U),
    FW050TFT_V30A21C_DSI_SHORT1(0x12U, 0x16U),
    FW050TFT_V30A21C_DSI_SHORT1(0x13U, 0x0CU),
    FW050TFT_V30A21C_DSI_SHORT1(0x30U, 0x00U),
    /* COLMOD: RGB888, the format the DPU sends over this link. */
    FW050TFT_V30A21C_DSI_SHORT1(0x3AU, 0x77U),
    FW050TFT_V30A21C_DSI_SHORT1(0x36U, 0x00U),
};

static const lcd_panel_t lcd_panel_fw050tft_v30a21c = {
    .name = "fw050tft_v30a21c",
    .timing = {
        /* 0: derive the pixel clock from refresh_hz and the timing below, so
         * the DPU and the DSI host cannot disagree about the line time. */
        .refresh_hz   = 60,
        .pixclock_hz  = 0,
        .hactive      = 1024,
        .vactive      = 600,
        .hfront_porch = 352,
        .hback_porch  = 136,
        .hsync_len    = 24,
        .vfront_porch = 12,
        .vback_porch  = 21,
        .vsync_len    = 2,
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
        .lane_count           = FW050TFT_V30A21C_LANE_COUNT,
        .virtual_channel      = 0,
#ifdef CONFIG_DEVICE_LCD_FW050TFT_V30A21C_2LANE
        .byte_clock_hz        = 0U,
        .max_byte_clock_hz    = 132000000U,
#else
        /* Pinned, not derived: the 6/5 estimate for one 24bpp lane lands above
         * the 126 MHz this module accepts, so the HAL would clamp it and warn
         * on every boot.  max_byte_clock_hz states the same limit as a guard, so
         * a faster timing cannot silently exceed it either. */
        .byte_clock_hz        = 126000000U,
        .max_byte_clock_hz    = 126000000U,
#endif
        /* The vendor table changes pages with 0x30 between command groups, so
         * every packet gets a 10 us pause to let the controller latch it. */
        .command_delay_us     = 10U,
        .max_hs_to_lp_cycles  = 100,
        .max_lp_to_hs_cycles  = 40,
        .max_bta_cycles       = 4095,
        .color_coding         = LCD_PANEL_DSI_COLOR_24BIT,
        .data_enable_polarity = LCD_PANEL_EDGE_RISING,
        .hsync_active         = LCD_PANEL_LEVEL_HIGH,
        .vsync_active         = LCD_PANEL_LEVEL_HIGH,
        .video_mode           = LCD_PANEL_DSI_VIDEO_BURST_SYNC_PULSES,
        .color_mode_polarity  = LCD_PANEL_EDGE_RISING,
        .shutdown_polarity    = LCD_PANEL_EDGE_RISING,
        .clk_mode             = LCD_PANEL_DSI_CLK_CONTINUOUS,
        .exit_lp_mode         = 0U,
        .color_type_18bit     = LCD_PANEL_DSI_18BIT_PACKED,
        .slcd_te_mode         = LCD_PANEL_TE_DISABLED,
        .slcd_te_edge         = LCD_PANEL_TE_EDGE_FRONT,
    },
    /* Module outline as listed by the vendor driver, not measured here; the
     * active area is smaller, so this is only a hint for DPI scaling. */
    .physical_width_mm     = 121,
    .physical_height_mm    = 71,
    .dsi_init_packets      = fw050tft_v30a21c_init_packets,
    .dsi_init_packet_count = sizeof(fw050tft_v30a21c_init_packets) / sizeof(fw050tft_v30a21c_init_packets[0]),
    .ops                   = &fw050tft_v30a21c_ops,
    .user_ctx              = NULL,
};

const lcd_panel_t *lcd_fw050tft_v30a21c_get_panel(void)
{
    return &lcd_panel_fw050tft_v30a21c;
}
