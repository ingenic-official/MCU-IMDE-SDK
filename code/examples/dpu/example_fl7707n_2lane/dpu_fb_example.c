/**
 * @file dpu_fb_example.c
 * @brief FL7707N panel bring-up with three verification modes.
 *
 * - Color bars: CONFIG_MIDDLEWARE_FB disabled; DSI host VPG outputs the
 *   built-in color-bar pattern without the framebuffer path.
 * - Solid red: CONFIG_MIDDLEWARE_FB=y and FL7707N_FB_TEST=red (default); the
 *   framebuffer is filled with solid red.
 * - Landscape picture: CONFIG_MIDDLEWARE_FB=y and FL7707N_FB_TEST=traffic;
 *   the 432x1920 landscape picture is shown and alternates original/mirror
 *   every second through framebuffer page flips (no IPU composition).
 *
 * Build options: SDK_APP_DIR=code/examples/dpu/example_fl7707n_2lane and
 * defconfig code/examples/dpu/defconfigs/example_fl7707n_fb_defconfig;
 * pass -D FL7707N_FB_TEST=traffic on configure.
 *
 * @note The panel native scan is 600x1920, which exceeds the DPU datasheet
 *       maximum of 1280x720. The geometry is verified on the G32S107 EVB and
 *       kept so the example drives the real panel; it is a bring-up reference,
 *       not a guarantee of operation beyond the datasheet.
 */
#include "im_config.h"

#ifdef CONFIG_MIDDLEWARE_FB

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>

#include "board_lcd.h"
#include "fb.h"
#include "lcd_fl7707n.h"
#include "im_cache.h"
#include "im_log.h"
#include "im_time.h"
#include "os/thread.h"

#ifdef FL7707N_ROAD_PATH
#include "im_include_bin.h"
IM_INCBIN(fl7707n_road, FL7707N_ROAD_PATH);
#endif

static error_code_t fl7707n_fill_frames(const fb_info_t *info)
{
    if (info->format != FB_PIXEL_FORMAT_ARGB8888 || info->fb_mem == NULL ||
        info->width != LCD_FL7707N_HOST_WIDTH || info->height != LCD_FL7707N_HEIGHT ||
        info->bytes_per_line < info->width * 4U || info->frame_count < 2U) {
        return IM_ERR_INVALID_PARAM;
    }
#ifdef FL7707N_ROAD_PATH
    if (fl7707n_roadSize != LCD_FL7707N_VISIBLE_WIDTH * LCD_FL7707N_HEIGHT * 2U) {
        return IM_ERR_INVALID_PARAM;
    }
#endif
    /* Pre-render both buffers once. Keep both 84-column margins black. */
    for (uint32_t f = 0U; f < 2U; ++f) {
        uint8_t *base = (uint8_t *)info->fb_mem + (size_t)f * info->bytes_per_frame;
        memset(base, 0, info->bytes_per_frame);
        for (uint32_t y = 0U; y < info->height; ++y) {
            uint32_t *row = (uint32_t *)(base + (size_t)y * info->bytes_per_line);
            for (uint32_t x = 0U; x < LCD_FL7707N_VISIBLE_WIDTH; ++x) {
#ifdef FL7707N_ROAD_PATH
                const uint32_t sx = f == 0U ? x : LCD_FL7707N_VISIBLE_WIDTH - 1U - x;
                const size_t offset = ((size_t)y * LCD_FL7707N_VISIBLE_WIDTH + sx) * 2U;
                const uint32_t p = (uint32_t)fl7707n_roadData[offset] |
                    ((uint32_t)fl7707n_roadData[offset + 1U] << 8U);
                const uint32_t r = ((p >> 11U) & 0x1FU) * 255U / 31U;
                const uint32_t g = ((p >> 5U) & 0x3FU) * 255U / 63U;
                const uint32_t b = (p & 0x1FU) * 255U / 31U;
                row[LCD_FL7707N_PADDING + x] = (r << 16U) | (g << 8U) | b;
#else
                row[LCD_FL7707N_PADDING + x] = 0xFF0000U;
#endif
            }
        }
        sys_cache_data_clean_by_addr(base, info->bytes_per_frame);
    }
    return IM_OK;
}

