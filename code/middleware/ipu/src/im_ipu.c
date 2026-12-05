/**
 * @file im_ipu.c
 * @brief Middleware implementation for IPU frame processing.
 */
#include "im_ipu.h"

#include <string.h>

#include "hal_ipu.h"
#include "im_cache.h"
#include "im_check.h"
#include "im_irq.h"
#include "im_log.h"
#include "im_time.h"
#include "im_utils.h"
#include "mutex.h"
#include "thread_waiter.h"

#define IM_IPU_DEFAULT_TIMEOUT_MS 1000U
#define IM_IPU_IRQ_NAME           "im_ipu"

typedef struct {
    uint32_t y;
    uint32_t uv;
} im_ipu_dbuf_addr_t;

typedef struct {
    uint8_t *storage;
    uint32_t slot_size;
    im_ipu_dbuf_addr_t slot[2];
} im_ipu_dbuf_image_t;

struct im_ipu {
    im_ipu_config_t config;
    im_ipu_output_t output;
    mutex_t lock;
    thread_waiter_t frame_waiter;
    bool opened;
    bool config_set;
    bool hw_configured;
    bool needs_stop;
    uint32_t in_flight;
    volatile uint32_t completed;
    uint32_t consumed;
    uint32_t submit_buf;
    uint32_t bound_y_stride;
    uint32_t bound_uv_stride;
    uint32_t bound_ch0_y_stride;
    uint32_t bound_ch0_uv_stride;
    /* Continuous mode alternates two logical slots for each input image.
     * storage is used only when the input is copied instead of caller-owned. */
    struct im_ipu_continuous_dbuf_state {
        bool active;
        uint32_t current_slot;
        const im_ipu_frame_t *src;
        im_ipu_dbuf_image_t bg;
        im_ipu_dbuf_image_t ch0;
    } continuous_dbuf;
};

static struct im_ipu s_ipu;

static void im_ipu_irq_entry(uint32_t irq_id, void *user_ctx);
static error_code_t im_ipu_irq_open(void);
static void im_ipu_dbuf_slot_addr(const struct im_ipu *ipu, uint32_t slot, uint32_t *bg_y,
                                  uint32_t *bg_uv, uint32_t *ch0_y, uint32_t *ch0_uv);
static void im_ipu_dbuf_fill_slot(struct im_ipu *ipu, uint32_t slot);
static error_code_t im_ipu_dbuf_point(struct im_ipu *ipu, uint32_t slot);
static error_code_t im_ipu_dbuf_publish_caller(struct im_ipu *ipu, uint32_t slot);

static struct im_ipu *im_ipu_resolve(const im_ipu_t *handle)
{
    return (handle == &s_ipu) ? (struct im_ipu *)handle : NULL;
}

#define IM_IPU_FMT_PACKED (1U << 0U)
#define IM_IPU_FMT_YUV    (1U << 1U)
#define IM_IPU_FMT_PLANAR (1U << 2U)

#define IM_IPU_PATH_BG_OSD (1U << 0U)
#define IM_IPU_PATH_BG_CSC (1U << 1U)
#define IM_IPU_PATH_CH0    (1U << 2U)
#define IM_IPU_PATH_OUTPUT (1U << 3U)

/** Per-format properties shared by all IPU image paths. */
typedef struct {
    uint8_t flags;     /* IM_IPU_FMT_* */
    uint8_t y_bpp;     /* Y or packed plane bytes per pixel for min stride */
    uint8_t uv_bpp;    /* UV plane bytes per pixel; 0 when unused */
    uint8_t path_mask; /* IM_IPU_PATH_* supported paths */
} im_ipu_format_info_t;

static const im_ipu_format_info_t s_ipu_format_info[IM_IPU_FORMAT_COUNT] = {
    [IM_IPU_FORMAT_ARGB8888] = {IM_IPU_FMT_PACKED, 4U, 0U,
                                IM_IPU_PATH_BG_OSD | IM_IPU_PATH_CH0 | IM_IPU_PATH_OUTPUT},
    [IM_IPU_FORMAT_RGB888]   = {IM_IPU_FMT_PACKED, 4U, 0U, IM_IPU_PATH_CH0 | IM_IPU_PATH_OUTPUT},
    [IM_IPU_FORMAT_NV12]     = {IM_IPU_FMT_YUV | IM_IPU_FMT_PLANAR, 1U, 1U,
                                IM_IPU_PATH_BG_OSD | IM_IPU_PATH_BG_CSC | IM_IPU_PATH_CH0 |
                                    IM_IPU_PATH_OUTPUT},
    [IM_IPU_FORMAT_NV21]     = {IM_IPU_FMT_YUV | IM_IPU_FMT_PLANAR, 1U, 1U,
                                IM_IPU_PATH_CH0 | IM_IPU_PATH_OUTPUT},
    [IM_IPU_FORMAT_YUV422]   = {IM_IPU_FMT_YUV, 2U, 0U, IM_IPU_PATH_BG_OSD | IM_IPU_PATH_BG_CSC},
    [IM_IPU_FORMAT_HSV]      = {0U, 1U, 2U, IM_IPU_PATH_OUTPUT},
    [IM_IPU_FORMAT_ARGB1555] = {IM_IPU_FMT_PACKED, 2U, 0U, IM_IPU_PATH_CH0},
    [IM_IPU_FORMAT_2BIT]     = {IM_IPU_FMT_PACKED, 0U, 0U, IM_IPU_PATH_CH0},
};

static const im_ipu_format_info_t *im_ipu_format_info_get(im_ipu_format_t format)
{
    if ((unsigned int)format >= (unsigned int)IM_IPU_FORMAT_COUNT) {
        return NULL;
    }
    return &s_ipu_format_info[format];
}

static bool im_ipu_format_is_valid(im_ipu_format_t format)
{
    const im_ipu_format_info_t *info = im_ipu_format_info_get(format);

    return (info != NULL) && (info->path_mask != 0U);
}

static bool im_ipu_format_is_packed(im_ipu_format_t format)
{
    const im_ipu_format_info_t *info = im_ipu_format_info_get(format);

    return (info != NULL) && ((info->flags & IM_IPU_FMT_PACKED) != 0U);
}

static bool im_ipu_format_is_yuv(im_ipu_format_t format)
{
    const im_ipu_format_info_t *info = im_ipu_format_info_get(format);

    return (info != NULL) && ((info->flags & IM_IPU_FMT_YUV) != 0U);
}

static bool im_ipu_format_is_planar(im_ipu_format_t format)
{
    const im_ipu_format_info_t *info = im_ipu_format_info_get(format);

    return (info != NULL) && ((info->flags & IM_IPU_FMT_PLANAR) != 0U);
}

static bool im_ipu_format_path_supported(im_ipu_format_t format, uint8_t path_mask)
{
    const im_ipu_format_info_t *info = im_ipu_format_info_get(format);

    return (info != NULL) && ((info->path_mask & path_mask) != 0U);
}

static bool im_ipu_order_is_valid(im_ipu_order_t order)
{
    return (unsigned int)order < (unsigned int)IM_IPU_ORDER_COUNT;
}

static bool im_ipu_channel0_format_supported(im_ipu_format_t format)
{
    return im_ipu_format_path_supported(format, IM_IPU_PATH_CH0);
}

static bool im_ipu_output_format_supported(im_ipu_format_t format)
{
    return im_ipu_format_path_supported(format, IM_IPU_PATH_OUTPUT);
}

static uint32_t im_ipu_min_stride(im_ipu_format_t format, uint32_t width)
{
    const im_ipu_format_info_t *info = im_ipu_format_info_get(format);

    if (format == IM_IPU_FORMAT_2BIT) {
        return IM_ALIGN_UP((width + 3U) / 4U, 8U);
    }
    return (info != NULL) ? IM_ALIGN_UP(width * (uint32_t)info->y_bpp, 8U) : 0U;
}

