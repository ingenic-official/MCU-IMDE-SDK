/**
 * @file lcd_tft070_v50a03t.c
 * @brief tft070_v50a03t (tft) 7 inch 1024x600 parallel RGB panel driver.
 *
 * The module has a JD9165BA controller wired for parallel RGB (DPI) and no
 * on-panel GRAM, so this descriptor only carries timing, signal polarity and
 * the reset/power sequence.  The porches below are THFP/THB/TVB/TVFP from the
 * module datasheet.
 */
#include "lcd_tft070_v50a03t.h"

#include "im_check.h"
#include "im_log.h"
#include "os/thread.h"

typedef struct {
    lcd_tft070_v50a03t_pin_config_t pin_cfg;
    bool pins_configured;
} tft070_v50a03t_state_t;

static tft070_v50a03t_state_t s_state;

static bool tft070_v50a03t_signal_is_valid(const im_gpio_signal_t *signal)
{
    return signal->port == IM_GPIO_PORT_INVALID ||
           ((signal->port >= IM_GPIO_PORT_A) &&
            (signal->port <= IM_GPIO_PORT_E) &&
            (signal->pin_index < IM_GPIO_PIN_COUNT));
}

error_code_t lcd_tft070_v50a03t_set_pins(const lcd_tft070_v50a03t_pin_config_t *cfg)
{
    IM_PARAM_CHECK(cfg != NULL);

    if (s_state.pins_configured) {
        return IM_ERR_ALREADY_EXISTS;
    }

    IM_PARAM_CHECK(tft070_v50a03t_signal_is_valid(&cfg->rst));
    IM_PARAM_CHECK(tft070_v50a03t_signal_is_valid(&cfg->pwr));

    s_state.pin_cfg         = *cfg;
    s_state.pins_configured = true;
    return IM_OK;
}

static error_code_t tft070_v50a03t_init(const lcd_panel_t *panel)
{
    (void)panel;
    return IM_OK;
}

/*
 * Reset is active low: enable() drives the panel into reset, disable() releases
 * it.  Power is an optional switch; a board without one leaves pwr invalid.
 */
static error_code_t tft070_v50a03t_power_on(const lcd_panel_t *panel)
{
    error_code_t ret;
    const bool has_rst = (s_state.pin_cfg.rst.port != IM_GPIO_PORT_INVALID);

    (void)panel;

    IM_STATE_CHECK_RETURN(IM_CHECK_SCOPE_STATE, s_state.pins_configured, IM_ERR_NOT_READY);

    if (s_state.pin_cfg.pwr.port != IM_GPIO_PORT_INVALID) {
        ret = im_gpio_signal_disable(&s_state.pin_cfg.pwr);
        if (ret == IM_OK) {
            ret = im_gpio_signal_enable(&s_state.pin_cfg.pwr);
        }
        if (ret != IM_OK) {
            IM_LOGE("TFT070-V50A03T: LCD power switch failed ret=%d", (int)ret);
            return ret;
        }
        os_msleep(5U);
    }

    /* Reset pulse and post-release settle are both 10 ms per the datasheet. */
    if (has_rst) {
        ret = im_gpio_signal_enable(&s_state.pin_cfg.rst);
        if (ret != IM_OK) {
            IM_LOGE("TFT070-V50A03T: reset assert failed ret=%d", (int)ret);
            return ret;
        }
    }
    os_msleep(10U);

    if (has_rst) {
        ret = im_gpio_signal_disable(&s_state.pin_cfg.rst);
        if (ret != IM_OK) {
            IM_LOGE("TFT070-V50A03T: reset release failed ret=%d", (int)ret);
            return ret;
        }
    }
    os_msleep(10U);

    return IM_OK;
}

static error_code_t tft070_v50a03t_power_off(const lcd_panel_t *panel)
{
    error_code_t ret = IM_OK;
    error_code_t pwr_ret = IM_OK;

    (void)panel;

    IM_STATE_CHECK_RETURN(IM_CHECK_SCOPE_STATE, s_state.pins_configured, IM_ERR_NOT_READY);

    if (s_state.pin_cfg.rst.port != IM_GPIO_PORT_INVALID) {
        ret = im_gpio_signal_enable(&s_state.pin_cfg.rst);
    }
    if (s_state.pin_cfg.pwr.port != IM_GPIO_PORT_INVALID) {
        pwr_ret = im_gpio_signal_disable(&s_state.pin_cfg.pwr);
    }
    if (ret != IM_OK) {
        IM_LOGE("TFT070-V50A03T: reset assert failed ret=%d", (int)ret);
        return ret;
    }
    if (pwr_ret != IM_OK) {
        IM_LOGE("TFT070-V50A03T: LCD power switch failed ret=%d", (int)pwr_ret);
    }

    return pwr_ret;
}

static const lcd_panel_ops_t tft070_v50a03t_ops = {
    .init      = tft070_v50a03t_init,
    .power_on  = tft070_v50a03t_power_on,
    .power_off = tft070_v50a03t_power_off,
};

/* Datasheet porches: hfront_porch = THFP, hback_porch = THB, vback_porch = TVB,
 * vfront_porch = TVFP (the vendor struct lists TVB before TVFP). */
static const lcd_panel_t lcd_panel_tft070_v50a03t = {
    .name = "tft070_v50a03t",
    .timing = {
        .refresh_hz   = 60,
        .pixclock_hz  = 0, /* auto-calculated from the timing above */
        .hactive      = 1024,
        .vactive      = 600,
        .hfront_porch = 160,
        .hback_porch  = 160,
        .hsync_len    = 24,
        .vfront_porch = 12,
        .vback_porch  = 23,
        .vsync_len    = 2,
    },
    .default_fb_format = FB_PIXEL_FORMAT_ARGB8888,
    .interface         = LCD_PANEL_IF_TFT,
    .output_format     = LCD_PANEL_OUT_RGB888,
    .tft = {
        .mode               = LCD_PANEL_TFT_24BITS,
        .even_line_order    = LCD_PANEL_ORDER_RGB,
        .odd_line_order     = LCD_PANEL_ORDER_RGB,
        .pixclk_edge        = LCD_PANEL_EDGE_FALLING,
        .data_enable_active = LCD_PANEL_LEVEL_HIGH,
        .hsync_active       = LCD_PANEL_LEVEL_LOW,
        .vsync_active       = LCD_PANEL_LEVEL_LOW,
    },
    .physical_width_mm     = 0, /* not characterised */
    .physical_height_mm    = 0,
    .dsi_init_packets      = NULL,
    .dsi_init_packet_count = 0,
    .ops                   = &tft070_v50a03t_ops,
    .user_ctx              = NULL,
};

const lcd_panel_t *lcd_tft070_v50a03t_get_panel(void)
{
    return &lcd_panel_tft070_v50a03t;
}
