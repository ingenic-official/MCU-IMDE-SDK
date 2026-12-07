/**
 * @file lcd_fw070tft_v40m12.c
 * @brief FW070TFT-V40M12 7 inch MIPI DSI panel driver (JD9165BA).
 */
#include "lcd_fw070tft_v40m12.h"

#include "im_check.h"
#include "im_log.h"
#include "os/thread.h"

/* Power/reset waits used by the validated module bring-up sequence. */
#define FW070_POWER_SETTLE_MS      20U
#define FW070_RESET_RELEASE_MS    120U

#define FW070_DSI_SHORT1(command, value)                                    \
    {                                                                       \
        .packet_type    = LCD_PANEL_DSI_PACKET_DCS_SHORT_WRITE_1_PARAM,     \
        .cmd0_or_wc_lsb = (command),                                        \
        .cmd1_or_wc_msb = (value),                                          \
    }

/* Use only in file-scope packet tables so the payload has static storage. */
#define FW070_DSI_LONG(...)                                                                     \
    {                                                                                           \
        .packet_type    = LCD_PANEL_DSI_PACKET_DCS_LONG_WRITE,                                  \
        .cmd0_or_wc_lsb = (uint8_t)(sizeof((const uint8_t[]){__VA_ARGS__}) & 0xFFU),            \
        .cmd1_or_wc_msb = (uint8_t)((sizeof((const uint8_t[]){__VA_ARGS__}) >> 8U) & 0xFFU),    \
        .payload        = (const uint8_t[]){__VA_ARGS__},                                       \
        .payload_len    = sizeof((const uint8_t[]){__VA_ARGS__}),                               \
    }

typedef struct {
    lcd_fw070tft_v40m12_pin_config_t pins;
    bool pins_configured;
} fw070_state_t;

static fw070_state_t s_state;

static bool fw070_signal_is_valid(const im_gpio_signal_t *signal)
{
    /* im_gpio_port_t defines A through E; the GPIO API has no port count. */
    return ((signal->port >= IM_GPIO_PORT_A) && (signal->port <= IM_GPIO_PORT_E) &&
            (signal->pin_index < IM_GPIO_PIN_COUNT));
}

error_code_t lcd_fw070tft_v40m12_set_pins(const lcd_fw070tft_v40m12_pin_config_t *cfg)
{
    IM_PARAM_CHECK(cfg != NULL);
    IM_PARAM_CHECK(fw070_signal_is_valid(&cfg->rst) && !cfg->rst.active_level);
    IM_PARAM_CHECK((cfg->pwr.port == IM_GPIO_PORT_INVALID) ||
                   fw070_signal_is_valid(&cfg->pwr));

    if (s_state.pins_configured) {
        return IM_ERR_ALREADY_EXISTS;
    }

    s_state.pins = *cfg;
    s_state.pins_configured = true;
    return IM_OK;
}

static error_code_t fw070_init(const lcd_panel_t *panel)
{
    (void)panel;
    return IM_OK;
}

static error_code_t fw070_power_off(const lcd_panel_t *panel)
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

static error_code_t fw070_power_on(const lcd_panel_t *panel)
{
    error_code_t ret;

    IM_STATE_CHECK_RETURN(IM_CHECK_SCOPE_STATE, s_state.pins_configured, IM_ERR_NOT_READY);

    /* Hold active-low RESET while the module's 3.3 V supply settles. */
    ret = im_gpio_signal_enable(&s_state.pins.rst);
    if ((ret == IM_OK) && (s_state.pins.pwr.port != IM_GPIO_PORT_INVALID)) {
        ret = im_gpio_signal_enable(&s_state.pins.pwr);
    }
    if (ret == IM_OK) {
        os_msleep(FW070_POWER_SETTLE_MS);
        ret = im_gpio_signal_disable(&s_state.pins.rst);
    }
    if (ret != IM_OK) {
        (void)fw070_power_off(panel);
        IM_LOGE("FW070TFT-V40M12: power/reset failed ret=%d", (int)ret);
        return ret;
    }

    os_msleep(FW070_RESET_RELEASE_MS);
    return IM_OK;
}

static const lcd_panel_ops_t fw070_ops = {
    .init      = fw070_init,
    .power_on  = fw070_power_on,
    .power_off = fw070_power_off,
};

/* From the module vendor's MTK JD9165BA 1024x600 init table (2025-02-27).
 * On page 1, R0B[6:4] selects 1024x600; R0B[1:0] changes from 3 (four
 * lanes) to 1 (two lanes). R20[2] makes that selection override LANSEL. */
