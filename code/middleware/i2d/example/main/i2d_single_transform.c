/**
 * @file i2d_single_transform.c
 * @brief Single-case I2D example: rotate one 1280x1280 frame 90 degrees
 *        clockwise.
 *
 * What one run does:
 *
 *     1. fill in the transform settings (resolution, format, rotation)
 *     2. ask for the exact stride and buffer size of this combination
 *     3. allocate one source frame and one destination frame
 *     4. fill the source with a deterministic test pattern
 *     5. run one blocking transform
 *     6. sample the output and compare it with the source
 *
 * Two groups of I2D functions are used:
 *
 *     im_i2d_*   open the device, run the transform, close the device
 *     hal_i2d_*  defaults and layout (stride / buffer size) for the same
 *                settings, so both frames are sized correctly
 *
 * To change resolution, format or rotation, edit only the "Tunables"
 * section; strides and buffer sizes are recomputed from it.
 *
 * Memory: this example holds two full frames at the same time, and the
 * board has about 15.8 MB of heap. The default 1280x1280 ARGB8888 frame is
 * 6.55 MB, so two frames fit. A 4K ARGB8888 frame needs about 31 MB each
 * and ends with IM_ERR_NO_MEMORY before I2D hardware is involved.
 */

#include <stdbool.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include "im_i2d.h"
#include "im_error.h"
#include "im_log.h"
#include "im_utils.h"

/*============================================================================
 * 1. Tunables (edit this section only)
 *==========================================================================*/

/* Frame size in pixels. I2D accepts 8x8 up to 3840x2160, but memory is the
 * real limit here. Width and height also have alignment rules per format:
 * NV12 and RAW8 need 8 pixels, RGB565 and YUV422 need 4, ARGB8888 needs 2. */
#define EXAMPLE_I2D_WIDTH               (1280U)
#define EXAMPLE_I2D_HEIGHT              (1280U)

/* Pixel format. Options:
 *   HAL_I2D_FORMAT_NV12      YUV420 semi-planar (this example fills and
 *                            checks the Y plane only)
 *   HAL_I2D_FORMAT_RAW8      8-bit single plane
 *   HAL_I2D_FORMAT_RGB565    16-bit packed
 *   HAL_I2D_FORMAT_ARGB8888  32-bit packed
 * The default ARGB8888 needs about 13.1 MB for two 1280x1280 frames, which
 * fits the 15.8 MB heap. */
#define EXAMPLE_I2D_FORMAT              HAL_I2D_FORMAT_ARGB8888

/* Rotation:
 *   HAL_I2D_ROTATE_90   clockwise 90 degrees (default here)
 *   HAL_I2D_ROTATE_180  180 degrees
 *   HAL_I2D_ROTATE_270  clockwise 270 degrees (= 90 counter-clockwise)
 *   HAL_I2D_ROTATE_0    no rotation
 * The direction convention matches the output check below: ROTATE_90 sends
 * the source top-left corner to the output top-right corner. */
#define EXAMPLE_I2D_ROTATE              HAL_I2D_ROTATE_90

/* Extra operations, off by default; set to true to combine with the
 * rotation. */
#define EXAMPLE_I2D_HORIZONTAL_MIRROR   (false)
#define EXAMPLE_I2D_VERTICAL_FLIP       (false)

/* Per-frame processing timeout in milliseconds. */
#define EXAMPLE_I2D_TIMEOUT_MS          (500U)

/*============================================================================
 * 2. Buffers
 *==========================================================================*/

/* Raw allocations and the aligned views into them. The raw pointers are
 * what gets freed; the aligned pointers are what the hardware sees. */
static uint8_t *s_example_i2d_src_raw;
static uint8_t *s_example_i2d_dst_raw;
static uint8_t *s_example_i2d_src_buf;
static uint8_t *s_example_i2d_dst_buf;

/* hal_i2d_layout_get() only needs the buffer fields to be set and does not
 * read the addresses, so placeholders are enough when asking for the size.
 * The real addresses are filled in once the buffers exist. */
#define EXAMPLE_I2D_LAYOUT_SRC_DUMMY ((void *)(uintptr_t)HAL_I2D_BUFFER_ALIGN)
#define EXAMPLE_I2D_LAYOUT_DST_DUMMY ((void *)(uintptr_t)(HAL_I2D_BUFFER_ALIGN * 2U))

/*============================================================================
 * 3. Memory helpers
 *==========================================================================*/

static uint8_t *example_i2d_align_ptr(uint8_t *ptr)
{
    uintptr_t addr = (uintptr_t)ptr;
    uintptr_t aligned = (addr + (HAL_I2D_BUFFER_ALIGN - 1U)) &
                        ~((uintptr_t)HAL_I2D_BUFFER_ALIGN - 1U);

    return (uint8_t *)aligned;
}

