/**
 * @file hal_dpu.c
 * @brief HAL implementation for G32S10 DPU.
 */
#include "hal_dpu.h"

#include <string.h>

#include "im_mmio.h"
#include "im_time.h"
#include "im_cache.h"
#include "im_irq.h"
#include "im_check.h"
#include "im_log.h"
#include "hal_dpu_clock.h"
#include "ll_dpu.h"

/** Frame width/height register field maximum (12-bit fields). */
#define DPU_MAX_SIZE 0x0FFFU
/** Datasheet frame limit: 1280x720 or 720x1280. Sizes above it are accepted
 *  but logged once per size change. */
#define DPU_DATASHEET_MAJOR_SIZE 1280U
#define DPU_DATASHEET_MINOR_SIZE 720U
/** Frame descriptor address alignment in bytes. */
#define DPU_FRAME_DESC_ALIGN 8U
/** NV12/NV21 Y buffer alignment in bytes. */
#define DPU_NV_Y_BUFFER_ALIGN 8U
/** Layer descriptor 12-bit field maximum. */
#define DPU_DESC_FIELD_MAX 0x0FFFU
/* Deinit general-stop timeout. */
#define DPU_DEINIT_STOP_TIMEOUT_US 200000U
/* Deinit fallback soft-reset polling budget. */
#define DPU_DEINIT_RESET_RETRIES 1000U

typedef struct {
    uint32_t cfg_addr;
    uint32_t size;
    uint32_t ctrl;
    uint32_t layer_cfg_addr;
    uint32_t interrupt_ctrl;
} dpu_frame_desc_t;

typedef struct {
    uint32_t size;
    uint32_t config;
    uint32_t buffer_addr;
    uint32_t buffer_addr_uv;
    uint32_t pos;
    uint32_t stride;
} dpu_layer_desc_t;

/* HAL APIs are not thread-safe; callers such as fb middleware must serialize
 * access to this single DPU instance. */

/*
 * Two descriptor pairs (front / back).  hal_dpu_config_frame() packs into
 * the back pair.  hal_dpu_commit_frame() writes the back frame descriptor
 * address to the hardware and swaps the pointers so the packed descriptor
 * becomes the new front and the old front becomes the new back.
 */
static dpu_frame_desc_t s_dpu_frame_desc_0 __attribute__((aligned(DPU_FRAME_DESC_ALIGN)));
static dpu_layer_desc_t s_dpu_layer_desc_0 __attribute__((aligned(DPU_FRAME_DESC_ALIGN)));
static dpu_frame_desc_t s_dpu_frame_desc_1 __attribute__((aligned(DPU_FRAME_DESC_ALIGN)));
static dpu_layer_desc_t s_dpu_layer_desc_1 __attribute__((aligned(DPU_FRAME_DESC_ALIGN)));

static dpu_frame_desc_t *s_front_frame_desc = &s_dpu_frame_desc_0;
static dpu_layer_desc_t *s_front_layer_desc = &s_dpu_layer_desc_0;
static dpu_frame_desc_t *s_back_frame_desc  = &s_dpu_frame_desc_1;
static dpu_layer_desc_t *s_back_layer_desc  = &s_dpu_layer_desc_1;

/**
 * @brief Internal DPU runtime state.
 *
 * Config is copied from hal_dpu_config_t at init time.
 * Runtime state is managed by HAL and not exposed to callers.
 */
typedef struct {
    /* Config copied from hal_dpu_config_t at init. */
    hal_dpu_config_t cfg;
    dpu_regs_t *dpux;

    /* Runtime state. */
    bool is_initialized;
    bool has_layer_config;
    bool has_panel_config;
    hal_dpu_size_t frame_size;
    lcd_panel_order_t color_order;
    lcd_panel_order_t color_order_odd;
    uint32_t slcd_start_frame_command;
} dpu_state_t;

/** Static state: single DPU instance. */
static dpu_state_t s_dpu_state;

/**
 * @brief Panel pixel clock derived from the descriptor timing.
 *
 *   TFT/DSI : (hsync_len+hbp+hact+hfp) * (vsync_len+vbp+vact+vfp) * refresh
 *   SLCD    : hact * vact * refresh * mcu_cycles
 */
static uint32_t dpu_panel_pixel_clock_hz(const lcd_panel_t *panel)
{
    const lcd_panel_video_timing_t *timing;
    uint32_t refresh;
    uint32_t htotal;
    uint32_t vtotal;
    uint32_t mcu_cycles = 0U;

    if ((panel == NULL) || (panel->timing.hactive == 0U) ||
        (panel->timing.vactive == 0U)) {
        return 0U;
    }
    timing = &panel->timing;
    if ((panel->interface != LCD_PANEL_IF_SLCD) && (timing->pixclock_hz != 0U)) {
        return timing->pixclock_hz;
    }

    /* An unset refresh rate means the panel did not specify one; use the
     * common 60 Hz rate rather than failing to produce a pixel clock. */
    refresh = (timing->refresh_hz != 0U) ? timing->refresh_hz : 60U;
    if (panel->interface == LCD_PANEL_IF_SLCD) {
        if ((panel->slcd.dbi_type == LCD_PANEL_DBI_SPI_3WIRE) ||
            (panel->slcd.dbi_type == LCD_PANEL_DBI_SPI_4WIRE)) {
            mcu_cycles = (panel->output_format == LCD_PANEL_OUT_RGB565) ? 32U : 48U;
        } else {
            switch (panel->slcd.data_width) {
            case LCD_PANEL_MCU_WIDTH_8BITS:
                if (panel->output_format == LCD_PANEL_OUT_RGB565) {
                    mcu_cycles = 2U;
                } else if (panel->output_format == LCD_PANEL_OUT_RGB888) {
                    mcu_cycles = 3U;
                }
                break;
            case LCD_PANEL_MCU_WIDTH_9BITS:
                mcu_cycles = 2U;
                break;
            case LCD_PANEL_MCU_WIDTH_16BITS:
                mcu_cycles = 1U;
                break;
            default:
                break;
            }
            mcu_cycles = (mcu_cycles != 0U) ? mcu_cycles * 2U + 1U : 0U;
        }
        if (mcu_cycles == 0U) {
            return 0U;
        }
        return (uint32_t)timing->hactive * (uint32_t)timing->vactive *
               refresh * mcu_cycles;
    }

    htotal = (uint32_t)timing->hsync_len + (uint32_t)timing->hback_porch +
             (uint32_t)timing->hactive + (uint32_t)timing->hfront_porch;
    vtotal = (uint32_t)timing->vsync_len + (uint32_t)timing->vback_porch +
             (uint32_t)timing->vactive + (uint32_t)timing->vfront_porch;
    return htotal * vtotal * refresh;
}

/* Dither only when the interface drops bits from the RGB888 pipeline. */
static void dpu_apply_output_dither(dpu_regs_t *dpux,
                                    lcd_panel_output_format_t format)
{
    uint32_t disp_com = dpux->display_common;
    uint32_t pattern;

    disp_com &= ~(DPU_DISPLAY_COMMON_DITHER_ENABLE_MASK |
                  DPU_DISPLAY_COMMON_DITHER_DW_MASK |
                  DPU_DISPLAY_COMMON_DITHER_CLK_GATE_MASK);
    switch (format) {
    case LCD_PANEL_OUT_RGB565:
        pattern = 0x26U;
        break;
    case LCD_PANEL_OUT_RGB666:
        pattern = 0x15U;
        break;
    default:
        dpux->display_common = disp_com;
        return;
    }

    disp_com |= DPU_DISPLAY_COMMON_DITHER_ENABLE_MASK |
                DPU_DISPLAY_COMMON_DITHER_CLK_GATE_MASK |
                (pattern << DPU_DISPLAY_COMMON_DITHER_DW_SHIFT);
    dpux->display_common = disp_com;
}