static uint32_t im_ipu_uv_min_stride(im_ipu_format_t format, uint32_t width)
{
    const im_ipu_format_info_t *info = im_ipu_format_info_get(format);

    return (info != NULL) ? IM_ALIGN_UP(width * (uint32_t)info->uv_bpp, 8U) : 0U;
}

static bool im_ipu_is_aligned_8(uint32_t value)
{
    return (value & 7U) == 0U;
}

typedef struct {
    uint32_t y_addr;
    uint32_t y_stride;
    uint32_t uv_addr;
    uint32_t uv_stride;
    uint32_t v_addr;
    uint32_t v_stride;
} im_ipu_output_layout_t;

static im_ipu_format_t im_ipu_effective_output_format(const im_ipu_config_t *config,
                                                      const im_ipu_output_t *output)
{
    return (config->mode == IM_IPU_MODE_OSD) ? config->background.format : output->format;
}

static void im_ipu_output_layout(const im_ipu_config_t *config, const im_ipu_output_t *output,
                                 im_ipu_output_layout_t *layout)
{
    const im_ipu_format_t format = im_ipu_effective_output_format(config, output);
    const uint32_t width         = config->background.width;
    const uint32_t height        = config->background.height;

    memset(layout, 0, sizeof(*layout));
    layout->y_addr   = (uint32_t)(uintptr_t)output->y.addr;
    layout->y_stride = output->y.stride_bytes;
    if (layout->y_stride == 0U) {
        layout->y_stride = im_ipu_min_stride(format, width);
    }

    if ((format == IM_IPU_FORMAT_NV12) || (format == IM_IPU_FORMAT_NV21) ||
        (format == IM_IPU_FORMAT_HSV)) {
        layout->uv_addr = (uint32_t)(uintptr_t)output->uv.addr;
        if (layout->uv_addr == 0U) {
            layout->uv_addr = layout->y_addr + (layout->y_stride * height);
        }
        layout->uv_stride = output->uv.stride_bytes;
        if (layout->uv_stride == 0U) {
            layout->uv_stride = im_ipu_uv_min_stride(format, width);
        }
    }

    if (format == IM_IPU_FORMAT_HSV) {
        layout->v_addr = (uint32_t)(uintptr_t)output->v.addr;
        if (layout->v_addr == 0U) {
            layout->v_addr = layout->uv_addr + (layout->uv_stride * height);
        }
        layout->v_stride = output->v.stride_bytes;
        if (layout->v_stride == 0U) {
            layout->v_stride = im_ipu_min_stride(format, width);
        }
    }
}

static void im_ipu_output_cache_invalidate(const im_ipu_config_t *config,
                                           const im_ipu_output_t *output)
{
    const im_ipu_format_t format = im_ipu_effective_output_format(config, output);
    const uint32_t height        = config->background.height;
    im_ipu_output_layout_t layout;

    if ((config->route != IM_IPU_ROUTE_PSRAM) || (output->y.addr == NULL)) {
        return;
    }
    im_ipu_output_layout(config, output, &layout);
    sys_cache_data_invalidate_by_addr((void *)(uintptr_t)layout.y_addr,
                                     (size_t)layout.y_stride * height);
    if ((format == IM_IPU_FORMAT_NV12) || (format == IM_IPU_FORMAT_NV21)) {
        sys_cache_data_invalidate_by_addr((void *)(uintptr_t)layout.uv_addr,
                                         (size_t)layout.uv_stride * ((height + 1U) / 2U));
    } else if (format == IM_IPU_FORMAT_HSV) {
        sys_cache_data_invalidate_by_addr((void *)(uintptr_t)layout.uv_addr,
                                         (size_t)layout.uv_stride * height);
        sys_cache_data_invalidate_by_addr((void *)(uintptr_t)layout.v_addr,
                                         (size_t)layout.v_stride * height);
    }
}

static error_code_t im_ipu_validate_csc_path(const im_ipu_config_t *config)
{
    IM_PARAM_CHECK_RETURN(
        im_ipu_format_path_supported(config->background.format, IM_IPU_PATH_BG_CSC),
        IM_ERR_UNSUPPORTED);
    return IM_OK;
}

static error_code_t im_ipu_validate_osd_path(const im_ipu_config_t *config)
{
    const uint32_t width  = config->background.width;
    const uint32_t height = config->background.height;

    /* OSD background supports ARGB8888/NV12/YUV422. */
    IM_PARAM_CHECK_RETURN(
        im_ipu_format_path_supported(config->background.format, IM_IPU_PATH_BG_OSD),
        IM_ERR_UNSUPPORTED);
    if (!config->channel0.enable) {
        /* The big-picture data-move path supports ARGB8888/NV12/YUV422 to
         * PSRAM. DPU output still has its independent RGB888 restriction. */
        IM_PARAM_CHECK_RETURN((config->route != IM_IPU_ROUTE_DPU) ||
                                  (config->background.format == IM_IPU_FORMAT_RGB888),
                              IM_ERR_UNSUPPORTED);
        return IM_OK;
    }
    IM_PARAM_CHECK_RETURN(im_ipu_channel0_format_supported(config->channel0.image.format),
                          IM_ERR_UNSUPPORTED);
    /* ch0 CSC follows the background colorspace; packed keeps pixel alpha,
     * planar has no alpha and uses global 0xFF. */
    if (im_ipu_format_is_packed(config->channel0.image.format)) {
        IM_PARAM_CHECK(im_ipu_order_is_valid(config->channel0.image.order));
    }
    IM_PARAM_CHECK((config->channel0.image.width >= HAL_IPU_DIMENSION_MIN) &&
                   (config->channel0.image.width <= HAL_IPU_WIDTH_MAX) &&
                   (config->channel0.image.height >= HAL_IPU_DIMENSION_MIN) &&
                   (config->channel0.image.height <= HAL_IPU_OSD_HEIGHT_MAX));
    IM_PARAM_CHECK(config->channel0.image.width <= width);
    IM_PARAM_CHECK(config->channel0.image.height <= height);
    IM_PARAM_CHECK(((uint32_t)config->channel0.xpos + config->channel0.image.width) <= width);
    IM_PARAM_CHECK(((uint32_t)config->channel0.ypos + config->channel0.image.height) <= height);
    if (im_ipu_format_is_planar(config->channel0.image.format)) {
        IM_PARAM_CHECK((config->channel0.image.width % 2U) == 0U);
        IM_PARAM_CHECK((config->channel0.image.height % 2U) == 0U);
    }
    IM_PARAM_CHECK((unsigned int)config->channel0.osdm <= (unsigned int)IM_IPU_OSDM_XOR);
    if (config->channel0.alpha.override) {
        IM_PARAM_CHECK((config->channel0.alpha.select == IM_IPU_ALPHA_SELECT_PIXEL) ||
                       (config->channel0.alpha.select == IM_IPU_ALPHA_SELECT_GLOBAL) ||
                       (config->channel0.alpha.select == IM_IPU_ALPHA_SELECT_PIXEL_X_GLOBAL));
    }
    return IM_OK;
}