static void example_i2d_free_buffers(void)
{
    free(s_example_i2d_src_raw);
    free(s_example_i2d_dst_raw);
    s_example_i2d_src_raw = NULL;
    s_example_i2d_dst_raw = NULL;
    s_example_i2d_src_buf = NULL;
    s_example_i2d_dst_buf = NULL;
}

/* Allocate one frame plus alignment slack for each side, then align. On
 * failure both raw blocks are released, so the caller can simply return. */
static error_code_t example_i2d_alloc_buffers(uint32_t size)
{
    example_i2d_free_buffers();

    s_example_i2d_src_raw = (uint8_t *)malloc(size + HAL_I2D_BUFFER_ALIGN);
    s_example_i2d_dst_raw = (uint8_t *)malloc(size + HAL_I2D_BUFFER_ALIGN);
    if ((s_example_i2d_src_raw == NULL) || (s_example_i2d_dst_raw == NULL)) {
        example_i2d_free_buffers();
        return IM_ERR_NO_MEMORY;
    }

    s_example_i2d_src_buf = example_i2d_align_ptr(s_example_i2d_src_raw);
    s_example_i2d_dst_buf = example_i2d_align_ptr(s_example_i2d_dst_raw);
    return IM_OK;
}

/*============================================================================
 * 4. Geometry helpers (names, strides, buffer sizes)
 *==========================================================================*/

static const char *example_i2d_format_name(hal_i2d_format_t format)
{
    switch (format) {
    case HAL_I2D_FORMAT_NV12:
        return "NV12";
    case HAL_I2D_FORMAT_RAW8:
        return "RAW8";
    case HAL_I2D_FORMAT_RGB565:
        return "RGB565";
    case HAL_I2D_FORMAT_ARGB8888:
        return "ARGB8888";
    default:
        return "?";
    }
}

static const char *example_i2d_rotate_name(hal_i2d_rotate_t rotate)
{
    switch (rotate) {
    case HAL_I2D_ROTATE_0:
        return "ROTATE_0";
    case HAL_I2D_ROTATE_90:
        return "ROTATE_90";
    case HAL_I2D_ROTATE_180:
        return "ROTATE_180";
    case HAL_I2D_ROTATE_270:
        return "ROTATE_270";
    default:
        return "?";
    }
}

/* Bytes per pixel used by the sampled comparison below. NV12 is treated as
 * 1 byte per sample because only its Y plane is checked. */
static uint32_t example_i2d_bytes_per_pixel(hal_i2d_format_t format)
{
    switch (format) {
    case HAL_I2D_FORMAT_ARGB8888:
        return 4U;
    case HAL_I2D_FORMAT_RGB565:
    case HAL_I2D_FORMAT_YUV422:
        return 2U;
    default:
        return 1U;
    }
}

/* hal_i2d_layout_get() decides plane sizes and stride rules for a given
 * resolution and format. The placeholder addresses only satisfy the
 * parameter checks; the real ones are filled in later. */
static error_code_t example_i2d_frame_size_get(const hal_i2d_config_t *config,
                                               uint32_t *frame_size)
{
    hal_i2d_config_t layout_config;
    hal_i2d_layout_t layout;
    error_code_t ret;

    if ((config == NULL) || (frame_size == NULL)) {
        return IM_ERR_INVALID_PARAM;
    }

    layout_config = *config;
    layout_config.src_buf = EXAMPLE_I2D_LAYOUT_SRC_DUMMY;
    layout_config.dst_buf = EXAMPLE_I2D_LAYOUT_DST_DUMMY;
    layout_config.src_uv_buf = NULL;
    layout_config.dst_uv_buf = NULL;

    ret = hal_i2d_layout_get(&layout_config, &layout);
    if (ret != IM_OK) {
        return ret;
    }

    /* A 90/270 rotation swaps output width and height, so the source and
     * destination frames can differ in size. Allocate for the larger one. */
    *frame_size = layout.src_buffer_size > layout.dst_buffer_size ?
        layout.src_buffer_size : layout.dst_buffer_size;
    return IM_OK;
}

static uint32_t example_i2d_output_width(const hal_i2d_config_t *config)
{
    return ((config->rotate == HAL_I2D_ROTATE_90) ||
            (config->rotate == HAL_I2D_ROTATE_270)) ? config->height : config->width;
}

static uint32_t example_i2d_output_height(const hal_i2d_config_t *config)
{
    return ((config->rotate == HAL_I2D_ROTATE_90) ||
            (config->rotate == HAL_I2D_ROTATE_270)) ? config->width : config->height;
}

