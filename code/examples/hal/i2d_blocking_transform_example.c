/**
 * @file i2d_blocking_transform_example.c
 * @brief I2D HAL example: rotate one 1280x1280 frame 90 degrees clockwise
 *        and wait for the result in the calling task.
 *
 * One combination only: allocate two full frames -> fill the source with a
 * test pattern -> hal_i2d_start() -> wait for FRAME_DONE -> sample-check
 * the output -> release. To change resolution, format or rotation, edit
 * only the "Tunables" section; the frame size is recomputed by
 * hal_i2d_layout_get().
 *
 * The HAL leaves two things to the caller, and this example shows both:
 *   1. Cache maintenance: the caller cleans the source and manages the
 *      destination around the transfer.
 *   2. Interrupt handling: the HAL does not register the SoC interrupt,
 *      so the wait loop calls hal_i2d_irq_handler() itself. That call
 *      reads and clears the hardware status and updates the HAL state,
 *      which is exactly what the interrupt handler does. In an
 *      application, call it from the I2D interrupt handler instead.
 *
 * YUV422: chroma is shared by pixel pairs, so a byte-by-byte comparison is
 * not reliable after rotation or mirroring. With this format the example
 * fills YUYV (each Y unique, U/V fixed) and checks only the Y samples;
 * other formats are compared byte by byte.
 *
 * Memory: this example holds two full frames at the same time and the board
 * has about 15.8 MB of heap. The default 1280x1280 ARGB8888 frame is
 * 6.55 MB, so two frames fit. A 4K ARGB8888 frame needs about 31 MB each
 * and ends with IM_ERR_NO_MEMORY before any hardware is involved.
 */

#include <stdbool.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include "hal_i2d.h"
#include "im_cache.h"
#include "im_log.h"
#include "im_time.h"

/*=======================================================
 * Tunables (edit this section only)
 *=====================================================*/

/* Frame size in pixels. I2D accepts 8x8 up to 3840x2160, but memory is the
 * real limit here. Alignment per format: NV12 and RAW8 need 8 pixels,
 * RGB565 and YUV422 need 4, ARGB8888 needs 2. */
#define EXAMPLE_I2D_WIDTH               (1280U)
#define EXAMPLE_I2D_HEIGHT              (1280U)

/* Pixel format. Options:
 *   HAL_I2D_FORMAT_NV12      YUV420 semi-planar (this example fills and
 *                            checks the Y plane only)
 *   HAL_I2D_FORMAT_RAW8      8-bit single plane
 *   HAL_I2D_FORMAT_RGB565    16-bit packed
 *   HAL_I2D_FORMAT_ARGB8888  32-bit packed
 *   HAL_I2D_FORMAT_YUV422    YUYV packed (filled and checked per the
 *                            YUV422 rule in the file header)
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

/* Per-frame wait timeout in milliseconds. */
#define EXAMPLE_I2D_TIMEOUT_MS          (500U)

/*=======================================================
 * Buffers
 *=====================================================*/

static uint8_t *s_example_i2d_src_raw;
static uint8_t *s_example_i2d_dst_raw;
static uint8_t *s_example_i2d_src_buf;
static uint8_t *s_example_i2d_dst_buf;

/* hal_i2d_layout_get() only needs the buffer fields to be set and does not
 * read the addresses, so placeholders are enough. */
#define EXAMPLE_I2D_LAYOUT_SRC_DUMMY ((void *)(uintptr_t)HAL_I2D_BUFFER_ALIGN)
#define EXAMPLE_I2D_LAYOUT_DST_DUMMY ((void *)(uintptr_t)(HAL_I2D_BUFFER_ALIGN * 2U))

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