static error_code_t im_ipu_validate_config(const im_ipu_config_t *config)
{
    const uint32_t width  = config->background.width;
    const uint32_t height = config->background.height;
    error_code_t ret;

    IM_PARAM_CHECK((config->mode == IM_IPU_MODE_OSD) || (config->mode == IM_IPU_MODE_CSC));
    IM_PARAM_CHECK((config->refresh == IM_IPU_REFRESH_SINGLE) ||
                   (config->refresh == IM_IPU_REFRESH_CONTINUOUS));
    IM_PARAM_CHECK((config->route == IM_IPU_ROUTE_PSRAM) || (config->route == IM_IPU_ROUTE_DPU));
    IM_PARAM_CHECK((config->foreground == IM_IPU_LAYER_CHANNEL0) ||
                   (config->foreground == IM_IPU_LAYER_BACKGROUND));
    if (config->background_alpha.override) {
        IM_PARAM_CHECK((config->background_alpha.select == IM_IPU_ALPHA_SELECT_PIXEL) ||
                       (config->background_alpha.select == IM_IPU_ALPHA_SELECT_GLOBAL) ||
                       (config->background_alpha.select == IM_IPU_ALPHA_SELECT_PIXEL_X_GLOBAL));
    }
    IM_PARAM_CHECK((width >= HAL_IPU_DIMENSION_MIN) &&
                   (width <= HAL_IPU_WIDTH_MAX) &&
                   (height >= HAL_IPU_DIMENSION_MIN) &&
                   (height <= HAL_IPU_HEIGHT_MAX));
    IM_PARAM_CHECK(im_ipu_format_is_valid(config->background.format));
    if (im_ipu_format_is_packed(config->background.format)) {
        IM_PARAM_CHECK(im_ipu_order_is_valid(config->background.order));
    }
    if (im_ipu_format_is_planar(config->background.format)) {
        IM_PARAM_CHECK((width % 2U) == 0U);
        IM_PARAM_CHECK((height % 2U) == 0U);
    }

    if (config->mode == IM_IPU_MODE_CSC) {
        ret = im_ipu_validate_csc_path(config);
    } else {
        ret = im_ipu_validate_osd_path(config);
    }
    if (ret != IM_OK) {
        return ret;
    }

    return IM_OK;
}

static void im_ipu_build_osd_channel0(hal_ipu_config_t *hal_cfg, const im_ipu_config_t *config,
                                      const im_ipu_frame_t *frame)
{
    const bool ch0_has_uv = im_ipu_format_is_planar(config->channel0.image.format);
    const bool ch0_packed = im_ipu_format_is_packed(config->channel0.image.format);

    hal_cfg->osd_channel0.enable = config->channel0.enable;
    if (!config->channel0.enable) {
        return;
    }
    hal_cfg->osd_channel0.prem = config->premultiply.channel0_premultiplied;

    if (config->foreground == IM_IPU_LAYER_BACKGROUND) {
        hal_cfg->osd_channel0.pad_sel = true;
        hal_cfg->osd_channel0.osd_sel = true;
    }
    /* 2-bit palette: the pixel high bit picks the alpha, the low bit the color.
     * The old SDK programs these registers only for a 2-bit channel, so a
     * non-2-bit config leaves them at the reset-zero defaults. */
    if (config->channel0.image.format == IM_IPU_FORMAT_2BIT) {
        hal_cfg->two_bit.bit_1 = ((uint32_t)config->channel0.two_bit.alpha_1 << 24U) |
                                 (config->channel0.two_bit.color_1 & 0x00FFFFFFU);
        hal_cfg->two_bit.bit_0 = ((uint32_t)config->channel0.two_bit.alpha_0 << 24U) |
                                 (config->channel0.two_bit.color_0 & 0x00FFFFFFU);
        hal_cfg->two_bit.mask = config->channel0.two_bit.mask_en ? 1U : 0U;
    }
    hal_cfg->osd_channel0.format   = (hal_ipu_format_t)config->channel0.image.format;
    hal_cfg->osd_channel0.width    = config->channel0.image.width;
    hal_cfg->osd_channel0.height   = config->channel0.image.height;
    hal_cfg->osd_channel0.xpos     = config->channel0.xpos;
    hal_cfg->osd_channel0.ypos     = config->channel0.ypos;
    hal_cfg->osd_channel0.y_addr   = (uint32_t)(uintptr_t)frame->channel0.y.addr;
    hal_cfg->osd_channel0.y_stride = frame->channel0.y.stride_bytes;
    if (ch0_packed) {
        hal_cfg->osd_channel0.order = (hal_ipu_order_t)config->channel0.image.order;
    }
    if (ch0_has_uv) {
        hal_cfg->osd_channel0.uv_addr   = (uint32_t)(uintptr_t)frame->channel0.uv.addr;
        hal_cfg->osd_channel0.uv_stride = frame->channel0.uv.stride_bytes;
    }
    if (ch0_packed) {
        hal_cfg->osd_channel0.csc_control =
            im_ipu_format_is_yuv(config->background.format) ? HAL_IPU_CSC_RGB_TO_YUV
                                                            : HAL_IPU_CSC_NONE;
        hal_cfg->osd_channel0.alpha_select = HAL_IPU_ALPHA_SELECT_PIXEL;
    } else {
        hal_cfg->osd_channel0.csc_control =
            im_ipu_format_is_yuv(config->background.format) ? HAL_IPU_CSC_NONE
                                                            : HAL_IPU_CSC_YUV_TO_RGB;
        hal_cfg->osd_channel0.alpha_select = HAL_IPU_ALPHA_SELECT_GLOBAL;
        hal_cfg->osd_channel0.global_alpha = 0xFFU;
    }
    if (config->channel0.alpha.override) {
        hal_cfg->osd_channel0.alpha_select =
            (hal_ipu_alpha_select_t)config->channel0.alpha.select;
        hal_cfg->osd_channel0.global_alpha = config->channel0.alpha.global_alpha;
    }
    hal_cfg->osd_channel0.osdm = (uint8_t)config->channel0.osdm;
    if (hal_cfg->osd_channel0.csc_control == HAL_IPU_CSC_RGB_TO_YUV) {
        hal_ipu_csc_set_default_rgb2yuv(&hal_cfg->csc);
    } else if (hal_cfg->osd_channel0.csc_control == HAL_IPU_CSC_YUV_TO_RGB) {
        hal_ipu_csc_set_default_yuv2rgb(&hal_cfg->csc);
    }
}