/*============================================================================
 * 5. Test pattern and output verification
 *==========================================================================*/

/* Fill the whole block with a deterministic gradient (this also covers the
 * NV12 UV plane). Every byte is different, so a misdirected copy shows up
 * in the sampled check below. */
static void example_i2d_fill_source(uint8_t *src, uint32_t size, uint32_t seed)
{
    uint32_t index;

    for (index = 0U; index < size; index++) {
        src[index] = (uint8_t)(seed + index + (index >> 3U));
    }
}

/* Map an output coordinate back to the source coordinate:
 * dst(x,y) = src(...), following the same order as the hardware. */
static void example_i2d_map_dst_to_src(const hal_i2d_config_t *config,
                                       uint32_t dst_x,
                                       uint32_t dst_y,
                                       uint32_t *src_x,
                                       uint32_t *src_y)
{
    uint32_t out_w = example_i2d_output_width(config);
    uint32_t out_h = example_i2d_output_height(config);
    uint32_t x = dst_x;
    uint32_t y = dst_y;

    if (config->horizontal_mirror) {
        x = out_w - 1U - x;
    }
    if (config->vertical_flip) {
        y = out_h - 1U - y;
    }

    switch (config->rotate) {
    case HAL_I2D_ROTATE_90:
        /* Clockwise 90 degrees: source top-left goes to output top-right. */
        *src_x = y;
        *src_y = config->height - 1U - x;
        break;
    case HAL_I2D_ROTATE_180:
        *src_x = config->width - 1U - x;
        *src_y = config->height - 1U - y;
        break;
    case HAL_I2D_ROTATE_270:
        *src_x = config->width - 1U - y;
        *src_y = x;
        break;
    default:
        *src_x = x;
        *src_y = y;
        break;
    }
}

/* Sampled check: 8 points per row and per column, compared byte by byte.
 * NV12 is treated as bpp=1, so only the Y plane is covered; the UV plane is
 * outside the scope of this example. */
static bool example_i2d_verify_output(const hal_i2d_config_t *config,
                                      const uint8_t *src,
                                      const uint8_t *dst)
{
    uint32_t bpp = example_i2d_bytes_per_pixel(config->format);
    uint32_t out_w = example_i2d_output_width(config);
    uint32_t out_h = example_i2d_output_height(config);
    uint32_t dst_stride = out_w * bpp;
    uint32_t src_stride = config->width * bpp;
    uint32_t step = (out_w > 8U) ? (out_w / 8U) : 1U;
    uint32_t dst_x;
    uint32_t dst_y;

    for (dst_y = 0U; dst_y < out_h; dst_y += step) {
        for (dst_x = 0U; dst_x < out_w; dst_x += step) {
            uint32_t src_x;
            uint32_t src_y;
            uint32_t src_offset;
            uint32_t dst_offset;
            uint32_t byte_index;

            example_i2d_map_dst_to_src(config, dst_x, dst_y, &src_x, &src_y);
            src_offset = (src_y * src_stride) + (src_x * bpp);
            dst_offset = (dst_y * dst_stride) + (dst_x * bpp);

            for (byte_index = 0U; byte_index < bpp; byte_index++) {
                if (dst[dst_offset + byte_index] != src[src_offset + byte_index]) {
                    IM_LOGW("I2D verify mismatch: dst=(%u,%u) src=(%u,%u) byte=%u",
                            (unsigned int)dst_x,
                            (unsigned int)dst_y,
                            (unsigned int)src_x,
                            (unsigned int)src_y,
                            (unsigned int)byte_index);
                    return false;
                }
            }
        }
    }

    return true;
}

/*============================================================================
 * 6. Running one transform
 *==========================================================================*/

/* Copy the settings and buffer addresses from the layout config into the
 * transform description that im_i2d_process() takes. */
static void example_i2d_transform_from_config(const hal_i2d_config_t *config,
                                              im_i2d_transform_t *transform)
{
    im_i2d_transform_default(transform);
    transform->src.y = config->src_buf;
    transform->src.uv = config->src_uv_buf;
    transform->src.stride_y = config->src_stride_y;
    transform->src.stride_uv = config->src_stride_uv;
    transform->dst.y = config->dst_buf;
    transform->dst.uv = config->dst_uv_buf;
    transform->dst.stride_y = config->dst_stride_y;
    transform->dst.stride_uv = config->dst_stride_uv;
    transform->width = config->width;
    transform->height = config->height;
    transform->format = (im_i2d_format_t)config->format;
    transform->rotate = (im_i2d_rotate_t)config->rotate;
    transform->horizontal_mirror = config->horizontal_mirror;
    transform->vertical_flip = config->vertical_flip;
}