static bool dpu_is_aligned(uintptr_t addr, uintptr_t align)
{
    return (addr & (align - 1U)) == 0U;
}

static bool dpu_output_is_valid(hal_dpu_output_t output)
{
    return (output == HAL_DPU_OUTPUT_TFT) || (output == HAL_DPU_OUTPUT_SLCD);
}

static bool dpu_burst_len_is_valid(hal_dpu_burst_len_t burst_len)
{
    switch (burst_len) {
    case HAL_DPU_BURST_LEN_4:
    case HAL_DPU_BURST_LEN_8:
    case HAL_DPU_BURST_LEN_16:
    case HAL_DPU_BURST_LEN_32:
        return true;
    default:
        return false;
    }
}

static bool dpu_format_is_valid(fb_pixel_format_t format)
{
    switch (format) {
    case FB_PIXEL_FORMAT_RGB555:
    case FB_PIXEL_FORMAT_ARGB1555:
    case FB_PIXEL_FORMAT_RGB565:
    case FB_PIXEL_FORMAT_RGB888:
    case FB_PIXEL_FORMAT_ARGB8888:
    case FB_PIXEL_FORMAT_NV12:
    case FB_PIXEL_FORMAT_NV21:
    case FB_PIXEL_FORMAT_YUV422:
        return true;
    default:
        return false;
    }
}

static bool dpu_color_order_is_valid(lcd_panel_order_t order)
{
    return order <= LCD_PANEL_ORDER_GRB;
}

/**
 * @brief Translate a panel color order (SPEC 1.1.7.1 COLOR_EVEN/ODD encoding)
 *        into the layer descriptor Color field encoding (SPEC 1.1.4.2).
 * @note The two encodings agree only up to RBG; writing the panel value
 *       directly would swap R/G/B for any order past RBG.
 */
static uint32_t dpu_panel_order_to_layer_color(lcd_panel_order_t order)
{
    static const uint32_t layer_color[6] = {
        0U, /* LCD_PANEL_ORDER_RGB -> 000 RGB */
        1U, /* LCD_PANEL_ORDER_RBG -> 001 RBG */
        5U, /* LCD_PANEL_ORDER_BGR -> 101 BGR */
        4U, /* LCD_PANEL_ORDER_BRG -> 100 BRG */
        3U, /* LCD_PANEL_ORDER_GBR -> 011 GBR */
        2U, /* LCD_PANEL_ORDER_GRB -> 010 GRB */
    };

    return layer_color[(uint32_t)order];
}

static bool dpu_format_is_yuv420(fb_pixel_format_t format)
{
    return (format == FB_PIXEL_FORMAT_NV12) || (format == FB_PIXEL_FORMAT_NV21);
}

/** @brief Map fb_pixel_format_t to DPU layer descriptor FORMAT encoding. */
static uint32_t dpu_map_format_to_hw(fb_pixel_format_t format)
{
    switch (format) {
    case FB_PIXEL_FORMAT_RGB555:
        return 0U;
    case FB_PIXEL_FORMAT_ARGB1555:
        return 1U;
    case FB_PIXEL_FORMAT_RGB565:
        return 2U;
    case FB_PIXEL_FORMAT_RGB888:
        return 4U;
    case FB_PIXEL_FORMAT_ARGB8888:
        return 5U;
    case FB_PIXEL_FORMAT_NV12:
        return 8U;
    case FB_PIXEL_FORMAT_NV21:
        return 9U;
    case FB_PIXEL_FORMAT_YUV422:
        return 10U;
    default:
        return 0U;
    }
}

/** @brief Map panel DBI type to SLCD_CFG.DBI_TYPE hardware encoding. */
static uint32_t dpu_map_slcd_dbi_type(lcd_panel_dbi_type_t dbi)
{
    switch (dbi) {
    case LCD_PANEL_DBI_8080:
        return 2U << DPU_SLCD_CFG_DBI_TYPE_SHIFT;
    case LCD_PANEL_DBI_6800:
        return 1U << DPU_SLCD_CFG_DBI_TYPE_SHIFT;
    case LCD_PANEL_DBI_SPI_3WIRE:
        return 4U << DPU_SLCD_CFG_DBI_TYPE_SHIFT;
    case LCD_PANEL_DBI_SPI_4WIRE:
        return 5U << DPU_SLCD_CFG_DBI_TYPE_SHIFT;
    default:
        return 2U << DPU_SLCD_CFG_DBI_TYPE_SHIFT;
    }
}

/** @brief Map panel output_format to SLCD_CFG.PIX_FMT hardware encoding. */
static uint32_t dpu_map_slcd_pix_fmt(lcd_panel_output_format_t fmt)
{
    switch (fmt) {
    case LCD_PANEL_OUT_RGB565:
        return 0U << DPU_SLCD_CFG_PIX_FMT_SHIFT;
    case LCD_PANEL_OUT_RGB666:
        return 1U << DPU_SLCD_CFG_PIX_FMT_SHIFT;
    case LCD_PANEL_OUT_RGB888:
        return 2U << DPU_SLCD_CFG_PIX_FMT_SHIFT;
    default:
        return 0U << DPU_SLCD_CFG_PIX_FMT_SHIFT;
    }
}

static bool dpu_size_is_valid(const hal_dpu_size_t *size)
{
    if ((size == NULL) || (size->width == 0U) || (size->height == 0U)) {
        return false;
    }
    return (size->width <= DPU_MAX_SIZE) && (size->height <= DPU_MAX_SIZE);
}

static void dpu_warn_size_over_datasheet(uint16_t width, uint16_t height)
{
    /* Frames are reconfigured on every pan, so warn once per size change. */
    static uint16_t s_warned_width;
    static uint16_t s_warned_height;
    uint16_t major = (width > height) ? width : height;
    uint16_t minor = (width > height) ? height : width;

    if ((major <= DPU_DATASHEET_MAJOR_SIZE) && (minor <= DPU_DATASHEET_MINOR_SIZE)) {
        return;
    }
    if ((s_warned_width == width) && (s_warned_height == height)) {
        return;
    }
    s_warned_width  = width;
    s_warned_height = height;
    IM_LOGW("dpu frame size %ux%u exceeds datasheet maximum %ux%u\n",
            (unsigned int)width, (unsigned int)height,
            (unsigned int)DPU_DATASHEET_MAJOR_SIZE,
            (unsigned int)DPU_DATASHEET_MINOR_SIZE);
}

static bool dpu_layer_fits_frame(const hal_dpu_size_t *frame_size, const fb_layer_config_t *layer)
{
    uint32_t right;
    uint32_t bottom;

    right  = (uint32_t)layer->xpos + layer->width;
    bottom = (uint32_t)layer->ypos + layer->height;

    return (right <= frame_size->width) && (bottom <= frame_size->height);
}

/**
 * @brief Validate an fb layer config for DPU use.
 *
 * For memory source, packed RGB and YUYV require rgb plane; NV12 and NV21
 * require y + uv planes. Packed descriptor strides are in pixels, while
 * planar descriptor strides are in bytes.
 *
 * @param state       Internal DPU state (for burst_len constraint check).
 * @param frame_size  Optional frame boundary (NULL to skip fit check).
 * @param layer       Layer config from framebuffer middleware.
 * @param color_order Expected color order (from panel config).
 * @return IM_OK or IM_ERR_INVALID_PARAM.
 */