int main(void)
{
    fb_handle_t *handle = NULL;
    fb_info_t info;
    bool enabled = false;
    const char *step = "board display init";
    error_code_t ret = board_lcd_backlight_set(false);
    if (ret == IM_OK) { ret = board_lcd_init(); }
    if (ret == IM_OK) {
        step = "open framebuffer";
        ret = fb_open(CONFIG_MIDDLEWARE_FB_DPU_NAME, &handle);
    }
    if (ret == IM_OK) {
        step = "allocate buffers";
        ret = fb_get_info(handle, &info);
    }
    if (ret == IM_OK) {
        step = "fill framebuffer";
        ret = fl7707n_fill_frames(&info);
    }
    if (ret == IM_OK) {
        step = "enable display";
        ret = fb_enable(handle);
        enabled = ret == IM_OK;
    }
    if (ret == IM_OK) {
        step = "first frame";
        ret = fb_pan_display(handle, 0U);
    }
    if (ret == IM_OK) {
        os_msleep(300U);
        step = "backlight on";
        ret = board_lcd_backlight_set(true);
    }
    if (ret == IM_OK) {
#ifdef FL7707N_ROAD_PATH
        IM_LOGI("FL7707N landscape mirror clean: %ux%u ARGB8888 visible=432 stride=%u; original/mirror every 1000ms",
                (unsigned)info.width, (unsigned)info.height, (unsigned)info.bytes_per_line);
        uint32_t frame_index = 0U;
        uint64_t next_us = sys_time_get_us() + 1000000U;
        for (;;) {
            const uint64_t now_us = sys_time_get_us();
            if (now_us < next_us) {
                os_msleep((uint32_t)((next_us - now_us + 999U) / 1000U));
                continue;
            }
            frame_index ^= 1U;
            ret = fb_pan_display(handle, frame_index);
            if (ret != IM_OK) { step = "mirror frame submit"; break; }
            next_us += 1000000U;
            if (next_us <= sys_time_get_us()) {
                next_us = sys_time_get_us() + 1000000U;
            }
        }
#else
        IM_LOGI("FL7707N static red: %ux%u ARGB8888", (unsigned)info.width, (unsigned)info.height);
        for (;;) { os_thread_suspend(NULL); }
#endif
    }
    IM_LOGE("FL7707N FB: %s ret=%d", step, (int)ret);
    error_code_t cleanup = board_lcd_backlight_set(false);
    if (cleanup != IM_OK) { IM_LOGE("backlight off ret=%d", (int)cleanup); }
    if (enabled) {
        cleanup = fb_disable(handle);
        if (cleanup != IM_OK) { IM_LOGE("fb disable ret=%d", (int)cleanup); }
    }
    if (handle != NULL) {
        cleanup = fb_close(handle);
        if (cleanup != IM_OK) { IM_LOGE("fb close ret=%d", (int)cleanup); }
    }
    return (int)ret;
}

#else /* Standalone DSI host color bars, without framebuffer. */

#include <stdbool.h>
#include <stdint.h>

#include "board_pins.h"
#include "lcd_fl7707n.h"
#include "hal_dpu_clock.h"
#include "hal_dsi.h"
#include "ll_dsi.h"
#include "im_log.h"
#include "im_time.h"
#include "os/thread.h"

#define FL7707N_FIFO_TIMEOUT_US 100000U

/* Fixed color-bar setup: this firmware boots straight into the DSI VPG pattern,
 * so the bar orientation and refresh rate are build-time choices. The refresh
 * rate matches the panel timing so the bar clock equals the production clock. */
#ifndef FL7707N_BARS_HORIZONTAL
#define FL7707N_BARS_HORIZONTAL 1
#endif
#ifndef FL7707N_BARS_REFRESH_HZ
#define FL7707N_BARS_REFRESH_HZ 25U
#endif

static const im_gpio_signal_t s_backlight = BOARD_LCD_BL;

typedef struct {
    bool powered;
    bool clock_enabled;
    bool dsi_initialized;
    uint32_t two_frames_us;
} fl7707n_session_t;

static fl7707n_session_t s_session;

/* A successful send_packet only queues the command; DSI mode changes and power
 * removal need the command and payload FIFOs drained first. */
static error_code_t fl7707n_wait_tx_empty(void)
{
    const uint32_t empty = DSI_CMD_PKT_STATUS_GEN_CMD_EMPTY_MASK |
                           DSI_CMD_PKT_STATUS_GEN_PLD_WEMPTY_MASK;
    const uint64_t start_us = sys_time_get_us();
    uint32_t status;
    error_code_t ret;

    do {
        ret = hal_dsi_get_command_status(MIPI_DSI, &status);
        if (ret != IM_OK || (status & empty) == empty) {
            return ret;
        }
        sys_time_delay_us(50U);
    } while (sys_time_get_us() - start_us < FL7707N_FIFO_TIMEOUT_US);
    return IM_ERR_TIMEOUT;
}