static error_code_t example_i2d_alloc_buffers(uint32_t size)
{
    example_i2d_free_buffers();

    /* Request one extra alignment block and align upwards, so both
     * hardware addresses are 64-byte aligned. */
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

/*=======================================================
 * Configuration and geometry
 *=====================================================*/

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
    case HAL_I2D_FORMAT_YUV422:
        return "YUV422";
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

static error_code_t example_i2d_frame_size_get(const hal_i2d_config_t *config,
                                               uint32_t *frame_size)
{
    hal_i2d_config_t layout_config;
    hal_i2d_layout_t layout;
    error_code_t ret;

    if ((config == NULL) || (frame_size == NULL)) {
        return IM_ERR_INVALID_PARAM;
    }

    /* hal_i2d_layout_get() decides plane sizes and stride rules. The
     * placeholder addresses only satisfy the parameter checks; the real
     * ones are filled into config later. */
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

/*=======================================================
 * Test pattern and output check
 *=====================================================*/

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

/* Y for YUV422: deterministic per coordinate and capped at 0xEF, so it
 * never collides with the fixed U/V values (0x55/0xAA). */
static uint8_t example_i2d_yuv422_y_value(uint32_t x, uint32_t y)
{
    return (uint8_t)(0x10U + (((x * 17U) ^ (y * 29U) ^ (x >> 1U) ^ (y >> 2U)) & 0xDFU));
}

/* Fill as YUYV macro pixels: each pair of horizontal pixels shares one U/V
 * pair. Because chroma is shared, Y is made unique per pixel and U/V
 * fixed, and only Y is checked. */
static error_code_t example_i2d_fill_yuv422(const hal_i2d_config_t *config)
{
    uint32_t x;
    uint32_t y;
    uint32_t offset;

    if (config == NULL) {
        return IM_ERR_INVALID_PARAM;
    }
    if ((config->width % 2U) != 0U) {
        return IM_ERR_INVALID_PARAM;
    }

    for (y = 0U; y < config->height; y++) {
        for (x = 0U; x < config->width; x += 2U) {
            offset = ((y * config->width) + x) * 2U;
            s_example_i2d_src_buf[offset + 0U] = example_i2d_yuv422_y_value(x, y);
            s_example_i2d_src_buf[offset + 1U] = 0x55U; /* U of this pixel pair. */
            s_example_i2d_src_buf[offset + 2U] = example_i2d_yuv422_y_value(x + 1U, y);
            s_example_i2d_src_buf[offset + 3U] = 0xAAU; /* V of this pixel pair. */
        }
    }

    return IM_OK;
}

/* Map an output coordinate back to its source coordinate:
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
 * NV12 uses bpp = 1, so only the Y plane is covered. */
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
                    IM_LOGW("I2D HAL verify mismatch: dst=(%u,%u) src=(%u,%u) byte=%u",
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

/* YUV422 checks Y only: the output is YUYV packed, so the Y of pixel x is
 * at byte 2x. If the real packing were different (for example UYVY), even
 * ROTATE_0 would mismatch; confirm the packing before suspecting the
 * transfer. */
static bool example_i2d_verify_yuv422_luma(const hal_i2d_config_t *config,
                                           const uint8_t *dst)
{
    uint32_t out_w = example_i2d_output_width(config);
    uint32_t out_h = example_i2d_output_height(config);
    uint32_t dst_stride = out_w * 2U;
    uint32_t step_x = (out_w > 8U) ? (out_w / 8U) : 1U;
    uint32_t step_y = (out_h > 8U) ? (out_h / 8U) : 1U;
    uint32_t dst_x;
    uint32_t dst_y;

    for (dst_y = 0U; dst_y < out_h; dst_y += step_y) {
        for (dst_x = 0U; dst_x < out_w; dst_x += step_x) {
            uint32_t src_x;
            uint32_t src_y;
            uint8_t expected;
            uint8_t actual;

            example_i2d_map_dst_to_src(config, dst_x, dst_y, &src_x, &src_y);
            expected = example_i2d_yuv422_y_value(src_x, src_y);
            actual = dst[(dst_y * dst_stride) + (dst_x * 2U)];

            if (actual != expected) {
                IM_LOGW("I2D HAL YUV422 luma mismatch: dst=(%u,%u) src=(%u,%u) "
                        "got=0x%02x exp=0x%02x",
                        (unsigned int)dst_x,
                        (unsigned int)dst_y,
                        (unsigned int)src_x,
                        (unsigned int)src_y,
                        (unsigned int)actual,
                        (unsigned int)expected);
                return false;
            }
        }
    }

    return true;
}

/* Pick the check by format: YUV422 compares Y only, other formats byte by
 * byte. */
static bool example_i2d_verify(const hal_i2d_config_t *config,
                               const uint8_t *src,
                               const uint8_t *dst)
{
    if (config->format == HAL_I2D_FORMAT_YUV422) {
        (void)src;
        return example_i2d_verify_yuv422_luma(config, dst);
    }
    return example_i2d_verify_output(config, src, dst);
}

/*=======================================================
 * Blocking wait
 *=====================================================*/

/**
 * @brief Poll until one frame is done.
 *
 * The HAL does not register the SoC interrupt, so this loop keeps calling
 * hal_i2d_irq_handler(): it reads and clears the hardware status and
 * updates the HAL state, exactly as an interrupt handler would. IRQ_STATE
 * latches bits regardless of the SoC interrupt enable, so polling still
 * sees FRAME_DONE.
 *
 * @return IM_OK when done; IM_ERR_TIMEOUT on timeout; IM_ERR_HARDWARE on a
 *         hardware error.
 */
static error_code_t example_i2d_wait_done(hal_i2d_handle_t *hi2d, uint32_t timeout_ms)
{
    uint32_t start_ms = sys_time_get_ms();

    for (;;) {
        hal_i2d_state_t state = HAL_I2D_STATE_RESET;

        /* Read and acknowledge the events that are currently pending. */
        hal_i2d_irq_handler(hi2d);
        (void)hal_i2d_state_get(hi2d, &state);

        if (state == HAL_I2D_STATE_READY) {
            return IM_OK;
        }
        if (state == HAL_I2D_STATE_TIMEOUT) {
            return IM_ERR_TIMEOUT;
        }
        if (state == HAL_I2D_STATE_ERROR) {
            return IM_ERR_HARDWARE;
        }
        if ((uint32_t)(sys_time_get_ms() - start_ms) >= timeout_ms) {
            return IM_ERR_TIMEOUT;
        }

        sys_time_delay_us(100U);
    }
}

/*=======================================================
 * Running one transform
 *=====================================================*/

static error_code_t example_i2d_run_single(hal_i2d_handle_t *hi2d, bool *verify_failed)
{
    hal_i2d_config_t config;
    error_code_t ret;
    uint32_t frame_size;
    uint32_t out_w;
    uint32_t out_h;
    hal_i2d_state_t state;
    uint32_t error;

    if (verify_failed == NULL) {
        return IM_ERR_INVALID_PARAM;
    }
    *verify_failed = false;

    ret = hal_i2d_config_default(&config);
    if (ret != IM_OK) {
        return ret;
    }

    /* These are the settings from the Tunables section; edit the macros,
     * not the flow below. */
    config.width = EXAMPLE_I2D_WIDTH;
    config.height = EXAMPLE_I2D_HEIGHT;
    config.format = EXAMPLE_I2D_FORMAT;
    config.rotate = EXAMPLE_I2D_ROTATE;
    config.horizontal_mirror = EXAMPLE_I2D_HORIZONTAL_MIRROR;
    config.vertical_flip = EXAMPLE_I2D_VERTICAL_FLIP;

    out_w = example_i2d_output_width(&config);
    out_h = example_i2d_output_height(&config);

    ret = example_i2d_frame_size_get(&config, &frame_size);
    if (ret != IM_OK) {
        return ret;
    }

    IM_LOGI("I2D HAL single case: %ux%u %s %s mirror=%u flip=%u -> %ux%u, "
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

    ret = example_i2d_alloc_buffers(frame_size);
    if (ret != IM_OK) {
        IM_LOGE("I2D HAL single case: alloc %u B x2 failed, ret=%d",
                (unsigned int)frame_size, (int)ret);
        return ret;
    }

    if (config.format == HAL_I2D_FORMAT_YUV422) {
        ret = example_i2d_fill_yuv422(&config);
        if (ret != IM_OK) {
            IM_LOGE("I2D HAL single case: YUV422 fill failed, ret=%d", (int)ret);
            return ret;
        }
    } else {
        example_i2d_fill_source(s_example_i2d_src_buf, frame_size,
                                (uint32_t)config.format + config.width);
    }
    (void)memset(s_example_i2d_dst_buf, 0xA5, frame_size);

    config.src_buf = s_example_i2d_src_buf;
    config.dst_buf = s_example_i2d_dst_buf;

    /* hal_i2d_start() does not maintain the cache, so the caller does:
     * clean the source to memory; for the destination, clean and invalidate
     * before the transfer so dirty CPU lines cannot overwrite what the
     * hardware writes, and invalidate again afterwards so the CPU reads the
     * hardware result. */
    sys_cache_data_clean_by_addr(config.src_buf, frame_size);
    sys_cache_data_clean_invalidate_by_addr(config.dst_buf, frame_size);

    ret = hal_i2d_start(hi2d, &config);
    if (ret != IM_OK) {
        IM_LOGE("I2D HAL single case: start failed, ret=%d", (int)ret);
        return ret;
    }

    ret = example_i2d_wait_done(hi2d, EXAMPLE_I2D_TIMEOUT_MS);
    if (ret != IM_OK) {
        state = HAL_I2D_STATE_RESET;
        (void)hal_i2d_state_get(hi2d, &state);
        error = hal_i2d_error_get(hi2d);
        IM_LOGE("I2D HAL single case: wait failed, ret=%d state=%u err=0x%x",
                (int)ret, (unsigned int)state, (unsigned int)error);
        return ret;
    }

    sys_cache_data_invalidate_by_addr(config.dst_buf, frame_size);

    if (!example_i2d_verify(&config, s_example_i2d_src_buf, s_example_i2d_dst_buf)) {
        *verify_failed = true;
    }

    IM_LOGI("I2D HAL single case done: verify=%s",
            (*verify_failed) ? "MISMATCH" : "OK");
    return IM_OK;
}

/**
 * @brief Run the default rotation once (1280x1280, clockwise 90; settings
 *        are the macros in the file header).
 */
error_code_t example_i2d_blocking_transform_run(void)
{
    hal_i2d_handle_t hi2d;
    hal_i2d_init_config_t init;
    error_code_t ret;
    bool i2d_inited = false;
    bool verify_failed = false;

    (void)memset(&hi2d, 0, sizeof(hi2d));

    ret = hal_i2d_init_config_default(&init);
    if (ret != IM_OK) {
        IM_LOGE("I2D HAL example: init config failed, ret=%d", (int)ret);
        return ret;
    }
    init.instance = I2D;

    ret = hal_i2d_init(&hi2d, &init);
    if (ret != IM_OK) {
        IM_LOGE("I2D HAL example: init failed, ret=%d", (int)ret);
        return ret;
    }
    i2d_inited = true;

    ret = example_i2d_run_single(&hi2d, &verify_failed);
    if ((ret == IM_OK) && verify_failed) {
        /* The hardware finished but the sampled comparison did not match:
         * keep the success code and let the MISMATCH log report it. */
        IM_LOGW("I2D HAL example: output verify mismatch");
    }

    example_i2d_free_buffers();
    if (i2d_inited) {
        (void)hal_i2d_stop(&hi2d);
        (void)hal_i2d_deinit(&hi2d);
    }
    if (ret == IM_OK) {
        IM_LOGI("I2D HAL blocking transform example finished");
    }
    return ret;
}