static error_code_t dpu_validate_layer(const dpu_state_t *state,
                                       const hal_dpu_size_t *frame_size,
                                       const fb_layer_config_t *layer,
                                       lcd_panel_order_t color_order)
{
    hal_dpu_size_t layer_size;
    uint32_t y_stride;
    uint8_t bpp;

    IM_HAL_PARAM_CHECK(layer != NULL);
    IM_HAL_PARAM_CHECK(state != NULL);
    IM_HAL_PARAM_CHECK(dpu_format_is_valid(layer->format));
    IM_HAL_PARAM_CHECK(dpu_color_order_is_valid(color_order));

    layer_size.width  = layer->width;
    layer_size.height = layer->height;
    IM_HAL_PARAM_CHECK(dpu_size_is_valid(&layer_size));

    if (frame_size != NULL) {
        IM_HAL_PARAM_CHECK(dpu_layer_fits_frame(frame_size, layer));
    }

    /* IPU direct source: data comes from IPU, not memory buffers. */
    if (layer->source == FB_LAYER_SOURCE_IPU) {
        return IM_OK;
    }

    if (dpu_format_is_yuv420(layer->format)) {
        IM_HAL_PARAM_CHECK(((layer->width & 1U) == 0U) && ((layer->height & 1U) == 0U));
        IM_HAL_PARAM_CHECK(layer->y.addr != NULL);
        IM_HAL_PARAM_CHECK(layer->uv.addr != NULL);
        IM_HAL_PARAM_CHECK(layer->y.stride_bytes >= layer->width);
        IM_HAL_PARAM_CHECK(layer->uv.stride_bytes >= layer->width);
        IM_HAL_PARAM_CHECK(layer->y.stride_bytes <= DPU_DESC_FIELD_MAX);
        IM_HAL_PARAM_CHECK(layer->uv.stride_bytes <= DPU_DESC_FIELD_MAX);
        IM_HAL_PARAM_CHECK(dpu_is_aligned((uintptr_t)layer->y.addr, DPU_NV_Y_BUFFER_ALIGN));
        IM_HAL_PARAM_CHECK(state->cfg.burst_len != HAL_DPU_BURST_LEN_32);
    } else {
        bpp = hal_dpu_packed_bytes_per_pixel(layer->format);
        IM_HAL_PARAM_CHECK(bpp != 0U);
        IM_HAL_PARAM_CHECK(layer->rgb.addr != NULL);
        if (layer->format == FB_PIXEL_FORMAT_YUV422) {
            IM_HAL_PARAM_CHECK((layer->width & 1U) == 0U);
        }
        y_stride = layer->rgb.stride_bytes / bpp;
        IM_HAL_PARAM_CHECK((layer->rgb.stride_bytes % bpp) == 0U);
        IM_HAL_PARAM_CHECK(y_stride >= layer->width);
        IM_HAL_PARAM_CHECK(y_stride <= DPU_DESC_FIELD_MAX);
    }

    return IM_OK;
}

/**
 * @brief Pack an fb layer config into a hardware layer descriptor.
 *
 * Converts:
 * - fb_pixel_format_t -> DPU format field (values match directly)
 * - panel color_order -> layer descriptor Color field (encoding translated)
 * - packed RGB/YUYV stride_bytes -> pixel stride
 * - planar Y/UV stride_bytes -> byte strides
 * - packed address or y.addr / uv.addr -> buffer addresses
 * - xpos / ypos -> packed position
 */
static void dpu_pack_layer_desc(dpu_layer_desc_t *desc, const fb_layer_config_t *layer,
                                lcd_panel_order_t color_order)
{
    uint32_t layer_config;
    uint32_t y_stride;
    uint32_t uv_stride;
    uint32_t buffer_addr;
    uint32_t buffer_addr_uv;
    uint8_t bpp;

    layer_config = ((dpu_map_format_to_hw(layer->format) << DPU_LAYER_CONFIG_FORMAT_SHIFT) &
                    DPU_LAYER_CONFIG_FORMAT_MASK) |
                   ((dpu_panel_order_to_layer_color(color_order)
                     << DPU_LAYER_CONFIG_COLOR_ORDER_SHIFT) &
                    DPU_LAYER_CONFIG_COLOR_ORDER_MASK);

    if (dpu_format_is_yuv420(layer->format)) {
        y_stride       = layer->y.stride_bytes;
        uv_stride      = layer->uv.stride_bytes;
        buffer_addr    = (uint32_t)im_mmio_virt_to_phys(layer->y.addr);
        buffer_addr_uv = (uint32_t)im_mmio_virt_to_phys(layer->uv.addr);
    } else {
        bpp            = hal_dpu_packed_bytes_per_pixel(layer->format);
        y_stride       = (bpp != 0U) ? layer->rgb.stride_bytes / bpp : 0U;
        uv_stride      = 0U;
        buffer_addr    = (uint32_t)im_mmio_virt_to_phys(layer->rgb.addr);
        buffer_addr_uv = 0U;
    }

    desc->size           = ll_dpu_pack_size(layer->width, layer->height);
    desc->config         = layer_config;
    desc->buffer_addr    = buffer_addr;
    desc->buffer_addr_uv = buffer_addr_uv;
    desc->pos            = ll_dpu_pack_size(layer->xpos, layer->ypos);
    desc->stride         = ll_dpu_pack_size((uint16_t)y_stride, (uint16_t)uv_stride);
}

/**
 * @brief Pack a hardware frame descriptor.
 */
static void dpu_pack_frame_desc(dpu_frame_desc_t *desc, uint16_t frame_width, uint16_t frame_height,
                                bool end_of_chain, bool disp_end_irq, uintptr_t layer_desc_addr)
{
    desc->cfg_addr       = (uint32_t)im_mmio_virt_to_phys(desc);
    desc->size           = ll_dpu_pack_size(frame_width, frame_height);
    desc->ctrl           = end_of_chain ? DPU_FRAME_CTRL_STOP_MASK : 0U;
    desc->layer_cfg_addr = (uint32_t)im_mmio_virt_to_phys((const void *)layer_desc_addr);
    desc->interrupt_ctrl = disp_end_irq ? DPU_STATUS_DISPLAY_END_MASK : 0U;
}

static error_code_t dpu_poll_status(const dpu_regs_t *dpux, uint32_t mask, uint32_t timeout_us)
{
    uint64_t start_us;

    start_us = sys_time_get_us();
    for (;;) {
        if ((ll_dpu_get_status(dpux) & mask) != 0U) {
            return IM_OK;
        }
        if ((sys_time_get_us() - start_us) >= timeout_us) {
            return IM_ERR_TIMEOUT;
        }
        sys_time_delay_us(1U);
    }
}

static error_code_t dpu_poll_slcd_idle(const dpu_regs_t *dpux, uint32_t timeout_us)
{
    uint64_t start_us;

    start_us = sys_time_get_us();

    for (;;) {
        if (!ll_dpu_is_slcd_busy(dpux)) {
            return IM_OK;
        }
        if ((sys_time_get_us() - start_us) >= timeout_us) {
            break;
        }
        sys_time_delay_us(1U);
    }

    return IM_ERR_TIMEOUT;
}