/* Disable before reprogramming so the error-counter pattern is never shown. */
static void fl7707n_set_video_pattern(bool enable, bool horizontal)
{
    ll_dsi_set_video_pattern_enable(MIPI_DSI, false);
    ll_dsi_set_video_pattern_mode(MIPI_DSI, false);
    ll_dsi_set_video_pattern_orientation(MIPI_DSI, horizontal);
    ll_dsi_set_video_pattern_enable(MIPI_DSI, enable);
}

static error_code_t fl7707n_sleep_in(void)
{
    lcd_panel_dsi_packet_t packet = {
        .packet_type = LCD_PANEL_DSI_PACKET_DCS_SHORT_WRITE_0_PARAM,
        .cmd0_or_wc_lsb = 0x28U,
    };
    error_code_t ret;

    ret = hal_dsi_enter_command_mode(MIPI_DSI);
    if (ret == IM_OK) {
        ret = hal_dsi_send_packet(MIPI_DSI, lcd_fl7707n_get_panel()->dsi.virtual_channel,
                                  &packet, FL7707N_FIFO_TIMEOUT_US);
    }
    if (ret == IM_OK) {
        packet.cmd0_or_wc_lsb = 0x10U;
        ret = hal_dsi_send_packet(MIPI_DSI, lcd_fl7707n_get_panel()->dsi.virtual_channel,
                                  &packet, FL7707N_FIFO_TIMEOUT_US);
    }
    return ret == IM_OK ? fl7707n_wait_tx_empty() : ret;
}

/* Release the remaining independent resources and report the first failure. */
static void fl7707n_note_stop_error(const char *step, error_code_t ret, error_code_t *first)
{
    if (ret != IM_OK) {
        IM_LOGE("FL7707N stop: %s ret=%d", step, (int)ret);
        if (*first == IM_OK) {
            *first = ret;
        }
    }
}

static error_code_t fl7707n_stop(fl7707n_session_t *session)
{
    error_code_t first = IM_OK;
    error_code_t ret;

    if (session->powered) {
        ret = im_gpio_signal_disable(&s_backlight);
        /* Keep the supply on if the backlight cannot be turned off, so stop can
         * be retried. */
        if (ret != IM_OK) {
            IM_LOGE("FL7707N stop: backlight ret=%d", (int)ret);
            return ret;
        }
    }
    if (session->dsi_initialized) {
        fl7707n_set_video_pattern(false, false);
        ret = fl7707n_sleep_in();
        fl7707n_note_stop_error("sleep in", ret, &first);
        /* The panel requires at least two frames; 120 ms also covers an
         * unacknowledged Sleep Out. */
        sys_time_delay_us(session->two_frames_us > 120000U ? session->two_frames_us : 120000U);
        ret = hal_dsi_deinit(MIPI_DSI);
        fl7707n_note_stop_error("DSI", ret, &first);
        session->dsi_initialized = (ret != IM_OK);
    }
    if (session->clock_enabled && !session->dsi_initialized) {
        ret = hal_dpu_clock_disable();
        fl7707n_note_stop_error("pixel clock", ret, &first);
        session->clock_enabled = (ret != IM_OK);
    }
    if (session->powered && !session->dsi_initialized) {
        ret = lcd_fl7707n_cut_panel_power(lcd_fl7707n_get_panel());
        fl7707n_note_stop_error("reset/power off", ret, &first);
        session->powered = (ret != IM_OK);
    }
    return first;
}