static void im_ipu_build_hal_config(const struct im_ipu *ipu, const im_ipu_frame_t *frame,
                                    hal_ipu_config_t *hal_cfg)
{
    const im_ipu_config_t *config = &ipu->config;
    const bool bg_has_uv          = config->background.format == IM_IPU_FORMAT_NV12;
    const bool ch0_used = (config->mode == IM_IPU_MODE_OSD) && config->channel0.enable;
    const bool ch0_has_uv =
        ch0_used && im_ipu_format_is_planar(config->channel0.image.format);
    im_ipu_output_layout_t out_layout;

    memset(hal_cfg, 0, sizeof(*hal_cfg));

    /* im_ipu format/order enum values mirror the HAL enum values. */
    hal_cfg->input.format   = (hal_ipu_format_t)config->background.format;
    hal_cfg->input.y_addr   = (uint32_t)(uintptr_t)frame->background.y.addr;
    hal_cfg->input.y_stride = frame->background.y.stride_bytes;
    hal_cfg->input.width    = config->background.width;
    hal_cfg->input.height   = config->background.height;
    if (im_ipu_format_is_packed(config->background.format)) {
        hal_cfg->input.order = (hal_ipu_order_t)config->background.order;
    }
    if (bg_has_uv) {
        hal_cfg->input.uv_addr   = (uint32_t)(uintptr_t)frame->background.uv.addr;
        hal_cfg->input.uv_stride = frame->background.uv.stride_bytes;
    }

    /* OSD output follows the background format; CSC output is user-selected. */
    hal_cfg->output.format =
        (hal_ipu_format_t)im_ipu_effective_output_format(config, &frame->output);
    if (im_ipu_format_is_packed(im_ipu_effective_output_format(config, &frame->output))) {
        hal_cfg->output.order =
            (hal_ipu_order_t)((config->mode == IM_IPU_MODE_OSD) ? config->background.order
                                                                : frame->output.order);
    }

    hal_cfg->osd_background.format = (hal_ipu_format_t)config->background.format;
    if (im_ipu_format_is_packed(config->background.format)) {
        hal_cfg->osd_background.order = (hal_ipu_order_t)config->background.order;
    }

    /* Per-pixel alpha is the background default; an override may make it
     * opaque (GLOBAL 0xFF) or route it through another alpha source. */
    hal_cfg->osd_background.alpha_select = HAL_IPU_ALPHA_SELECT_PIXEL;
    if (config->background_alpha.override) {
        hal_cfg->osd_background.alpha_select =
            (hal_ipu_alpha_select_t)config->background_alpha.select;
        hal_cfg->osd_background.global_alpha = config->background_alpha.global_alpha;
    }
    /* PREM must follow the input buffers' convention; the caller configures it. */
    hal_cfg->osd_background.prem = config->premultiply.background_premultiplied;
    hal_cfg->control.osd_lay_padding_argb =
        config->osd_color.layer_padding_argb;
    if (config->mode == IM_IPU_MODE_OSD) {
        hal_cfg->osd_background.mask_en =
            config->osd_color.background_solid_enable;
        hal_cfg->osd_background.bak_argb =
            config->osd_color.background_solid_argb;
    }

    if (!config->channel0.enable && im_ipu_format_is_packed(config->background.format)) {
        hal_cfg->input.order          = (hal_ipu_order_t)IM_IPU_ORDER_BGRA;
        hal_cfg->output.order         = (hal_ipu_order_t)IM_IPU_ORDER_BGRA;
        hal_cfg->osd_channel0.format  = (hal_ipu_format_t)config->background.format;
        hal_cfg->osd_channel0.order   = (hal_ipu_order_t)IM_IPU_ORDER_BGRA;
    }

    if (config->mode == IM_IPU_MODE_OSD) {
        im_ipu_build_osd_channel0(hal_cfg, config, frame);
        if (config->channel0.enable) {
            hal_cfg->osd_channel0.mask_en =
                config->osd_color.channel0_solid_enable;
            hal_cfg->osd_channel0.bak_argb =
                config->osd_color.channel0_solid_argb;
        }
    } else {
        hal_ipu_csc_set_default_yuv2rgb(&hal_cfg->csc);
    }

    /* Start the hardware on slot 0; later submits switch to slot 1. */
    if (ipu->continuous_dbuf.active) {
        uint32_t bg_y;
        uint32_t bg_uv;
        uint32_t ch0_y;
        uint32_t ch0_uv;

        im_ipu_dbuf_slot_addr(ipu, 0U, &bg_y, &bg_uv, &ch0_y, &ch0_uv);
        hal_cfg->input.y_addr = bg_y;
        if (bg_has_uv) {
            hal_cfg->input.uv_addr = bg_uv;
        }
        if (ch0_used) {
            hal_cfg->osd_channel0.y_addr = ch0_y;
            if (ch0_has_uv) {
                hal_cfg->osd_channel0.uv_addr = ch0_uv;
            }
        }
    }

    if (config->route == IM_IPU_ROUTE_PSRAM) {
        im_ipu_output_layout(config, &frame->output, &out_layout);
        hal_cfg->output.y_addr    = out_layout.y_addr;
        hal_cfg->output.y_stride  = out_layout.y_stride;
        hal_cfg->output.uv_addr   = out_layout.uv_addr;
        hal_cfg->output.uv_stride = out_layout.uv_stride;
        hal_cfg->output.v_addr    = out_layout.v_addr;
        hal_cfg->output.v_stride  = out_layout.v_stride;
    }

    hal_cfg->control.continuous_mode = (config->refresh == IM_IPU_REFRESH_CONTINUOUS);
    hal_cfg->control.output_to_dpu   = (config->route == IM_IPU_ROUTE_DPU);
    hal_cfg->control.arb_mode        = HAL_IPU_ARB_MODE_ROUND_ROBIN;
    hal_cfg->control.ch0_priority    = HAL_IPU_ARB_PRIORITY_HIGH;
    hal_cfg->control.ch1_priority    = HAL_IPU_ARB_PRIORITY_LOW;
}

static error_code_t im_ipu_frame_validate_channel0(const struct im_ipu *ipu,
                                                   const im_ipu_frame_t *frame)
{
    const im_ipu_config_t *config = &ipu->config;
    const bool ch0_has_uv         = im_ipu_format_is_planar(config->channel0.image.format);
    uint32_t min_stride;

    if (!config->channel0.enable) {
        return IM_OK;
    }
    if ((frame->channel0.y.addr == NULL) ||
        !im_ipu_is_aligned_8((uint32_t)(uintptr_t)frame->channel0.y.addr) ||
        !im_ipu_is_aligned_8(frame->channel0.y.stride_bytes)) {
        return IM_ERR_INVALID_PARAM;
    }
    min_stride = im_ipu_min_stride(config->channel0.image.format, config->channel0.image.width);
    if (frame->channel0.y.stride_bytes < min_stride) {
        return IM_ERR_INVALID_PARAM;
    }
    if (ch0_has_uv) {
        if ((frame->channel0.uv.addr == NULL) ||
            !im_ipu_is_aligned_8((uint32_t)(uintptr_t)frame->channel0.uv.addr) ||
            !im_ipu_is_aligned_8(frame->channel0.uv.stride_bytes) ||
            (frame->channel0.uv.stride_bytes < config->channel0.image.width)) {
            return IM_ERR_INVALID_PARAM;
        }
    }
    /* Continuous mode programs the strides once; later frames must match. */
    if ((config->refresh == IM_IPU_REFRESH_CONTINUOUS) && ipu->hw_configured) {
        if ((frame->channel0.y.stride_bytes != ipu->bound_ch0_y_stride) ||
            (ch0_has_uv != (ipu->bound_ch0_uv_stride != 0U)) ||
            (ch0_has_uv && (frame->channel0.uv.stride_bytes != ipu->bound_ch0_uv_stride))) {
            return IM_ERR_INVALID_PARAM;
        }
    }
    return IM_OK;
}