static error_code_t dpu_stop_hw(const dpu_state_t *state, bool general_stop, uint32_t timeout_us)
{
    if (general_stop) {
        ll_dpu_general_stop(state->dpux);
        return dpu_poll_status(state->dpux, DPU_STATUS_STOP_ACK_MASK, timeout_us);
    }
    ll_dpu_quick_stop(state->dpux);
    return IM_OK;
}

static void dpu_irq_handler(uint32_t irq_id, void *user_ctx)
{
    const dpu_state_t *state = (const dpu_state_t *)user_ctx;
    uint32_t irq_status;

    (void)irq_id;

    irq_status = ll_dpu_get_irq_flags(state->dpux) & DPU_IRQ_MASK_ALL;
    if (irq_status == 0U) {
        return;
    }

    ll_dpu_clear_irq_status(state->dpux, irq_status);

    if (state->cfg.callback != NULL) {
        state->cfg.callback(state->dpux, irq_status, state->cfg.callback_user_ctx);
    }
}

error_code_t hal_dpu_init(dpu_regs_t *dpux, const hal_dpu_config_t *config)
{
    dpu_state_t *state;
    error_code_t ret;
    uint32_t pixel_clock_hz;

    IM_HAL_PARAM_CHECK(ll_dpu_is_instance(dpux));
    IM_HAL_PARAM_CHECK(config != NULL);
    IM_HAL_PARAM_CHECK(config->panel != NULL);
    IM_HAL_PARAM_CHECK(dpu_output_is_valid(config->output));
    IM_HAL_PARAM_CHECK(dpu_burst_len_is_valid(config->burst_len));
    IM_HAL_PARAM_CHECK((config->irq_priority != 0U) && (config->irq_priority <= 7U));

    pixel_clock_hz = dpu_panel_pixel_clock_hz(config->panel);
    IM_HAL_PARAM_CHECK(pixel_clock_hz != 0U);

    if (s_dpu_state.is_initialized) {
        return IM_ERR_BUSY;
    }

    state = &s_dpu_state;
    memset(state, 0, sizeof(*state));

    /* Copy config. */
    state->dpux = dpux;
    state->cfg = *config;

    /* Default runtime state. */
    state->color_order     = LCD_PANEL_ORDER_RGB;
    state->color_order_odd = LCD_PANEL_ORDER_RGB;

    /* Open the DPU/LCD module clock before any register access. */
    ret = hal_dpu_clock_enable(pixel_clock_hz);
    if (ret != IM_OK) {
        return ret;
    }

    /* Hardware initialisation (mask IRQs, set burst length, IF select). */
    ll_dpu_set_irq_mask(state->dpux, 0U);
    ll_dpu_clear_irq_status(state->dpux, DPU_IRQ_MASK_ALL);
    ll_dpu_set_burst_len(state->dpux, (uint32_t)state->cfg.burst_len);
    ll_dpu_enable_direct_mode(state->dpux, state->cfg.direct_mode_enable);
    /* DP_IF_SEL encoding: TFT=1, SLCD=2. */
    ll_dpu_set_display_interface(state->dpux, (uint32_t)state->cfg.output);

    /* Publish initialized state. IRQ not yet enabled at PLIC level, no race. */
    state->is_initialized        = true;
    state->cfg.callback          = config->callback;
    state->cfg.callback_user_ctx = config->callback_user_ctx;

    /* Register SoC IRQ (must succeed before enabling PLIC). */
    ret = sys_irq_request(IRQ_DPU, dpu_irq_handler, "dpu", state);
    if (ret != IM_OK) {
        goto fail_irq_register;
    }

    ret = sys_irq_set_priority(IRQ_DPU, config->irq_priority);
    if (ret != IM_OK) {
        (void)sys_irq_release(IRQ_DPU);
        goto fail_irq_enable;
    }

    ret = sys_irq_enable(IRQ_DPU);
    if (ret != IM_OK) {
        (void)sys_irq_release(IRQ_DPU);
        goto fail_irq_enable;
    }

    return IM_OK;

fail_irq_register:
fail_irq_enable:
    (void)hal_dpu_clock_disable();
    memset(state, 0, sizeof(*state));

    return ret;
}

error_code_t hal_dpu_deinit(dpu_regs_t *dpux)
{
    dpu_state_t *state = &s_dpu_state;
    error_code_t ret = IM_OK;

    IM_HAL_PARAM_CHECK(ll_dpu_is_instance(dpux));
    IM_HAL_STATE_CHECK_RETURN(s_dpu_state.is_initialized, IM_ERR_NOT_READY);

    ll_dpu_set_irq_mask(state->dpux, 0U);
    ll_dpu_clear_irq_status(state->dpux, DPU_IRQ_MASK_ALL);

    /* Disable PLIC delivery before deregistering the IRQ handler. */
    (void)sys_irq_disable(IRQ_DPU);
    (void)sys_irq_release(IRQ_DPU);

    if ((ll_dpu_get_status(state->dpux) & DPU_STATUS_WORKING_MASK) != 0U) {
        /* Direct mode has no frame descriptor whose completion can raise
         * STOP_ACK.  Waiting for it makes a clean fb_disable() time out. */
        const bool direct_mode = state->cfg.direct_mode_enable;
        error_code_t stop_ret = dpu_stop_hw(state, !direct_mode,
                                            DPU_DEINIT_STOP_TIMEOUT_US);
        if (stop_ret != IM_OK) {
            /* A stop timeout can leave the state machine mid-frame; reset it
             * before the clock is cut, or the next init starts from a wedged
             * state. */
            (void)hal_dpu_soft_reset(state->dpux, DPU_DEINIT_RESET_RETRIES);
            ret = stop_ret;
        }
    }

    /* Close the module clock last, after every DPU register access. */
    (void)hal_dpu_clock_disable();

    /* Unpublish state. IRQ already disabled and unregistered, no race. */
    memset(state, 0, sizeof(*state));

    return ret;
}

error_code_t hal_dpu_set_layer_color_order(dpu_regs_t *dpux, lcd_panel_order_t order)
{
    dpu_state_t *state = &s_dpu_state;

    IM_HAL_PARAM_CHECK(ll_dpu_is_instance(dpux));
    IM_HAL_PARAM_CHECK(dpu_color_order_is_valid(order));
    IM_HAL_STATE_CHECK_RETURN(s_dpu_state.is_initialized, IM_ERR_NOT_READY);

    /* Call after panel config (which overwrites it) and before committing a
     * frame; it feeds the layer descriptor packed by hal_dpu_config_frame(). */
    state->color_order = order;

    return IM_OK;
}

error_code_t hal_dpu_config_frame(dpu_regs_t *dpux, const fb_layer_config_t *layer,
                                  uint16_t frame_width, uint16_t frame_height,
                                  bool end_of_chain, bool disp_end_irq)
{
    dpu_state_t *state = &s_dpu_state;
    error_code_t ret;
    hal_dpu_size_t frame_size;

    IM_HAL_PARAM_CHECK(ll_dpu_is_instance(dpux));
    IM_HAL_PARAM_CHECK(layer != NULL);
    frame_size.width  = frame_width;
    frame_size.height = frame_height;
    IM_HAL_PARAM_CHECK(dpu_size_is_valid(&frame_size));
    IM_HAL_STATE_CHECK_RETURN(s_dpu_state.is_initialized, IM_ERR_NOT_READY);

    /* May be called while DPU is scanning -- back descriptor is not accessed
     * by hardware until hal_dpu_commit_frame() writes FRM_CFG_ADDR. */

    IM_HAL_STATE_CHECK_RETURN(state->has_panel_config, IM_ERR_NOT_READY);

    ret = dpu_validate_layer(state, &frame_size, layer, state->color_order);
    if (ret != IM_OK) {
        return ret;
    }

    dpu_warn_size_over_datasheet(frame_width, frame_height);
    state->frame_size = frame_size;

    dpu_pack_layer_desc(s_back_layer_desc, layer, state->color_order);
    dpu_pack_frame_desc(s_back_frame_desc, frame_width, frame_height, end_of_chain,
                        disp_end_irq, (uintptr_t)s_back_layer_desc);
    sys_cache_data_clean_by_addr(s_back_layer_desc, sizeof(*s_back_layer_desc));
    sys_cache_data_clean_by_addr(s_back_frame_desc, sizeof(*s_back_frame_desc));

    state->has_layer_config = true;

    return IM_OK;
}