static error_code_t fl7707n_start(fl7707n_session_t *session, uint32_t refresh_hz)
{
    lcd_panel_t panel = *lcd_fl7707n_get_panel();
    const lcd_panel_video_timing_t *t = &panel.timing;
    /* The color-bar input is driven at the panel's transport width. */
    const uint16_t hactive = LCD_FL7707N_HOST_WIDTH;
    const uint32_t htotal = hactive + t->hfront_porch + t->hback_porch + t->hsync_len;
    const uint32_t vtotal = t->vactive + t->vfront_porch + t->vback_porch + t->vsync_len;
    const uint32_t pixels = htotal * vtotal;
    const uint32_t requested_hz = pixels * refresh_hz;  /* Requested pixel clock. */
    const char *step = "backlight off";
    error_code_t ret;

    if (session->powered || session->clock_enabled || session->dsi_initialized) {
        return IM_ERR_BUSY;
    }
    ret = lcd_fl7707n_set_pins(&(lcd_fl7707n_pin_config_t){
        .rst = BOARD_LCD_RST, .pwr = BOARD_LCD_PWREN,
    });
    if (ret != IM_OK && ret != IM_ERR_ALREADY_EXISTS) { return ret; }
    panel.timing.hactive = hactive;
    ret = im_gpio_signal_disable(&s_backlight); /* Backlight off. */
    if (ret != IM_OK) {
        goto fail;
    }
    step = "panel power/reset";
    /* Mark the session powered before power_on so a mid-sequence failure still
     * lets stop confirm reset and supply are off. */
    session->powered = true;
    ret = panel.ops->power_on(&panel);
    if (ret != IM_OK) {
        goto fail;
    }

    step = "enable pixel clock";
    ret = hal_dpu_clock_enable(requested_hz);   /* Enable the pixel clock. */
    if (ret != IM_OK) {
        goto fail;
    }
    session->clock_enabled = true;
    step = "read pixel clock";
    /* The DSI line timing uses the divided output rate, not the requested one. */
    ret = hal_dpu_clock_get_rate_hz(&panel.timing.pixclock_hz);
    if (ret != IM_OK) {
        goto fail;
    }
    if (panel.timing.pixclock_hz == 0U) {
        ret = IM_ERR_HARDWARE;
        goto fail;
    }
    /* Two frames at the divided pixel clock; DPU scan stays stopped here. */
    session->two_frames_us = (uint32_t)(((uint64_t)pixels * 2000000U +
                                         panel.timing.pixclock_hz - 1U) / panel.timing.pixclock_hz);
    /* Active size, total periods, lane count, BA first parameter, requested and actual clock. */
    IM_LOGI("FL7707N trial: %ux%u total=%ux%u RGB888 burst lanes=%u BA=0x%02x "
            "request=%uHz pclk=%u/%uHz (requested/actual)",
            (unsigned)t->hactive, (unsigned)t->vactive, (unsigned)htotal, (unsigned)vtotal,
            (unsigned)panel.dsi.lane_count, (unsigned)FL7707N_2LANE_BA, (unsigned)refresh_hz,
            (unsigned)requested_hz, (unsigned)panel.timing.pixclock_hz);
    step = "init DSI/D-PHY";
    ret = hal_dsi_init(MIPI_DSI, MIPI_DPHY_TX, &panel);     /* Initialize DSI and D-PHY. */
    if (ret != IM_OK) {
        goto fail;
    }
    session->dsi_initialized = true;
    step = "send panel init";
    ret = hal_dsi_send_init_packets(MIPI_DSI, &panel, FL7707N_FIFO_TIMEOUT_US); /* Send the init table. */
    if (ret != IM_OK) {
        goto fail;
    }
    step = "drain panel init";
    ret = fl7707n_wait_tx_empty();
    if (ret != IM_OK) {
        goto fail;
    }
    step = "enter video mode";
    /* Video-mode entry clears the VPG setup, so enable the bars after it. */
    ret = hal_dsi_enter_video_mode(MIPI_DSI, &panel);
    if (ret == IM_OK) {
        fl7707n_set_video_pattern(true, FL7707N_BARS_HORIZONTAL != 0);
    }
    if (ret != IM_OK) {
        goto fail;
    }
    step = "backlight on";
    ret = im_gpio_signal_enable(&s_backlight);
    if (ret != IM_OK) {
        goto fail;
    }
    IM_LOGI("FL7707N: %u init packets sent; host VPG %s, backlight on",
            (unsigned)panel.dsi_init_packet_count,
            (FL7707N_BARS_HORIZONTAL != 0) ? "horizontal" : "vertical");
    return IM_OK;

fail:
    IM_LOGE("FL7707N start: %s ret=%d", step, (int)ret);
    fl7707n_stop(session);
    return ret;
}

int main(void)
{
    error_code_t ret = fl7707n_start(&s_session, FL7707N_BARS_REFRESH_HZ);

    if (ret != IM_OK) {
        return (int)ret;
    }
    /* The pattern runs until reset; no console or framebuffer interaction. */
    for (;;) {
        os_thread_suspend(NULL);
    }
}

#endif /* CONFIG_MIDDLEWARE_FB */