static error_code_t im_ipu_frame_validate(const struct im_ipu *ipu, const im_ipu_frame_t *frame)
{
    const im_ipu_config_t *config = &ipu->config;
    const bool bg_has_uv          = config->background.format == IM_IPU_FORMAT_NV12;
    const im_ipu_format_t out_format = im_ipu_effective_output_format(config, &frame->output);
    uint32_t min_stride;
    uint32_t min_uv_stride;
    error_code_t ret;

    if ((frame->background.y.addr == NULL) ||
        !im_ipu_is_aligned_8((uint32_t)(uintptr_t)frame->background.y.addr) ||
        !im_ipu_is_aligned_8(frame->background.y.stride_bytes)) {
        return IM_ERR_INVALID_PARAM;
    }
    min_stride = im_ipu_min_stride(config->background.format, config->background.width);
    if (frame->background.y.stride_bytes < min_stride) {
        return IM_ERR_INVALID_PARAM;
    }
    if (bg_has_uv) {
        if ((frame->background.uv.addr == NULL) ||
            !im_ipu_is_aligned_8((uint32_t)(uintptr_t)frame->background.uv.addr) ||
            !im_ipu_is_aligned_8(frame->background.uv.stride_bytes) ||
            (frame->background.uv.stride_bytes < config->background.width)) {
            return IM_ERR_INVALID_PARAM;
        }
    }

    if (config->mode == IM_IPU_MODE_OSD) {
        ret = im_ipu_frame_validate_channel0(ipu, frame);
        if (ret != IM_OK) {
            return ret;
        }
    } else {
        /* CSC output format/order come from the frame. */
        if (!im_ipu_output_format_supported(frame->output.format)) {
            return IM_ERR_UNSUPPORTED;
        }
        if (im_ipu_format_is_packed(frame->output.format) &&
            !im_ipu_order_is_valid(frame->output.order)) {
            return IM_ERR_INVALID_PARAM;
        }
        /* IPU-to-DPU output is RGB only. */
        if ((config->route == IM_IPU_ROUTE_DPU) &&
            (frame->output.format != IM_IPU_FORMAT_RGB888)) {
            return IM_ERR_UNSUPPORTED;
        }
    }

    if (config->route == IM_IPU_ROUTE_PSRAM) {
        if ((frame->output.y.addr == NULL) ||
            !im_ipu_is_aligned_8((uint32_t)(uintptr_t)frame->output.y.addr)) {
            return IM_ERR_INVALID_PARAM;
        }
        min_stride = im_ipu_min_stride(out_format, config->background.width);
        if ((frame->output.y.stride_bytes < min_stride) ||
            !im_ipu_is_aligned_8(frame->output.y.stride_bytes)) {
            return IM_ERR_INVALID_PARAM;
        }
        if (im_ipu_format_is_planar(out_format) || (out_format == IM_IPU_FORMAT_HSV)) {
            if ((frame->output.uv.addr != NULL) &&
                !im_ipu_is_aligned_8((uint32_t)(uintptr_t)frame->output.uv.addr)) {
                return IM_ERR_INVALID_PARAM;
            }
            min_uv_stride = im_ipu_uv_min_stride(out_format, config->background.width);
            if ((frame->output.uv.stride_bytes != 0U) &&
                ((frame->output.uv.stride_bytes < min_uv_stride) ||
                 !im_ipu_is_aligned_8(frame->output.uv.stride_bytes))) {
                return IM_ERR_INVALID_PARAM;
            }
        }
        if (out_format == IM_IPU_FORMAT_HSV) {
            if ((frame->output.v.addr != NULL) &&
                !im_ipu_is_aligned_8((uint32_t)(uintptr_t)frame->output.v.addr)) {
                return IM_ERR_INVALID_PARAM;
            }
            if ((frame->output.v.stride_bytes != 0U) &&
                ((frame->output.v.stride_bytes < min_stride) ||
                 !im_ipu_is_aligned_8(frame->output.v.stride_bytes))) {
                return IM_ERR_INVALID_PARAM;
            }
        }
    }

    if ((config->refresh == IM_IPU_REFRESH_CONTINUOUS) && ipu->hw_configured) {
        if ((frame->background.y.stride_bytes != ipu->bound_y_stride) ||
            (bg_has_uv != (ipu->bound_uv_stride != 0U)) ||
            (bg_has_uv && (frame->background.uv.stride_bytes != ipu->bound_uv_stride))) {
            return IM_ERR_INVALID_PARAM;
        }
    }
    return IM_OK;
}

static void im_ipu_plane_clean(const im_ipu_plane_t *plane, size_t size)
{
    if ((plane->addr != NULL) && (size != 0U)) {
        sys_cache_data_clean_by_addr(plane->addr, size);
    }
}

static void im_ipu_frame_cache_clean(const im_ipu_config_t *config, const im_ipu_frame_t *frame)
{
    im_ipu_plane_clean(&frame->background.y,
                       (size_t)frame->background.y.stride_bytes * config->background.height);
    if (config->background.format == IM_IPU_FORMAT_NV12) {
        im_ipu_plane_clean(&frame->background.uv, (size_t)frame->background.uv.stride_bytes *
                                                      ((config->background.height + 1U) / 2U));
    }
    if (config->mode == IM_IPU_MODE_OSD) {
        im_ipu_plane_clean(&frame->channel0.y,
                           (size_t)frame->channel0.y.stride_bytes * config->channel0.image.height);
        if (im_ipu_format_is_planar(config->channel0.image.format)) {
            im_ipu_plane_clean(&frame->channel0.uv,
                               (size_t)frame->channel0.uv.stride_bytes *
                                   ((config->channel0.image.height + 1U) / 2U));
        }
    }
}

static uint32_t im_ipu_ready_mask_for_buf(uint32_t buf_index)
{
    if (buf_index == 0U) {
        return (uint32_t)(HAL_IPU_BUFFER_BK0 | HAL_IPU_BUFFER_CH0_0);
    }
    return (uint32_t)(HAL_IPU_BUFFER_BK1 | HAL_IPU_BUFFER_CH0_1);
}

static void im_ipu_irq_callback(const ipu_regs_t *ipux, uint32_t irq_status, void *user_ctx)
{
    struct im_ipu *ipu = (struct im_ipu *)user_ctx;

    (void)ipux;
    if ((irq_status & (uint32_t)HAL_IPU_IRQ_OUT_END) != 0U) {
        ipu->completed++;
    }
    os_thread_waiter_wakeup(&ipu->frame_waiter);
}

static void im_ipu_irq_entry(uint32_t irq_id, void *user_ctx)
{
    (void)irq_id;
    (void)user_ctx;

    hal_ipu_irq_handler();
}

static error_code_t im_ipu_irq_open(void)
{
    error_code_t ret;

    ret = sys_irq_request((uint32_t)IRQ_IPU, im_ipu_irq_entry, IM_IPU_IRQ_NAME, NULL);
    if (ret != IM_OK) {
        return ret;
    }

    ret = sys_irq_enable((uint32_t)IRQ_IPU);
    if (ret != IM_OK) {
        (void)sys_irq_release((uint32_t)IRQ_IPU);
    }
    return ret;
}

/* Continuous-mode double buffer to avoid tearing: a single free-running
 * buffer makes the IPU re-read the same memory every frame, so a write
 * spanning a read period tears. Each image gets two middleware-owned slots;
 * submits fill the idle one and re-point the address, which the hardware
 * samples at the next frame boundary (xx_RY already enabled).
 */

static bool im_ipu_dbuf_supported(const struct im_ipu *ipu)
{
    return ipu->config.refresh == IM_IPU_REFRESH_CONTINUOUS;
}

/* Compute the total size of one filled slot from the caller strides. */
static void im_ipu_dbuf_sizes(const struct im_ipu *ipu, const im_ipu_frame_t *frame,
                              uint32_t *bg_slot, uint32_t *ch0_slot)
{
    const im_ipu_config_t *config = &ipu->config;

    *bg_slot = frame->background.y.stride_bytes * config->background.height;
    if (config->background.format == IM_IPU_FORMAT_NV12) {
        *bg_slot += frame->background.uv.stride_bytes * ((config->background.height + 1U) / 2U);
    }

    *ch0_slot = 0U;
    if ((config->mode == IM_IPU_MODE_OSD) && config->channel0.enable) {
        *ch0_slot = frame->channel0.y.stride_bytes * config->channel0.image.height;
        if (im_ipu_format_is_planar(config->channel0.image.format)) {
            *ch0_slot +=
                frame->channel0.uv.stride_bytes * ((config->channel0.image.height + 1U) / 2U);
        }
    }
}

/* Return the four plane addresses of a slot. */
static void im_ipu_dbuf_slot_addr(const struct im_ipu *ipu, uint32_t slot, uint32_t *bg_y,
                                  uint32_t *bg_uv, uint32_t *ch0_y, uint32_t *ch0_uv)
{
    *bg_y   = ipu->continuous_dbuf.bg.slot[slot].y;
    *bg_uv  = ipu->continuous_dbuf.bg.slot[slot].uv;
    *ch0_y  = ipu->continuous_dbuf.ch0.slot[slot].y;
    *ch0_uv = ipu->continuous_dbuf.ch0.slot[slot].uv;
}