/* Run one transform with the settings from the Tunables section. */
static error_code_t example_i2d_run_single(im_i2d_t *dev, bool *verify_failed)
{
    hal_i2d_config_t config;
    im_i2d_transform_t transform;
    error_code_t ret;
    uint32_t frame_size;
    uint32_t out_w;
    uint32_t out_h;

    if (verify_failed == NULL) {
        return IM_ERR_INVALID_PARAM;
    }
    *verify_failed = false;

    /* ---- 1. Start from the default settings, apply the tunables ------- */
    ret = hal_i2d_config_default(&config);
    if (ret != IM_OK) {
        return ret;
    }

    config.width = EXAMPLE_I2D_WIDTH;
    config.height = EXAMPLE_I2D_HEIGHT;
    config.format = EXAMPLE_I2D_FORMAT;
    config.rotate = EXAMPLE_I2D_ROTATE;
    config.horizontal_mirror = EXAMPLE_I2D_HORIZONTAL_MIRROR;
    config.vertical_flip = EXAMPLE_I2D_VERTICAL_FLIP;

    out_w = example_i2d_output_width(&config);
    out_h = example_i2d_output_height(&config);

    /* ---- 2. Ask for the frame size of these settings ------------------ */
    ret = example_i2d_frame_size_get(&config, &frame_size);
    if (ret != IM_OK) {
        return ret;
    }

    /* ---- 3. Report what is about to run ------------------------------- */
    IM_LOGI("I2D example: %ux%u %s %s mirror=%u flip=%u -> %ux%u, "
            "frame=%u B x2",
            (unsigned int)config.width,
            (unsigned int)config.height,
            example_i2d_format_name(config.format),
            example_i2d_rotate_name(config.rotate),
            (unsigned int)config.horizontal_mirror,
            (unsigned int)config.vertical_flip,
            (unsigned int)out_w,
            (unsigned int)out_h,
            (unsigned int)frame_size);

    /* ---- 4. Allocate two aligned frames ------------------------------- */
    ret = example_i2d_alloc_buffers(frame_size);
    if (ret != IM_OK) {
        IM_LOGE("I2D example: alloc %u B x2 failed, ret=%d",
                (unsigned int)frame_size, (int)ret);
        return ret;
    }

    /* ---- 5. Fill the source pattern, mark the destination ------------- */
    example_i2d_fill_source(s_example_i2d_src_buf, frame_size,
                            (uint32_t)config.format + config.width);
    (void)memset(s_example_i2d_dst_buf, 0xA5, frame_size);

    config.src_buf = s_example_i2d_src_buf;
    config.dst_buf = s_example_i2d_dst_buf;

    /* ---- 6. Run one blocking transform -------------------------------- */
    example_i2d_transform_from_config(&config, &transform);
    ret = im_i2d_process(dev, &transform, EXAMPLE_I2D_TIMEOUT_MS);
    if (ret != IM_OK) {
        IM_LOGE("I2D example: process failed, ret=%d", (int)ret);
        return ret;
    }

    /* ---- 7. Sample-check the output ----------------------------------- */
    if (!example_i2d_verify_output(&config, s_example_i2d_src_buf, s_example_i2d_dst_buf)) {
        *verify_failed = true;
    }

    IM_LOGI("I2D example done: verify=%s",
            (*verify_failed) ? "MISMATCH" : "OK");
    return IM_OK;
}

/*============================================================================
 * 7. Entry point (device lifecycle)
 *==========================================================================*/

/**
 * @brief Run the rotation once (configuration in the Tunables section).
 *
 * This is what main.c calls; everything else in this file is internal.
 */
error_code_t i2d_single_transform_run(void)
{
    im_i2d_config_t dev_config;
    im_i2d_t *dev = NULL;
    error_code_t ret;
    bool i2d_inited = false;
    bool verify_failed = false;

    im_i2d_config_struct_init(&dev_config);
    ret = im_i2d_init(&dev, &dev_config);
    if (ret != IM_OK) {
        IM_LOGE("I2D example: init failed, ret=%d", (int)ret);
        goto cleanup;
    }
    i2d_inited = true;

    ret = example_i2d_run_single(dev, &verify_failed);
    if ((ret == IM_OK) && verify_failed) {
        /* The hardware finished but the sampled comparison did not match:
         * keep the success code and let the MISMATCH log speak. */
        IM_LOGW("I2D example: output verify mismatch");
    }

cleanup:
    /* Release in reverse order: frames first, then the device. */
    example_i2d_free_buffers();
    if (i2d_inited) {
        (void)im_i2d_deinit(dev);
    }
    if (ret == IM_OK) {
        IM_LOGI("I2D example finished");
    }
    return ret;
}