static const lcd_panel_dsi_packet_t fw070_init_packets[] = {
    FW070_DSI_SHORT1(0x30U, 0x00U),
    FW070_DSI_LONG(0xF7U, 0x49U, 0x61U, 0x02U, 0x00U),
    FW070_DSI_SHORT1(0x30U, 0x01U),
    FW070_DSI_SHORT1(0x04U, 0x0CU),
    FW070_DSI_SHORT1(0x0BU, 0x11U),
    FW070_DSI_SHORT1(0x20U, 0x04U),
    FW070_DSI_SHORT1(0x1FU, 0x00U),
    FW070_DSI_SHORT1(0x29U, 0x7EU),
    FW070_DSI_SHORT1(0x2AU, 0x01U),
    FW070_DSI_SHORT1(0x2BU, 0x7EU),
    FW070_DSI_SHORT1(0x2CU, 0x01U),
    FW070_DSI_SHORT1(0x30U, 0x02U),
    FW070_DSI_SHORT1(0x00U, 0x05U),
    FW070_DSI_SHORT1(0x01U, 0x26U),
    FW070_DSI_SHORT1(0x03U, 0x12U),
    FW070_DSI_SHORT1(0x04U, 0x0AU),
    FW070_DSI_SHORT1(0x05U, 0x64U),
    FW070_DSI_SHORT1(0x08U, 0x78U),
    FW070_DSI_LONG(0x0BU, 0x1FU, 0x1DU, 0x03U, 0x06U, 0x17U, 0x0BU, 0x08U,
                  0x03U, 0x0FU, 0x10U, 0x11U),
    FW070_DSI_LONG(0x0CU, 0x19U, 0x03U, 0x03U, 0x03U, 0x03U, 0x03U, 0x03U,
                  0x03U, 0x03U, 0x03U, 0x03U),
    FW070_DSI_LONG(0x0DU, 0x1EU, 0x1CU, 0x03U, 0x07U, 0x05U, 0x0BU, 0x09U,
                  0x03U, 0x0FU, 0x10U, 0x11U),
    FW070_DSI_LONG(0x0EU, 0x18U, 0x03U, 0x03U, 0x03U, 0x03U, 0x03U, 0x03U,
                  0x03U, 0x03U, 0x03U, 0x03U),
    FW070_DSI_LONG(0x0FU, 0x09U, 0x07U, 0x0BU, 0x1CU, 0x18U, 0x03U, 0x1EU,
                  0x03U, 0x0FU, 0x10U, 0x11U),
    FW070_DSI_LONG(0x10U, 0x05U, 0x03U, 0x03U, 0x03U, 0x03U, 0x03U, 0x03U,
                  0x03U, 0x03U, 0x03U, 0x03U),
    FW070_DSI_LONG(0x11U, 0x08U, 0x06U, 0x0BU, 0x1DU, 0x19U, 0x03U, 0x1FU,
                  0x03U, 0x0FU, 0x10U, 0x11U),
    FW070_DSI_LONG(0x12U, 0x17U, 0x03U, 0x03U, 0x03U, 0x03U, 0x03U, 0x03U,
                  0x03U, 0x03U, 0x03U, 0x03U),
    FW070_DSI_LONG(0x13U, 0x00U, 0x00U, 0x00U, 0x00U),
    FW070_DSI_LONG(0x14U, 0x00U, 0x00U, 0x00U, 0x00U),
    FW070_DSI_LONG(0x15U, 0x00U, 0x00U, 0x41U, 0x41U),
    FW070_DSI_SHORT1(0x18U, 0x92U),
    FW070_DSI_LONG(0x1BU, 0x0FU, 0x04U),
    FW070_DSI_SHORT1(0x30U, 0x06U),
    FW070_DSI_LONG(0x12U, 0x3FU, 0x2BU, 0x2DU, 0x3AU, 0x30U, 0x34U, 0x39U,
                  0x3BU, 0x3DU, 0x33U, 0x21U, 0x18U, 0x0DU, 0x00U),
    FW070_DSI_LONG(0x13U, 0x3FU, 0x2BU, 0x2DU, 0x3AU, 0x30U, 0x34U, 0x39U,
                  0x3CU, 0x3DU, 0x33U, 0x21U, 0x18U, 0x0DU, 0x00U),
    FW070_DSI_SHORT1(0x30U, 0x0AU),
    FW070_DSI_SHORT1(0x02U, 0x4FU),
    FW070_DSI_SHORT1(0x0BU, 0x40U),
    FW070_DSI_SHORT1(0x12U, 0x5AU),
    FW070_DSI_SHORT1(0x13U, 0x3AU),
    FW070_DSI_SHORT1(0x30U, 0x0DU),
    FW070_DSI_SHORT1(0x0DU, 0x04U),
    FW070_DSI_SHORT1(0x10U, 0x0CU),
    FW070_DSI_SHORT1(0x11U, 0x16U),
    FW070_DSI_SHORT1(0x12U, 0x16U),
    FW070_DSI_SHORT1(0x13U, 0x0CU),
    FW070_DSI_SHORT1(0x30U, 0x00U),
};

static const lcd_panel_t lcd_panel_fw070tft_v40m12 = {
    .name = "fw070tft_v40m12",
    .timing = {
        /* Reduced blanking for EVB CON5 two-lane RGB888 operation.
         * The vendor sync widths and VFP are unchanged. */
        .refresh_hz   = 60U,
        .pixclock_hz  = 0U,
        .hactive      = 1024U,
        .vactive      = 600U,
        .hfront_porch = 34U,
        .hback_porch  = 41U,
        .hsync_len    = 24U,
        .vfront_porch = 12U,
        .vback_porch  = 11U,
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
        .lane_count           = 2U,
        .virtual_channel      = 0U,
        /* Let the DSI HAL calculate the byte clock; cap at 750 Mbps/lane. */
        .byte_clock_hz        = 0U,
        .max_byte_clock_hz    = 93750000U,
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
    .physical_width_mm     = 154U,
    .physical_height_mm    = 86U,
    .dsi_init_packets      = fw070_init_packets,
    .dsi_init_packet_count = sizeof(fw070_init_packets) / sizeof(fw070_init_packets[0]),
    /* fb_dpu_start_dsi_panel() appends DCS 0x11 (120 ms) and 0x29 (20 ms)
     * after the vendor register writes and before entering video mode. */
    .dsi_init_includes     = 0U,
    .ops                   = &fw070_ops,
};

const lcd_panel_t *lcd_fw070tft_v40m12_get_panel(void)
{
    return &lcd_panel_fw070tft_v40m12;
}