/* Copy the caller content into a slot and clean cache back to DRAM. */
static void im_ipu_dbuf_fill_slot(struct im_ipu *ipu, uint32_t slot)
{
    const im_ipu_config_t *config = &ipu->config;
    const im_ipu_frame_t *src     = ipu->continuous_dbuf.src;
    uint8_t *bg = NULL;
    uint8_t *ch0 = NULL;
    uint32_t bg_y_size;
    uint32_t ch0_y_size;

    if (src == NULL) {
        return;
    }
    bg_y_size = src->background.y.stride_bytes * config->background.height;
    if (ipu->continuous_dbuf.bg.storage != NULL) {
        bg = ipu->continuous_dbuf.bg.storage +
             ((size_t)slot * ipu->continuous_dbuf.bg.slot_size);
        ipu->continuous_dbuf.bg.slot[slot].y = (uint32_t)(uintptr_t)bg;
        ipu->continuous_dbuf.bg.slot[slot].uv =
            (config->background.format == IM_IPU_FORMAT_NV12)
                ? (uint32_t)(uintptr_t)(bg + bg_y_size)
                : 0U;
    }

    ch0_y_size = src->channel0.y.stride_bytes * config->channel0.image.height;
    if (ipu->continuous_dbuf.ch0.storage != NULL) {
        ch0 = ipu->continuous_dbuf.ch0.storage +
              ((size_t)slot * ipu->continuous_dbuf.ch0.slot_size);
        ipu->continuous_dbuf.ch0.slot[slot].y = (uint32_t)(uintptr_t)ch0;
        ipu->continuous_dbuf.ch0.slot[slot].uv =
            im_ipu_format_is_planar(config->channel0.image.format)
                ? (uint32_t)(uintptr_t)(ch0 + ch0_y_size)
                : 0U;
    }

    if (config->route == IM_IPU_ROUTE_DPU) {
        ipu->continuous_dbuf.bg.slot[slot].y =
            (uint32_t)(uintptr_t)src->background.y.addr;
        ipu->continuous_dbuf.bg.slot[slot].uv =
            (config->background.format == IM_IPU_FORMAT_NV12)
                ? (uint32_t)(uintptr_t)src->background.uv.addr
                : 0U;
        ipu->continuous_dbuf.ch0.slot[slot].y =
            config->channel0.enable ? (uint32_t)(uintptr_t)src->channel0.y.addr : 0U;
        ipu->continuous_dbuf.ch0.slot[slot].uv =
            (config->channel0.enable &&
             im_ipu_format_is_planar(config->channel0.image.format))
                ? (uint32_t)(uintptr_t)src->channel0.uv.addr
                : 0U;
        return;
    }

    memcpy(bg, src->background.y.addr, bg_y_size);
    if (config->background.format == IM_IPU_FORMAT_NV12) {
        memcpy(bg + bg_y_size, src->background.uv.addr,
               ipu->continuous_dbuf.bg.slot_size - bg_y_size);
    }
    sys_cache_data_clean_by_addr(bg, ipu->continuous_dbuf.bg.slot_size);

    if (ch0 != NULL) {
        memcpy(ch0, src->channel0.y.addr, ch0_y_size);
        if (im_ipu_format_is_planar(config->channel0.image.format)) {
            memcpy(ch0 + ch0_y_size, src->channel0.uv.addr,
                   ipu->continuous_dbuf.ch0.slot_size - ch0_y_size);
        }
        sys_cache_data_clean_by_addr(ch0, ipu->continuous_dbuf.ch0.slot_size);
    }
}

/* Point the hardware input at a slot (takes effect at the next frame). */
static error_code_t im_ipu_dbuf_point(struct im_ipu *ipu, uint32_t slot)
{
    hal_ipu_frame_addr_t addr;

    memset(&addr, 0, sizeof(addr));
    im_ipu_dbuf_slot_addr(ipu, slot, &addr.y_addr, &addr.uv_addr, &addr.ch0_y_addr,
                          &addr.ch0_uv_addr);
    return hal_ipu_update_frame(hal_ipu_get_instance(), slot, &addr);
}

static error_code_t im_ipu_dbuf_publish_caller(struct im_ipu *ipu, uint32_t slot)
{
    hal_ipu_frame_addr_t addr;

    memset(&addr, 0, sizeof(addr));
    im_ipu_dbuf_slot_addr(ipu, slot, &addr.y_addr, &addr.uv_addr, &addr.ch0_y_addr,
                          &addr.ch0_uv_addr);
    return hal_ipu_update_frame(hal_ipu_get_instance(), 0U, &addr);
}

static error_code_t im_ipu_dbuf_publish(struct im_ipu *ipu, uint32_t slot)
{
    if (ipu->config.route == IM_IPU_ROUTE_DPU) {
        return im_ipu_dbuf_publish_caller(ipu, slot);
    }
    return im_ipu_dbuf_point(ipu, slot);
}

static void im_ipu_dbuf_release(struct im_ipu *ipu)
{
    if (ipu->continuous_dbuf.bg.storage != NULL) {
        sys_cache_free(ipu->continuous_dbuf.bg.storage);
        ipu->continuous_dbuf.bg.storage = NULL;
    }
    if (ipu->continuous_dbuf.ch0.storage != NULL) {
        sys_cache_free(ipu->continuous_dbuf.ch0.storage);
        ipu->continuous_dbuf.ch0.storage = NULL;
    }
    memset(&ipu->continuous_dbuf, 0, sizeof(ipu->continuous_dbuf));
}

/* Allocate and pre-fill both slots so the first frames are not garbage. */
static error_code_t im_ipu_dbuf_start(struct im_ipu *ipu, const im_ipu_frame_t *frame)
{
    uint32_t bg_slot;
    uint32_t ch0_slot;

    im_ipu_dbuf_sizes(ipu, frame, &bg_slot, &ch0_slot);
    if (bg_slot == 0U) {
        return IM_ERR_INVALID_PARAM;
    }

    if (ipu->config.route != IM_IPU_ROUTE_DPU) {
        ipu->continuous_dbuf.bg.storage =
            (uint8_t *)sys_cache_aligned_malloc((size_t)bg_slot * 2U);
        if (ipu->continuous_dbuf.bg.storage == NULL) {
            return IM_ERR_NO_MEMORY;
        }
    }
    ipu->continuous_dbuf.bg.slot_size = bg_slot;

    if ((ipu->config.route != IM_IPU_ROUTE_DPU) && (ch0_slot != 0U)) {
        ipu->continuous_dbuf.ch0.storage =
            (uint8_t *)sys_cache_aligned_malloc((size_t)ch0_slot * 2U);
        if (ipu->continuous_dbuf.ch0.storage == NULL) {
            im_ipu_dbuf_release(ipu);
            return IM_ERR_NO_MEMORY;
        }
        ipu->continuous_dbuf.ch0.slot_size = ch0_slot;
    }

    ipu->continuous_dbuf.src          = frame;
    ipu->continuous_dbuf.current_slot = 0U;
    ipu->continuous_dbuf.active       = true;
    im_ipu_dbuf_fill_slot(ipu, 0U);
    im_ipu_dbuf_fill_slot(ipu, 1U);
    return IM_OK;
}

static error_code_t im_ipu_wait_completion(struct im_ipu *ipu, uint32_t timeout_ms)
{
    uint32_t irq_status;
    uint32_t wait_ms;
    uint64_t deadline_us;

    wait_ms     = timeout_ms;
    deadline_us = sys_time_get_us() + ((uint64_t)wait_ms * 1000ULL);

    for (;;) {
        (void)hal_ipu_irq_status_get(hal_ipu_get_instance(), &irq_status);
        if ((irq_status & (uint32_t)HAL_IPU_IRQ_SIZE_ERR) != 0U) {
            return IM_ERR_IO;
        }
        if (ipu->completed > ipu->consumed) {
            return IM_OK;
        }
        if (sys_time_get_us() >= deadline_us) {
            return IM_ERR_TIMEOUT;
        }
        wait_ms = (uint32_t)((deadline_us - sys_time_get_us()) / 1000ULL);
        if (wait_ms == 0U) {
            wait_ms = 1U;
        }
        (void)os_thread_waiter_wait_timeout(&ipu->frame_waiter, wait_ms);
    }
}