/* Direct-mode register writes stay buffered until REG_CFG_END is set;
 * a batch that is committed half-written starts the consumer with stale
 * geometry, so callers arm the whole batch and commit once. */
error_code_t hal_dpu_set_cfg_end(dpu_regs_t *dpux, bool commit)
{
    IM_HAL_PARAM_CHECK(ll_dpu_is_instance(dpux));

    if (commit) {
        ll_dpu_set_reg_cfg_end(dpux);
    } else {
        ll_dpu_clear_reg_cfg_end(dpux);
    }

    return IM_OK;
}

error_code_t hal_dpu_commit_frame(dpu_regs_t *dpux)
{
    const dpu_state_t *state = &s_dpu_state;
    dpu_frame_desc_t *tmp_frame;
    dpu_layer_desc_t *tmp_layer;

    IM_HAL_PARAM_CHECK(ll_dpu_is_instance(dpux));
    IM_HAL_STATE_CHECK_RETURN(s_dpu_state.is_initialized, IM_ERR_NOT_READY);

    /*
     * Write the back-frame descriptor address to the hardware.
     * Per spec: "Before work starts it is the first descriptor address;
     * after work starts it is the next descriptor address."
     */
    ll_dpu_set_frame_desc_addr(state->dpux, im_mmio_virt_to_phys(s_back_frame_desc));

    /* Start frame descriptor DMA if not already running. */
    if ((ll_dpu_get_status(state->dpux) & DPU_STATUS_WORKING_MASK) == 0U) {
        ll_dpu_start_frame_desc_dma(state->dpux);
    }

    /* Swap front/back pointers.  The packed descriptor is now the front
     * (being scanned by hardware); the old front becomes the new back
     * (available for the next hal_dpu_config_frame()). */
    tmp_frame = s_front_frame_desc;
    tmp_layer = s_front_layer_desc;

    s_front_frame_desc = s_back_frame_desc;
    s_front_layer_desc = s_back_layer_desc;
    s_back_frame_desc  = tmp_frame;
    s_back_layer_desc  = tmp_layer;

    return IM_OK;
}

bool hal_dpu_is_busy(dpu_regs_t *dpux)
{
    IM_HAL_PARAM_CHECK_RETURN(ll_dpu_is_instance(dpux), false);
    IM_HAL_STATE_CHECK_RETURN(s_dpu_state.is_initialized, false);

    return (ll_dpu_get_status(dpux) & DPU_STATUS_WORKING_MASK) != 0U;
}

error_code_t hal_dpu_wait_slcd_idle(dpu_regs_t *dpux, uint32_t timeout_us)
{
    IM_HAL_PARAM_CHECK(ll_dpu_is_instance(dpux));
    IM_HAL_STATE_CHECK_RETURN(s_dpu_state.is_initialized, IM_ERR_NOT_READY);

    return dpu_poll_slcd_idle(dpux, timeout_us);
}

static error_code_t dpu_apply_panel_pixel_clock(const lcd_panel_t *panel)
{
    uint32_t want = dpu_panel_pixel_clock_hz(panel);
    uint32_t got = 0U;
    error_code_t ret;

    if (want == 0U) {
        IM_LOGE("dpu: panel pixel clock unknown (invalid panel timing/format)");
        return IM_ERR_INVALID_PARAM;
    }
    ret = hal_dpu_clock_set_rate_hz(want);
    if (ret != IM_OK) {
        IM_LOGE("dpu: set panel pixel clock %uHz failed", (unsigned int)want);
        return ret;
    }
    (void)hal_dpu_clock_get_rate_hz(&got);
    IM_LOGI("dpu: panel pixel clock want=%uHz got=%uHz",
            (unsigned int)want, (unsigned int)got);
    return IM_OK;
}

/**
 * @brief Configure the DPU TFT/DSI output stage from a panel descriptor.
 *
 * DPU coordinate system: counter starts at HSYNC/VSYNC leading edge (start=0).
 * End coordinates are exclusive, so active length is end - start.
 *
 *   |<-hsync_len->|<-hback_porch->|<--- hactive --->|<-hfront_porch->|
 *   0             e_hsync         s_hde             e_hde
 *
 * Vertical: same structure (vsync_len -> vback_porch -> vactive -> vfront_porch).
 */