static error_code_t im_ipu_submit_first(struct im_ipu *ipu, const im_ipu_frame_t *frame)
{
    hal_ipu_config_t hal_cfg;
    error_code_t ret;

    /* Continuous mode: enable the double buffer; on failure fall back to the
     * single-buffer free-run path (behavior unchanged from before). Drop any
     * slots left over from a previous continuous run before re-arming. */
    im_ipu_dbuf_release(ipu);
    if (im_ipu_dbuf_supported(ipu)) {
        ret = im_ipu_dbuf_start(ipu, frame);
        if (ret != IM_OK) {
            im_ipu_dbuf_release(ipu);
            IM_LOGW("im_ipu: double buffer unavailable ret=%d, fallback to single buffer",
                    (int)ret);
        }
    }

    im_ipu_build_hal_config(ipu, frame, &hal_cfg);
    ret = hal_ipu_config(hal_ipu_get_instance(), &hal_cfg);
    if (ret == IM_ERR_BUSY) {
        (void)hal_ipu_stop(hal_ipu_get_instance(), IM_IPU_DEFAULT_TIMEOUT_MS);
        ret = hal_ipu_config(hal_ipu_get_instance(), &hal_cfg);
    }
    if (ret != IM_OK) {
        im_ipu_dbuf_release(ipu);
        return ret;
    }
    (void)hal_ipu_buffer_ready_set(hal_ipu_get_instance(), im_ipu_ready_mask_for_buf(0U));
    ret = hal_ipu_start(hal_ipu_get_instance());
    if (ret != IM_OK) {
        im_ipu_dbuf_release(ipu);
        return ret;
    }
    ipu->submit_buf = 1U;
    if (ipu->config.refresh == IM_IPU_REFRESH_CONTINUOUS) {
        ipu->bound_y_stride  = frame->background.y.stride_bytes;
        ipu->bound_uv_stride = (ipu->config.background.format == IM_IPU_FORMAT_NV12)
                                   ? frame->background.uv.stride_bytes
                                   : 0U;
        if ((ipu->config.mode == IM_IPU_MODE_OSD) && ipu->config.channel0.enable) {
            ipu->bound_ch0_y_stride  = frame->channel0.y.stride_bytes;
            ipu->bound_ch0_uv_stride = im_ipu_format_is_planar(ipu->config.channel0.image.format)
                                           ? frame->channel0.uv.stride_bytes
                                           : 0U;
        }
        ipu->hw_configured = true;
    }
    return IM_OK;
}

static error_code_t im_ipu_submit_continuous(struct im_ipu *ipu, const im_ipu_frame_t *frame)
{
    hal_ipu_frame_addr_t addr;
    error_code_t ret;

    /* Double buffer active: fill the idle slot with the caller content and
     * re-point the hardware address, sampled at the next frame boundary. */
    if (ipu->continuous_dbuf.active) {
        const uint32_t next = ipu->continuous_dbuf.current_slot ^ 1U;

        ipu->continuous_dbuf.src = frame;
        im_ipu_dbuf_fill_slot(ipu, next);
        /* Do not flip cur_slot on failure, or a later submit would write the
         * slot the hardware is still reading. Request a stop instead. */
        ret = im_ipu_dbuf_publish(ipu, next);
        if (ret != IM_OK) {
            ipu->needs_stop = true;
            return ret;
        }
        ipu->continuous_dbuf.current_slot = next;
        return IM_OK;
    }

    (void)hal_ipu_buffer_ready_clear(hal_ipu_get_instance(), (uint32_t)HAL_IPU_BUFFER_ALL);
    ret = hal_ipu_wait_idle(hal_ipu_get_instance(), IM_IPU_DEFAULT_TIMEOUT_MS);
    if (ret != IM_OK) {
        ipu->needs_stop = true;
        return ret;
    }
    (void)hal_ipu_irq_status_clear(hal_ipu_get_instance(),
                                   (uint32_t)(HAL_IPU_IRQ_OUT_END | HAL_IPU_IRQ_SIZE_ERR));
    ipu->completed = 0U;
    ipu->consumed  = 0U;

    memset(&addr, 0, sizeof(addr));
    addr.y_addr = (uint32_t)(uintptr_t)frame->background.y.addr;
    if (ipu->config.background.format == IM_IPU_FORMAT_NV12) {
        addr.uv_addr = (uint32_t)(uintptr_t)frame->background.uv.addr;
    }
    if ((ipu->config.mode == IM_IPU_MODE_OSD) && ipu->config.channel0.enable) {
        addr.ch0_y_addr = (uint32_t)(uintptr_t)frame->channel0.y.addr;
        if (im_ipu_format_is_planar(ipu->config.channel0.image.format)) {
            addr.ch0_uv_addr = (uint32_t)(uintptr_t)frame->channel0.uv.addr;
        }
    }

    ret = hal_ipu_update_frame(hal_ipu_get_instance(), ipu->submit_buf, &addr);
    if (ret != IM_OK) {
        ipu->needs_stop = true;
        return ret;
    }
    (void)hal_ipu_buffer_ready_set(hal_ipu_get_instance(),
                                   im_ipu_ready_mask_for_buf(ipu->submit_buf));
    ipu->submit_buf ^= 1U;
    return IM_OK;
}

static error_code_t im_ipu_stop_locked(struct im_ipu *ipu, uint32_t timeout_ms)
{
    error_code_t ret = IM_OK;

    /* Disable the double buffer before stopping so no submit refills freed slots. */
    ipu->continuous_dbuf.active = false;
    ret = hal_ipu_stop(hal_ipu_get_instance(), timeout_ms);
    (void)hal_ipu_buffer_ready_clear(hal_ipu_get_instance(), (uint32_t)HAL_IPU_BUFFER_ALL);
    (void)hal_ipu_irq_status_clear(hal_ipu_get_instance(),
                                   (uint32_t)(HAL_IPU_IRQ_OUT_END | HAL_IPU_IRQ_SIZE_ERR));
    ipu->hw_configured       = false;
    ipu->needs_stop          = false;
    ipu->in_flight           = 0U;
    ipu->completed           = 0U;
    ipu->consumed            = 0U;
    ipu->submit_buf          = 0U;
    ipu->bound_y_stride      = 0U;
    ipu->bound_uv_stride     = 0U;
    ipu->bound_ch0_y_stride  = 0U;
    ipu->bound_ch0_uv_stride = 0U;
    im_ipu_dbuf_release(ipu);
    return ret;
}

error_code_t im_ipu_init(im_ipu_t **handle_out)
{
    struct im_ipu *ipu;
    error_code_t ret;

    IM_PARAM_CHECK(handle_out != NULL);
    if (*handle_out != NULL) {
        return IM_ERR_BUSY;
    }

    ipu = &s_ipu;
    if (ipu->opened) {
        return IM_ERR_BUSY;
    }

    memset(ipu, 0, sizeof(*ipu));
    os_mutex_init(&ipu->lock);
    os_thread_waiter_init(&ipu->frame_waiter);

    ret = hal_ipu_init(hal_ipu_get_instance());
    if (ret != IM_OK) {
        goto fail;
    }

    ret = hal_ipu_irq_set_callback(hal_ipu_get_instance(), im_ipu_irq_callback, ipu);
    if (ret != IM_OK) {
        (void)hal_ipu_deinit(hal_ipu_get_instance());
        goto fail;
    }

    ret = im_ipu_irq_open();
    if (ret != IM_OK) {
        (void)hal_ipu_irq_set_callback(hal_ipu_get_instance(), NULL, NULL);
        (void)hal_ipu_deinit(hal_ipu_get_instance());
        goto fail;
    }

    ipu->opened = true;
    *handle_out = ipu;
    return IM_OK;

fail:
    os_thread_waiter_uninit(&ipu->frame_waiter);
    os_mutex_uninit(&ipu->lock);
    return ret;
}