error_code_t hal_dpu_config_tft(dpu_regs_t *dpux, const lcd_panel_t *panel)
{
    const lcd_panel_video_timing_t *timing;
    dpu_state_t *state = &s_dpu_state;
    error_code_t ret;
    lcd_panel_order_t even;
    lcd_panel_order_t odd;
    uint16_t hsync_start, hsync_end, hde_start, hde_end;
    uint16_t vsync_start, vsync_end, vde_start, vde_end;
    uint32_t tft_cfg;

    IM_HAL_PARAM_CHECK(ll_dpu_is_instance(dpux));
    IM_HAL_PARAM_CHECK(panel != NULL);
    IM_HAL_PARAM_CHECK((panel->interface == LCD_PANEL_IF_TFT) ||
                       (panel->interface == LCD_PANEL_IF_DSI));

    even = panel->tft.even_line_order;
    odd  = panel->tft.odd_line_order;

    timing = &panel->timing;
    IM_HAL_PARAM_CHECK(timing->hactive > 0U);
    IM_HAL_PARAM_CHECK(timing->vactive > 0U);
    IM_HAL_PARAM_CHECK(timing->hsync_len > 0U);
    IM_HAL_PARAM_CHECK(timing->vsync_len > 0U);
    IM_HAL_PARAM_CHECK(panel->tft.mode <= LCD_PANEL_TFT_8BITS_DUMMY_SERIAL);

    IM_HAL_PARAM_CHECK(dpu_color_order_is_valid(even));
    IM_HAL_PARAM_CHECK(dpu_color_order_is_valid(odd));

    /* porch -> hardware timing coordinates */
    hsync_start = timing->hsync_len;
    hsync_end   = (uint16_t)(timing->hsync_len + timing->hback_porch +
                             timing->hactive + timing->hfront_porch);
    hde_start   = (uint16_t)(timing->hsync_len + timing->hback_porch);
    hde_end     = (uint16_t)(hde_start + timing->hactive);
    vsync_start = timing->vsync_len;
    vsync_end   = (uint16_t)(timing->vsync_len + timing->vback_porch +
                             timing->vactive + timing->vfront_porch);
    vde_start   = (uint16_t)(timing->vsync_len + timing->vback_porch);
    vde_end     = (uint16_t)(vde_start + timing->vactive);

    IM_HAL_PARAM_CHECK(hsync_end <= DPU_TFT_TIMING_FIELD_MASK);
    IM_HAL_PARAM_CHECK(hde_end   <= DPU_TFT_TIMING_FIELD_MASK);
    IM_HAL_PARAM_CHECK(vsync_end <= DPU_TFT_TIMING_FIELD_MASK);
    IM_HAL_PARAM_CHECK(vde_end   <= DPU_TFT_TIMING_FIELD_MASK);
    IM_HAL_STATE_CHECK_RETURN(s_dpu_state.is_initialized, IM_ERR_NOT_READY);

    /* Timing registers */
    ll_dpu_config_tft_hsync(state->dpux, hsync_start, hsync_end);
    ll_dpu_config_tft_vsync(state->dpux, vsync_start, vsync_end);
    ll_dpu_config_tft_hde(state->dpux, hde_start, hde_end);
    ll_dpu_config_tft_vde(state->dpux, vde_start, vde_end);

    /* TFT config register */
    tft_cfg = ((uint32_t)panel->tft.mode << DPU_TFT_CONFIG_MODE_SHIFT) & DPU_TFT_CONFIG_MODE_MASK;

    if (panel->interface != LCD_PANEL_IF_DSI) {
        if (panel->tft.pixclk_edge == LCD_PANEL_EDGE_FALLING) {
            tft_cfg |= DPU_TFT_CONFIG_PIXCLK_INV_MASK;
        }
        if (panel->tft.data_enable_active == LCD_PANEL_LEVEL_LOW) {
            tft_cfg |= DPU_TFT_CONFIG_DE_DL_MASK;
        }
        if (panel->tft.hsync_active == LCD_PANEL_LEVEL_LOW) {
            tft_cfg |= DPU_TFT_CONFIG_HSYNC_DL_MASK;
        }
        if (panel->tft.vsync_active == LCD_PANEL_LEVEL_LOW) {
            tft_cfg |= DPU_TFT_CONFIG_VSYNC_DL_MASK;
        }
    }

    tft_cfg |= ((uint32_t)even & DPU_TFT_CONFIG_COLOR_MASK) << DPU_TFT_CONFIG_COLOR_EVEN_SHIFT;
    tft_cfg |= ((uint32_t)odd & DPU_TFT_CONFIG_COLOR_MASK) << DPU_TFT_CONFIG_COLOR_ODD_SHIFT;

    ll_dpu_write_tft_cfg(state->dpux, tft_cfg);
    dpu_apply_output_dither(state->dpux, panel->output_format);

    /* DSI also streams through the TFT output stage and needs CGU_LCD set. */
    if ((panel->interface == LCD_PANEL_IF_TFT) || (panel->interface == LCD_PANEL_IF_DSI)) {
        ret = dpu_apply_panel_pixel_clock(panel);
        if (ret != IM_OK) {
            return ret;
        }
    }

    /* COLOR_EVEN/ODD describe the panel wire order. The layer descriptor's
     * Color field instead describes the order in memory, so deriving it from
     * the panel order swaps twice and cancels the requested correction. Keep
     * the descriptor default unless the application calls
     * hal_dpu_set_layer_color_order() for a differently ordered buffer. */
    state->has_panel_config = true;

    return IM_OK;
}

error_code_t hal_dpu_config_slcd(dpu_regs_t *dpux, const lcd_panel_t *panel)
{
    dpu_state_t *state = &s_dpu_state;
    uint32_t cfg;

    IM_HAL_PARAM_CHECK(ll_dpu_is_instance(dpux));
    IM_HAL_PARAM_CHECK(panel != NULL);
    IM_HAL_PARAM_CHECK(panel->interface == LCD_PANEL_IF_SLCD);

    /* SPEC 1.1.7.3 pairs each DWIDTH with one PIX_FMT; checking them apart
     * lets 8bit+RGB666 through, which has no mcu_cycles and no pixel clock. */
    switch (panel->slcd.data_width) {
    case LCD_PANEL_MCU_WIDTH_8BITS:
        IM_HAL_PARAM_CHECK((panel->output_format == LCD_PANEL_OUT_RGB565) ||
                           (panel->output_format == LCD_PANEL_OUT_RGB888));
        break;
    case LCD_PANEL_MCU_WIDTH_9BITS:
        IM_HAL_PARAM_CHECK(panel->output_format == LCD_PANEL_OUT_RGB666);
        break;
    case LCD_PANEL_MCU_WIDTH_16BITS:
        IM_HAL_PARAM_CHECK(panel->output_format == LCD_PANEL_OUT_RGB565);
        break;
    default:
        /* No 18/24 bpp equivalent exists on the SLCD path. */
        return IM_ERR_INVALID_PARAM;
    }
    IM_HAL_PARAM_CHECK((panel->slcd.dbi_type == LCD_PANEL_DBI_6800) ||
                       (panel->slcd.dbi_type == LCD_PANEL_DBI_8080) ||
                       (panel->slcd.dbi_type == LCD_PANEL_DBI_SPI_3WIRE) ||
                       (panel->slcd.dbi_type == LCD_PANEL_DBI_SPI_4WIRE));
    IM_HAL_STATE_CHECK_RETURN(s_dpu_state.is_initialized, IM_ERR_NOT_READY);

    cfg = ll_dpu_read_slcd_cfg(state->dpux);

    /* Clear all bits that HAL manages. */
    cfg &= ~(DPU_SLCD_CFG_FMT_EN_MASK |
             DPU_SLCD_CFG_DBI_TYPE_MASK |
             DPU_SLCD_CFG_PIX_FMT_MASK |
             DPU_SLCD_CFG_TE_ANTI_JIT_MASK |
             DPU_SLCD_CFG_TE_MD_MASK |
             DPU_SLCD_CFG_TE_SWITCH_MASK |
             DPU_SLCD_CFG_CS_EN_MASK |
             DPU_SLCD_CFG_CS_DP_MASK |
             DPU_SLCD_CFG_DC_MD_MASK |
             DPU_SLCD_CFG_WR_MD_MASK |
             DPU_SLCD_CFG_TE_SWITCH_MIPI_MASK |
             DPU_SLCD_CFG_TE_DP_MASK |
             DPU_SLCD_CFG_DWIDTH_MASK |
             DPU_SLCD_CFG_CWIDTH_MASK);

    /* FMT_EN = 0: use PIX_FMT field (not frame-descriptor format). */
    /* DBI_TYPE: map panel enum to hardware encoding. */
    cfg |= dpu_map_slcd_dbi_type(panel->slcd.dbi_type);
    /* PIX_FMT: map panel output_format to SLCD pixel format. */
    cfg |= dpu_map_slcd_pix_fmt(panel->output_format);
    /* TE: enable anti-jitter and hardware TE path when LCDC manages TE. */
    if (panel->slcd.te_mode == LCD_PANEL_TE_LCDC) {
        cfg |= DPU_SLCD_CFG_TE_ANTI_JIT_MASK;
        cfg |= DPU_SLCD_CFG_TE_SWITCH_MASK;
    }
    /* DC_MD, WR_MD, TE_DP, TE_MD: single-bit, enum 0->no-op, 1->set mask. */
    cfg |= panel->slcd.dc_polarity ? DPU_SLCD_CFG_DC_MD_MASK : 0U;
    cfg |= panel->slcd.write_sample_edge ? DPU_SLCD_CFG_WR_MD_MASK : 0U;
    cfg |= (panel->slcd.te_inactive_level == LCD_PANEL_LEVEL_HIGH) ? DPU_SLCD_CFG_TE_DP_MASK : 0U;
    cfg |= (panel->slcd.te_active_edge == LCD_PANEL_TE_EDGE_BACK) ? DPU_SLCD_CFG_TE_MD_MASK : 0U;
    /* CS: GPIO-controlled (not hardware auto-toggle).  CS_EN=0, CS_DP=0. */
    /* DWIDTH, CWIDTH: direct enum-to-bit mapping. */
    cfg |= ((uint32_t)panel->slcd.data_width << DPU_SLCD_CFG_DWIDTH_SHIFT);
    cfg |= ((uint32_t)panel->slcd.command_width << DPU_SLCD_CFG_CWIDTH_SHIFT);

    ll_dpu_write_slcd_cfg(state->dpux, cfg);
    dpu_apply_output_dither(state->dpux, panel->output_format);

    /* SLCD_WR_DUTY and SLCD_TIMING use defaults (0). */
    ll_dpu_write_slcd_wr_duty(state->dpux, 0U);
    ll_dpu_write_slcd_timing(state->dpux, 0U);
    ll_dpu_write_slcd_slow_time(state->dpux, 0U);
    ll_dpu_set_slcd_frame_size(state->dpux, panel->timing.hactive, panel->timing.vactive);

    /* SLCD: color_order defaults to RGB. */
    state->color_order              = LCD_PANEL_ORDER_RGB;
    state->slcd_start_frame_command = panel->slcd.start_frame_command;
    state->has_panel_config         = true;

    /* The legacy SDK sets CGU_LCD from the timing for DBI as well. */
    return dpu_apply_panel_pixel_clock(panel);
}

error_code_t hal_dpu_slcd_write_command(dpu_regs_t *dpux, uint32_t command, uint32_t timeout_us)
{
    error_code_t ret;

    IM_HAL_PARAM_CHECK(ll_dpu_is_instance(dpux));
    IM_HAL_PARAM_CHECK(command <= DPU_SLCD_REG_IF_CONTENT_MASK);
    IM_HAL_STATE_CHECK_RETURN(s_dpu_state.is_initialized, IM_ERR_NOT_READY);

    ret = dpu_poll_slcd_idle(dpux, timeout_us);
    if (ret != IM_OK) {
        return ret;
    }

    ll_dpu_write_slcd_reg_if(dpux, DPU_SLCD_REG_IF_FLAG_COMMAND |
                                      (command & DPU_SLCD_REG_IF_CONTENT_MASK));
    ret = dpu_poll_slcd_idle(dpux, timeout_us);

    return ret;
}

error_code_t hal_dpu_slcd_write_param(dpu_regs_t *dpux, uint32_t param, bool is_last,
                                      uint32_t timeout_us)
{
    error_code_t ret;
    uint32_t value;

    IM_HAL_PARAM_CHECK(ll_dpu_is_instance(dpux));
    IM_HAL_PARAM_CHECK(param <= DPU_SLCD_REG_IF_CONTENT_MASK);
    IM_HAL_STATE_CHECK_RETURN(s_dpu_state.is_initialized, IM_ERR_NOT_READY);

    ret = dpu_poll_slcd_idle(dpux, timeout_us);
    if (ret != IM_OK) {
        return ret;
    }

    value = DPU_SLCD_REG_IF_FLAG_PARAM | (param & DPU_SLCD_REG_IF_CONTENT_MASK);
    if (is_last) {
        value |= DPU_SLCD_REG_IF_CMD_END_MASK;
    }
    ll_dpu_write_slcd_reg_if(dpux, value);
    ret = dpu_poll_slcd_idle(dpux, timeout_us);

    return ret;
}

error_code_t hal_dpu_slcd_send_init_table(dpu_regs_t *dpux, const lcd_panel_t *panel,
                                          uint32_t timeout_us)
{
    const dpu_state_t *state = &s_dpu_state;
    const lcd_panel_smart_entry_t *entry;
    uint32_t count;
    uint32_t i;
    uint32_t slcd_val;
    error_code_t ret;

    IM_HAL_PARAM_CHECK(ll_dpu_is_instance(dpux));
    IM_HAL_PARAM_CHECK(panel != NULL);
    IM_HAL_PARAM_CHECK((panel->smart_init_table_count == 0U) ||
                       (panel->smart_init_table != NULL));
    IM_HAL_STATE_CHECK_RETURN(s_dpu_state.is_initialized, IM_ERR_NOT_READY);

    count = panel->smart_init_table_count;
    entry = panel->smart_init_table;

    /*
     * Send only the explicit table entries. Command boundaries, CMD_END usage,
     * and any required parameters must be represented by the table itself.
     */
    for (i = 0U; i < count; i++) {
        switch (entry[i].type) {
        case LCD_PANEL_SMART_COMMAND:
            ret = hal_dpu_slcd_write_command(dpux, entry[i].value, timeout_us);
            if (ret != IM_OK) {
                return ret;
            }
            break;

        case LCD_PANEL_SMART_DATA:
        case LCD_PANEL_SMART_PARAM:
            ret = hal_dpu_slcd_write_param(dpux, entry[i].value, false, timeout_us);
            if (ret != IM_OK) {
                return ret;
            }
            break;

        case LCD_PANEL_SMART_DELAY_US:
            sys_time_delay_us(entry[i].value);
            break;

        default:
            break;
        }
    }

    /*
     * After panel initialization, issue the configured start-frame command
     * once and enable SLCD format conversion for descriptor-driven frames.
     */
    if ((state->cfg.output == HAL_DPU_OUTPUT_SLCD) && (state->slcd_start_frame_command != 0U)) {
        ret = hal_dpu_slcd_write_command(dpux, state->slcd_start_frame_command, timeout_us);
        if (ret != IM_OK) {
            return ret;
        }

        slcd_val = ll_dpu_read_slcd_cfg(dpux);
        slcd_val |= DPU_SLCD_CFG_FMT_EN_MASK;
        ll_dpu_write_slcd_cfg(dpux, slcd_val);
    }

    return IM_OK;
}

error_code_t hal_dpu_start(dpu_regs_t *dpux)
{
    const dpu_state_t *state = &s_dpu_state;

    IM_HAL_PARAM_CHECK(ll_dpu_is_instance(dpux));
    IM_HAL_STATE_CHECK_RETURN(s_dpu_state.is_initialized, IM_ERR_NOT_READY);

    if (state->cfg.direct_mode_enable) {
        ll_dpu_set_reg_cfg_end(state->dpux);
    } else {
        IM_HAL_STATE_CHECK_RETURN(state->has_layer_config, IM_ERR_NOT_READY);
        ll_dpu_start_frame_desc_dma(state->dpux);
    }

    return IM_OK;
}

error_code_t hal_dpu_stop(dpu_regs_t *dpux, bool general_stop, uint32_t timeout_us)
{
    const dpu_state_t *state = &s_dpu_state;

    IM_HAL_PARAM_CHECK(ll_dpu_is_instance(dpux));
    IM_HAL_STATE_CHECK_RETURN(s_dpu_state.is_initialized, IM_ERR_NOT_READY);

    return dpu_stop_hw(state, general_stop, timeout_us);
}