error_code_t im_ipu_deinit(im_ipu_t **handle_out)
{
    struct im_ipu *ipu;
    error_code_t ret = IM_OK;
    error_code_t cleanup_ret;

    IM_PARAM_CHECK(handle_out != NULL);
    ipu = im_ipu_resolve(*handle_out);
    if ((ipu == NULL) || !ipu->opened) {
        *handle_out = NULL;
        return IM_OK;
    }
    os_mutex_lock(&ipu->lock);
    ret = im_ipu_stop_locked(ipu, IM_IPU_DEFAULT_TIMEOUT_MS);

    (void)sys_irq_disable((uint32_t)IRQ_IPU);
    (void)hal_ipu_irq_set_callback(hal_ipu_get_instance(), NULL, NULL);
    cleanup_ret = hal_ipu_deinit(hal_ipu_get_instance());
    (void)sys_irq_release((uint32_t)IRQ_IPU);
    if (ret == IM_OK) {
        ret = cleanup_ret;
    }
    ipu->opened = false;
    os_mutex_unlock(&ipu->lock);
    os_thread_waiter_uninit(&ipu->frame_waiter);
    os_mutex_uninit(&ipu->lock);
    *handle_out = NULL;
    return ret;
}

error_code_t im_ipu_submit_frame(im_ipu_t *handle, const im_ipu_config_t *config,
                                 const im_ipu_frame_t *frame_out)
{
    struct im_ipu *ipu;
    error_code_t ret;

    IM_PARAM_CHECK(handle != NULL);
    IM_PARAM_CHECK(config != NULL);
    IM_PARAM_CHECK(frame_out != NULL);
    ipu = im_ipu_resolve(handle);
    if (ipu == NULL) {
        return IM_ERR_NOT_READY;
    }

    ret = im_ipu_validate_config(config);
    if (ret != IM_OK) {
        return ret;
    }

    os_mutex_lock(&ipu->lock);
    if (!ipu->opened) {
        os_mutex_unlock(&ipu->lock);
        return IM_ERR_NOT_READY;
    }
    if (ipu->needs_stop) {
        os_mutex_unlock(&ipu->lock);
        return IM_ERR_NOT_READY;
    }
    /* Program the pipeline only when the fixed configuration or the output
     * description differs from what the hardware already holds. Both must stay
     * unchanged while frames are in flight; an idle instance may be re-armed. */
    if (!ipu->config_set ||
        (memcmp(&ipu->config, config, sizeof(*config)) != 0) ||
        (memcmp(&ipu->output, &frame_out->output, sizeof(frame_out->output)) != 0)) {
        if (ipu->in_flight != 0U) {
            os_mutex_unlock(&ipu->lock);
            return IM_ERR_BUSY;
        }
        ipu->config        = *config;
        ipu->output        = frame_out->output;
        ipu->config_set    = true;
        ipu->hw_configured = false;
    }
    if (ipu->in_flight >= 1U) {
        /* Double buffer: the hardware free-runs, so a submit only fills the
         * idle slot and does not occupy in_flight. This FPGA build raises no
         * per-frame OUT_END, so pacing cannot be enforced here: keep submits to
         * at most one per frame. */
        if (!((ipu->config.refresh == IM_IPU_REFRESH_CONTINUOUS) &&
              ipu->continuous_dbuf.active)) {
            os_mutex_unlock(&ipu->lock);
            return IM_ERR_BUSY;
        }
    }

    ret = im_ipu_frame_validate(ipu, frame_out);
    if (ret != IM_OK) {
        os_mutex_unlock(&ipu->lock);
        return ret;
    }
    im_ipu_frame_cache_clean(&ipu->config, frame_out);
    if (ipu->config.route == IM_IPU_ROUTE_PSRAM) {
        im_ipu_output_cache_invalidate(&ipu->config, &ipu->output);
    }
    (void)hal_ipu_irq_status_clear(hal_ipu_get_instance(),
                                   (uint32_t)(HAL_IPU_IRQ_OUT_END | HAL_IPU_IRQ_SIZE_ERR));

    if ((ipu->config.refresh == IM_IPU_REFRESH_CONTINUOUS) && ipu->hw_configured) {
        ret = im_ipu_submit_continuous(ipu, frame_out);
    } else {
        ret = im_ipu_submit_first(ipu, frame_out);
    }
    if (ret == IM_OK) {
        ipu->in_flight++;
    }
    os_mutex_unlock(&ipu->lock);
    return ret;
}

error_code_t im_ipu_wait_frame(im_ipu_t *handle, im_ipu_frame_result_t *result_out,
                               uint32_t timeout_ms)
{
    struct im_ipu *ipu;
    error_code_t ret;

    IM_PARAM_CHECK(handle != NULL);
    IM_PARAM_CHECK(result_out != NULL);
    ipu = im_ipu_resolve(handle);
    if (ipu == NULL) {
        return IM_ERR_NOT_READY;
    }

    os_mutex_lock(&ipu->lock);
    if (!ipu->opened) {
        os_mutex_unlock(&ipu->lock);
        return IM_ERR_NOT_READY;
    }
    if (ipu->needs_stop || (ipu->in_flight == 0U)) {
        os_mutex_unlock(&ipu->lock);
        return IM_ERR_NOT_READY;
    }

    ret = im_ipu_wait_completion(ipu, timeout_ms);
    if (ret == IM_OK) {
        ipu->consumed++;
        ipu->in_flight--;
        if (ipu->config.refresh == IM_IPU_REFRESH_SINGLE) {
            (void)hal_ipu_buffer_ready_clear(hal_ipu_get_instance(), im_ipu_ready_mask_for_buf(0U));
            ipu->hw_configured = false;
        }
        if (ipu->config.route == IM_IPU_ROUTE_PSRAM) {
            im_ipu_output_cache_invalidate(&ipu->config, &ipu->output);
        }
        *result_out = IM_IPU_FRAME_DONE;
    } else if (ret == IM_ERR_TIMEOUT) {
        ipu->needs_stop = true;
        *result_out     = IM_IPU_FRAME_TIMEOUT;
        ret             = IM_OK;
    } else {
        (void)hal_ipu_irq_status_clear(hal_ipu_get_instance(), (uint32_t)HAL_IPU_IRQ_SIZE_ERR);
        ipu->needs_stop = true;
        ipu->consumed++;
        ipu->in_flight--;
        *result_out = IM_IPU_FRAME_HW_ERROR;
        ret         = IM_OK;
    }
    os_mutex_unlock(&ipu->lock);
    return ret;
}

error_code_t im_ipu_process_frame(im_ipu_t *handle, const im_ipu_config_t *config,
                                  const im_ipu_frame_t *frame_out,
                                  im_ipu_frame_result_t *result_out, uint32_t timeout_ms)
{
    error_code_t ret;

    IM_PARAM_CHECK(result_out != NULL);
    ret = im_ipu_submit_frame(handle, config, frame_out);
    if (ret != IM_OK) {
        return ret;
    }
    return im_ipu_wait_frame(handle, result_out, timeout_ms);
}

error_code_t im_ipu_stop(im_ipu_t *handle, uint32_t timeout_ms)
{
    struct im_ipu *ipu;
    error_code_t ret;

    IM_PARAM_CHECK(handle != NULL);
    ipu = im_ipu_resolve(handle);
    if (ipu == NULL) {
        return IM_ERR_NOT_READY;
    }
    os_mutex_lock(&ipu->lock);
    if (!ipu->opened) {
        os_mutex_unlock(&ipu->lock);
        return IM_ERR_NOT_READY;
    }
    ret = im_ipu_stop_locked(ipu, timeout_ms);
    os_mutex_unlock(&ipu->lock);
    return ret;
}