error_code_t hal_dpu_soft_reset(dpu_regs_t *dpux, uint32_t max_retries)
{
    uint32_t retry;

    IM_HAL_PARAM_CHECK(ll_dpu_is_instance(dpux));
    IM_HAL_STATE_CHECK_RETURN(s_dpu_state.is_initialized, IM_ERR_NOT_READY);

    ll_dpu_clear_soft_reset_flag(dpux);
    ll_dpu_trigger_soft_reset(dpux);
    for (retry = 0U; retry <= max_retries; retry++) {
        if (ll_dpu_get_soft_reset_done(dpux)) {
            return IM_OK;
        }
        sys_time_delay_us(1U);
    }

    return IM_ERR_TIMEOUT;
}

error_code_t hal_dpu_get_status(dpu_regs_t *dpux, uint32_t *status_out)
{
    IM_HAL_PARAM_CHECK(ll_dpu_is_instance(dpux));
    IM_HAL_PARAM_CHECK(status_out != NULL);
    IM_HAL_STATE_CHECK_RETURN(s_dpu_state.is_initialized, IM_ERR_NOT_READY);

    *status_out = ll_dpu_get_status(dpux);

    return IM_OK;
}

error_code_t hal_dpu_enable_irq(dpu_regs_t *dpux, uint32_t irq_mask)
{
    uint32_t current_mask;

    IM_HAL_PARAM_CHECK(ll_dpu_is_instance(dpux));
    IM_HAL_PARAM_CHECK((irq_mask != 0U) && ((irq_mask & ~DPU_IRQ_MASK_ALL) == 0U));
    IM_HAL_STATE_CHECK_RETURN(s_dpu_state.is_initialized, IM_ERR_NOT_READY);

    current_mask = ll_dpu_get_irq_mask(dpux);
    ll_dpu_set_irq_mask(dpux, current_mask | irq_mask);

    return IM_OK;
}

error_code_t hal_dpu_disable_irq(dpu_regs_t *dpux, uint32_t irq_mask)
{
    uint32_t current_mask;

    IM_HAL_PARAM_CHECK(ll_dpu_is_instance(dpux));
    IM_HAL_PARAM_CHECK((irq_mask != 0U) && ((irq_mask & ~DPU_IRQ_MASK_ALL) == 0U));
    IM_HAL_STATE_CHECK_RETURN(s_dpu_state.is_initialized, IM_ERR_NOT_READY);

    current_mask = ll_dpu_get_irq_mask(dpux);
    ll_dpu_set_irq_mask(dpux, current_mask & ~irq_mask);

    return IM_OK;
}

error_code_t hal_dpu_get_irq_status(dpu_regs_t *dpux, uint32_t *irq_status_out)
{
    IM_HAL_PARAM_CHECK(ll_dpu_is_instance(dpux));
    IM_HAL_PARAM_CHECK(irq_status_out != NULL);
    IM_HAL_STATE_CHECK_RETURN(s_dpu_state.is_initialized, IM_ERR_NOT_READY);

    *irq_status_out = ll_dpu_get_irq_flags(dpux) & DPU_IRQ_MASK_ALL;

    return IM_OK;
}

error_code_t hal_dpu_clear_irq_status(dpu_regs_t *dpux, uint32_t irq_mask)
{
    IM_HAL_PARAM_CHECK(ll_dpu_is_instance(dpux));
    IM_HAL_PARAM_CHECK((irq_mask != 0U) && ((irq_mask & ~DPU_IRQ_MASK_ALL) == 0U));
    IM_HAL_STATE_CHECK_RETURN(s_dpu_state.is_initialized, IM_ERR_NOT_READY);

    ll_dpu_clear_irq_status(dpux, irq_mask);

    return IM_OK;
}

error_code_t hal_dpu_enable_direct_mode(dpu_regs_t *dpux, bool enable)
{
    dpu_state_t *state = &s_dpu_state;

    IM_HAL_PARAM_CHECK(ll_dpu_is_instance(dpux));
    IM_HAL_STATE_CHECK_RETURN(s_dpu_state.is_initialized, IM_ERR_NOT_READY);

    ll_dpu_enable_direct_mode(dpux, enable);
    state->cfg.direct_mode_enable = enable;

    return IM_OK;
}

error_code_t hal_dpu_config_direct_layer(dpu_regs_t *dpux,
                                         const hal_dpu_size_t *frame_size,
                                         const hal_dpu_size_t *layer_size,
                                         const hal_dpu_position_t *layer_pos)
{
    uint32_t right;
    uint32_t bottom;

    IM_HAL_PARAM_CHECK(ll_dpu_is_instance(dpux));
    IM_HAL_PARAM_CHECK(dpu_size_is_valid(frame_size));
    IM_HAL_PARAM_CHECK(dpu_size_is_valid(layer_size));
    IM_HAL_PARAM_CHECK(layer_pos != NULL);

    right  = (uint32_t)layer_pos->x + layer_size->width;
    bottom = (uint32_t)layer_pos->y + layer_size->height;
    IM_HAL_PARAM_CHECK(right <= frame_size->width);
    IM_HAL_PARAM_CHECK(bottom <= frame_size->height);
    IM_HAL_STATE_CHECK_RETURN(s_dpu_state.is_initialized, IM_ERR_NOT_READY);

    dpu_warn_size_over_datasheet(frame_size->width, frame_size->height);
    ll_dpu_set_direct_frame_size(dpux, frame_size->width, frame_size->height);
    ll_dpu_set_direct_layer_size(dpux, layer_size->width, layer_size->height);
    ll_dpu_set_direct_layer_pos(dpux, layer_pos->x, layer_pos->y);

    return IM_OK;
}

error_code_t hal_dpu_config_csc(dpu_regs_t *dpux, const hal_dpu_csc_config_t *config)
{
    IM_HAL_PARAM_CHECK(ll_dpu_is_instance(dpux));
    IM_HAL_PARAM_CHECK(config != NULL);
    IM_HAL_PARAM_CHECK(config->mult_y  <= (DPU_CSC_MULT_Y_MASK >> DPU_CSC_MULT_Y_SHIFT));
    IM_HAL_PARAM_CHECK(config->mult_rv <= (DPU_CSC_MULT_RV_MASK >> DPU_CSC_MULT_RV_SHIFT));
    IM_HAL_PARAM_CHECK(config->mult_gu <= (DPU_CSC_MULT_GU_MASK >> DPU_CSC_MULT_GU_SHIFT));
    IM_HAL_PARAM_CHECK(config->mult_gv <= (DPU_CSC_MULT_GV_MASK >> DPU_CSC_MULT_GV_SHIFT));
    IM_HAL_PARAM_CHECK(config->mult_bu <= (DPU_CSC_MULT_BU_MASK >> DPU_CSC_MULT_BU_SHIFT));
    IM_HAL_PARAM_CHECK(config->sub_y   <= (DPU_CSC_SUB_Y_MASK >> DPU_CSC_SUB_Y_SHIFT));
    IM_HAL_PARAM_CHECK(config->sub_uv  <= (DPU_CSC_SUB_UV_MASK >> DPU_CSC_SUB_UV_SHIFT));
    IM_HAL_STATE_CHECK_RETURN(s_dpu_state.is_initialized, IM_ERR_NOT_READY);

    ll_dpu_set_csc_mult_yrv(dpux, (uint32_t)config->mult_y, (uint32_t)config->mult_rv);
    ll_dpu_set_csc_mult_gugv(dpux, (uint32_t)config->mult_gv, (uint32_t)config->mult_gu);
    ll_dpu_set_csc_mult_bu(dpux, (uint32_t)config->mult_bu);
    ll_dpu_set_csc_sub_yuv(dpux, (uint32_t)config->sub_uv, (uint32_t)config->sub_y);

    return IM_OK;
}
