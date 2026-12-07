/**
 * @file i2d_ll_example.c
 * @brief I2D low-level (LL) example: rotate one 1280x1280 ARGB8888 frame
 *        90 degrees clockwise.
 *
 * This example writes the I2D registers directly through ll_i2d_*:
 * allocate two full frames, fill the source with a test pattern, start the
 * block, poll IRQ_STATE for FRAME_DONE, sample-check the output, release.
 * To change resolution, format or rotation, edit only the "Tunables"
 * section below.
 *
 * Driving the registers directly means the example does four things that
 * a driver would normally take care of:
 *
 *   1. Geometry: there is no layout helper, so strides, plane sizes, the
 *      rotated output size and the NV12 UV address are computed in
 *      example_i2d_layout_build() from the format and rotation.
 *   2. Waiting: IRQ_STATE is polled for FRAME_DONE / TIMEOUT / OUTSTANDING
 *      instead of registering an interrupt. IRQ_STATE latches events even
 *      when the SoC interrupt line is not enabled.
 *   3. Start order: configure MODE / size / addresses / strides, write
 *      shd_ctrl = UPDATE_ALL so the shadow registers take effect, clear
 *      the interrupt state, run SAFE_RST to clear internal state, then
 *      START. UPDATE_ALL is required or the block keeps the previous mode,
 *      size and addresses; SAFE_RST clears state left by an earlier run.
 *   4. Cache: the I2D block does not keep the CPU cache coherent, so the
 *      caller maintains it around the transfer (the run function shows
 *      how).
 *
 * Two clocks must be enabled before touching registers:
 *   - the I2D bus clock gate in CPM/AON (HPCLKGR1 bit8); it is owned by
 *     AON, so it is opened through ll_aon_*;
 *   - the I2D module clock gate, through ll_i2d_enable_clock_gate().
 *
 * YUV422: chroma is shared by pixel pairs, so a byte-by-byte comparison is
 * not reliable after rotation or mirroring. With this format the example
 * fills YUYV (each Y unique, U/V fixed) and checks only the Y samples.
 * NV12 likewise checks the Y plane only.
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

#include "im_cache.h"
#include "im_log.h"
#include "im_time.h"
#include "ll_aon.h"
#include "ll_i2d.h"

/*=======================================================
 * Tunables (edit this section only)
 *=====================================================*/

/* Frame size in pixels. I2D accepts 8x8 up to 3840x2160, but memory is the
 * real limit here. Alignment per format: NV12 and RAW8 need 8 pixels,
 * RGB565 and YUV422 need 4, ARGB8888 needs 2. */
#define EXAMPLE_I2D_WIDTH               (1280U)
#define EXAMPLE_I2D_HEIGHT              (1280U)

/* Pixel format (the data_type encoding written to the MODE register):
 *   I2D_MODE_DATA_TYPE_NV12       YUV420 semi-planar (only the Y plane is
 *                                 filled and checked here)
 *   I2D_MODE_DATA_TYPE_RAW8       8-bit single plane
 *   I2D_MODE_DATA_TYPE_RGB565     16-bit packed
 *   I2D_MODE_DATA_TYPE_ARGB8888   32-bit packed
 *   I2D_MODE_DATA_TYPE_YUV422     YUYV packed (filled and checked per the
 *                                 YUV422 rule in the file header) */
#define EXAMPLE_I2D_DATA_TYPE           I2D_MODE_DATA_TYPE_ARGB8888

/* Rotation (the rotate_mode encoding written to the MODE register):
 *   I2D_MODE_ROTATE_90   clockwise 90 degrees (default; the source
 *                        top-left corner goes to the output top-right)
 *   I2D_MODE_ROTATE_180  180 degrees
 *   I2D_MODE_ROTATE_270  clockwise 270 degrees (= 90 counter-clockwise)
 *   I2D_MODE_ROTATE_0    no rotation */
#define EXAMPLE_I2D_ROTATE              I2D_MODE_ROTATE_90

/* Extra operations, off by default; set to true to combine with the
 * rotation. */
#define EXAMPLE_I2D_HORIZONTAL_MIRROR   (false)
#define EXAMPLE_I2D_VERTICAL_FLIP       (false)

/* Wait timeout for one frame in milliseconds, and the AXI read outstanding
 * limit (the hardware does not accept 0). */
#define EXAMPLE_I2D_TIMEOUT_MS          (500U)
#define EXAMPLE_I2D_OUTSTANDING_LIMIT   I2D_OUTSTANDING_LIMIT_DEFAULT

/* I2D buffer alignment: the hardware requires 64 bytes. */
#define EXAMPLE_I2D_BUFFER_ALIGN        (64U)

/*=======================================================
 * Register bits and small helpers
 *=====================================================*/

#define EXAMPLE_I2D_IRQ_ALL_MASK        (I2D_IRQ_FRAME_DONE_MASK | \
                                         I2D_IRQ_TIMEOUT_MASK |    \
                                         I2D_IRQ_OUTSTANDING_MASK)
/* Only FRAME_DONE and TIMEOUT are enabled (OUTSTANDING is masked).
 * IRQ_STATE can latch masked bits too, so the polling code ANDs the status
 * with the enabled mask before using it. */
#define EXAMPLE_I2D_IRQ_ENABLED_MASK    (I2D_IRQ_FRAME_DONE_MASK | \
                                         I2D_IRQ_TIMEOUT_MASK)

#define EXAMPLE_I2D_MIN_WIDTH           (8U)
#define EXAMPLE_I2D_MIN_HEIGHT          (8U)
#define EXAMPLE_I2D_MAX_WIDTH           (3840U)
#define EXAMPLE_I2D_MAX_HEIGHT          (2160U)

static uint8_t *s_example_i2d_src_raw;
static uint8_t *s_example_i2d_dst_raw;
static uint8_t *s_example_i2d_src_buf;
static uint8_t *s_example_i2d_dst_buf;

static uint8_t *example_i2d_align_ptr(uint8_t *ptr)
{
    uintptr_t addr = (uintptr_t)ptr;
    uintptr_t aligned = (addr + (EXAMPLE_I2D_BUFFER_ALIGN - 1U)) &
                        ~((uintptr_t)EXAMPLE_I2D_BUFFER_ALIGN - 1U);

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
    s_example_i2d_src_raw = (uint8_t *)malloc(size + EXAMPLE_I2D_BUFFER_ALIGN);
    s_example_i2d_dst_raw = (uint8_t *)malloc(size + EXAMPLE_I2D_BUFFER_ALIGN);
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

typedef struct {
    uint32_t src_y_addr;
    uint32_t src_uv_addr;
    uint32_t dst_y_addr;
    uint32_t dst_uv_addr;
    uint32_t src_y_stride;
    uint32_t src_uv_stride;
    uint32_t dst_y_stride;
    uint32_t dst_uv_stride;
    uint32_t src_buffer_size;
    uint32_t dst_buffer_size;
    uint32_t output_width;
    uint32_t output_height;
    uint32_t bpp;
} example_i2d_layout_t;

static const char *example_i2d_data_type_name(uint32_t data_type)
{
    switch (data_type) {
    case I2D_MODE_DATA_TYPE_NV12:
        return "NV12";
    case I2D_MODE_DATA_TYPE_RAW8:
        return "RAW8";
    case I2D_MODE_DATA_TYPE_RGB565:
        return "RGB565";
    case I2D_MODE_DATA_TYPE_ARGB8888:
        return "ARGB8888";
    case I2D_MODE_DATA_TYPE_YUV422:
        return "YUV422";
    default:
        return "?";
    }
}

static const char *example_i2d_rotate_name(uint32_t rotate)
{
    switch (rotate) {
    case I2D_MODE_ROTATE_0:
        return "ROTATE_0";
    case I2D_MODE_ROTATE_90:
        return "ROTATE_90";
    case I2D_MODE_ROTATE_180:
        return "ROTATE_180";
    case I2D_MODE_ROTATE_270:
        return "ROTATE_270";
    default:
        return "?";
    }
}

static uint32_t example_i2d_bytes_per_pixel(uint32_t data_type)
{
    switch (data_type) {
    case I2D_MODE_DATA_TYPE_ARGB8888:
        return 4U;
    case I2D_MODE_DATA_TYPE_RGB565:
    case I2D_MODE_DATA_TYPE_YUV422:
        return 2U;
    default:
        return 1U;
    }
}

static uint32_t example_i2d_required_alignment(uint32_t data_type)
{
    switch (data_type) {
    case I2D_MODE_DATA_TYPE_ARGB8888:
        return 2U;
    case I2D_MODE_DATA_TYPE_RGB565:
    case I2D_MODE_DATA_TYPE_YUV422:
        return 4U;
    default:
        return 8U;
    }
}

static bool example_i2d_is_rotated(uint32_t rotate)
{
    return (rotate == I2D_MODE_ROTATE_90) || (rotate == I2D_MODE_ROTATE_270);
}

static uint32_t example_i2d_align_up(uint32_t value, uint32_t align)
{
    return (value + (align - 1U)) & ~(align - 1U);
}

/**
 * @brief Compute the addresses, strides and buffer sizes of one frame.
 *
 * For formats other than NV12 the UV address and UV stride stay 0 (the
 * hardware ignores both registers). For NV12 the UV plane follows the Y
 * plane, the Y plane is padded to a multiple of 16 rows, and the UV stride
 * equals the width (the output width after rotation).
 */
static error_code_t example_i2d_layout_build(example_i2d_layout_t *layout)
{
    uint32_t width = EXAMPLE_I2D_WIDTH;
    uint32_t height = EXAMPLE_I2D_HEIGHT;
    uint32_t alignment;
    uint32_t src_y_rows;
    uint32_t dst_y_rows;
    uint32_t out_w;
    uint32_t out_h;
    uint32_t bpp;
    bool is_nv12;
    uintptr_t src_addr;
    uintptr_t dst_addr;

    if (layout == NULL) {
        return IM_ERR_INVALID_PARAM;
    }

    if ((width < EXAMPLE_I2D_MIN_WIDTH) || (width > EXAMPLE_I2D_MAX_WIDTH) ||
        (height < EXAMPLE_I2D_MIN_HEIGHT) || (height > EXAMPLE_I2D_MAX_HEIGHT)) {
        return IM_ERR_INVALID_PARAM;
    }
    alignment = example_i2d_required_alignment(EXAMPLE_I2D_DATA_TYPE);
    if (((width % alignment) != 0U) || ((height % alignment) != 0U)) {
        return IM_ERR_INVALID_PARAM;
    }

    (void)memset(layout, 0, sizeof(*layout));

    bpp = example_i2d_bytes_per_pixel(EXAMPLE_I2D_DATA_TYPE);
    is_nv12 = EXAMPLE_I2D_DATA_TYPE == I2D_MODE_DATA_TYPE_NV12;
    out_w = example_i2d_is_rotated(EXAMPLE_I2D_ROTATE) ? height : width;
    out_h = example_i2d_is_rotated(EXAMPLE_I2D_ROTATE) ? width : height;

    src_y_rows = is_nv12 ? example_i2d_align_up(height, 16U) : height;
    dst_y_rows = is_nv12 ? example_i2d_align_up(out_h, 16U) : out_h;

    src_addr = (uintptr_t)s_example_i2d_src_buf;
    dst_addr = (uintptr_t)s_example_i2d_dst_buf;

    layout->bpp = bpp;
    layout->output_width = out_w;
    layout->output_height = out_h;
    layout->src_y_stride = width * bpp;
    layout->dst_y_stride = out_w * bpp;
    layout->src_uv_stride = is_nv12 ? width : 0U;
    layout->dst_uv_stride = is_nv12 ? out_w : 0U;
    layout->src_y_addr = (uint32_t)src_addr;
    layout->dst_y_addr = (uint32_t)dst_addr;
    /* Y plane size = stride * padded rows; the UV plane follows it. */
    layout->src_buffer_size = layout->src_y_stride * src_y_rows;
    layout->dst_buffer_size = layout->dst_y_stride * dst_y_rows;
    if (is_nv12) {
        layout->src_uv_addr = (uint32_t)(src_addr + layout->src_buffer_size);
        layout->dst_uv_addr = (uint32_t)(dst_addr + layout->dst_buffer_size);
        layout->src_buffer_size += layout->src_uv_stride * (height / 2U);
        layout->dst_buffer_size += layout->dst_uv_stride * (out_h / 2U);
    }

    /* The I2D stride registers are 16 bits wide. */
    if ((layout->src_y_stride > I2D_STRIDE_MASK) ||
        (layout->dst_y_stride > I2D_STRIDE_MASK)) {
        return IM_ERR_INVALID_PARAM;
    }
    return IM_OK;
}

/*=======================================================
 * Test pattern and output check
 *=====================================================*/

static void example_i2d_fill_source(uint8_t *src, uint32_t size, uint32_t seed)
{
    uint32_t index;

    for (index = 0U; index < size; index++) {
        src[index] = (uint8_t)(seed + index + (index >> 3U));
    }
}

/* Y for YUV422: deterministic per coordinate and capped at 0xEF, so it
 * never collides with the fixed U/V values. */
static uint8_t example_i2d_yuv422_y_value(uint32_t x, uint32_t y)
{
    return (uint8_t)(0x10U + (((x * 17U) ^ (y * 29U) ^ (x >> 1U) ^ (y >> 2U)) & 0xDFU));
}

/* Fill as YUYV macro pixels: each pair of horizontal pixels shares one U/V
 * pair (fixed at 0x55/0xAA). */
static error_code_t example_i2d_fill_yuv422(const example_i2d_layout_t *layout)
{
    uint32_t x;
    uint32_t y;
    uint32_t offset;

    if ((layout == NULL) || ((EXAMPLE_I2D_WIDTH % 2U) != 0U)) {
        return IM_ERR_INVALID_PARAM;
    }

    for (y = 0U; y < EXAMPLE_I2D_HEIGHT; y++) {
        for (x = 0U; x < EXAMPLE_I2D_WIDTH; x += 2U) {
            offset = (y * layout->src_y_stride) + (x * 2U);
            s_example_i2d_src_buf[offset + 0U] = example_i2d_yuv422_y_value(x, y);
            s_example_i2d_src_buf[offset + 1U] = 0x55U; /* U of this pixel pair. */
            s_example_i2d_src_buf[offset + 2U] = example_i2d_yuv422_y_value(x + 1U, y);
            s_example_i2d_src_buf[offset + 3U] = 0xAAU; /* V of this pixel pair. */
        }
    }

    return IM_OK;
}

/* Map an output coordinate back to its source coordinate:
 * dst(x,y) = src(...), following the same convention as the hardware. */
static void example_i2d_map_dst_to_src(uint32_t dst_x,
                                       uint32_t dst_y,
                                       uint32_t *src_x,
                                       uint32_t *src_y)
{
    uint32_t out_w = example_i2d_is_rotated(EXAMPLE_I2D_ROTATE) ?
        EXAMPLE_I2D_HEIGHT : EXAMPLE_I2D_WIDTH;
    uint32_t out_h = example_i2d_is_rotated(EXAMPLE_I2D_ROTATE) ?
        EXAMPLE_I2D_WIDTH : EXAMPLE_I2D_HEIGHT;
    uint32_t x = dst_x;
    uint32_t y = dst_y;

    if (EXAMPLE_I2D_HORIZONTAL_MIRROR) {
        x = out_w - 1U - x;
    }
    if (EXAMPLE_I2D_VERTICAL_FLIP) {
        y = out_h - 1U - y;
    }

    switch (EXAMPLE_I2D_ROTATE) {
    case I2D_MODE_ROTATE_90:
        /* Clockwise 90 degrees: source top-left goes to output top-right. */
        *src_x = y;
        *src_y = EXAMPLE_I2D_HEIGHT - 1U - x;
        break;
    case I2D_MODE_ROTATE_180:
        *src_x = EXAMPLE_I2D_WIDTH - 1U - x;
        *src_y = EXAMPLE_I2D_HEIGHT - 1U - y;
        break;
    case I2D_MODE_ROTATE_270:
        *src_x = EXAMPLE_I2D_WIDTH - 1U - y;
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
static bool example_i2d_verify_output(const example_i2d_layout_t *layout)
{
    uint32_t bpp = layout->bpp;
    uint32_t out_w = layout->output_width;
    uint32_t out_h = layout->output_height;
    uint32_t step_x = (out_w > 8U) ? (out_w / 8U) : 1U;
    uint32_t step_y = (out_h > 8U) ? (out_h / 8U) : 1U;
    uint32_t dst_x;
    uint32_t dst_y;

    for (dst_y = 0U; dst_y < out_h; dst_y += step_y) {
        for (dst_x = 0U; dst_x < out_w; dst_x += step_x) {
            uint32_t src_x;
            uint32_t src_y;
            uint32_t src_offset;
            uint32_t dst_offset;
            uint32_t byte_index;

            example_i2d_map_dst_to_src(dst_x, dst_y, &src_x, &src_y);
            src_offset = (src_y * layout->src_y_stride) + (src_x * bpp);
            dst_offset = (dst_y * layout->dst_y_stride) + (dst_x * bpp);

            for (byte_index = 0U; byte_index < bpp; byte_index++) {
                if (s_example_i2d_dst_buf[dst_offset + byte_index] !=
                    s_example_i2d_src_buf[src_offset + byte_index]) {
                    IM_LOGW("I2D LL verify mismatch: dst=(%u,%u) src=(%u,%u) byte=%u",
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
static bool example_i2d_verify_yuv422_luma(const example_i2d_layout_t *layout)
{
    uint32_t out_w = layout->output_width;
    uint32_t out_h = layout->output_height;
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

            example_i2d_map_dst_to_src(dst_x, dst_y, &src_x, &src_y);
            expected = example_i2d_yuv422_y_value(src_x, src_y);
            actual = s_example_i2d_dst_buf[(dst_y * layout->dst_y_stride) + (dst_x * 2U)];

            if (actual != expected) {
                IM_LOGW("I2D LL YUV422 luma mismatch: dst=(%u,%u) src=(%u,%u) "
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

static bool example_i2d_verify(const example_i2d_layout_t *layout)
{
    if (EXAMPLE_I2D_DATA_TYPE == I2D_MODE_DATA_TYPE_YUV422) {
        return example_i2d_verify_yuv422_luma(layout);
    }
    return example_i2d_verify_output(layout);
}

/*=======================================================
 * LL register sequence
 *=====================================================*/

/**
 * @brief Enable the clocks, reset the block once and set the interrupt
 *        mask.
 *
 * Clearing the I2D stop bit in AON_HPCLKGR1 turns on the module bus clock.
 * IRQ_MASK is 1 = masked, 0 = enabled, so only FRAME_DONE and TIMEOUT are
 * unmasked.
 */
static error_code_t example_i2d_ll_init(void)
{
    ll_aon_hpclkgr1_clear_stop_mask(AON_CLKGR_STOP_MASK(AON_HPCLKGR1_I2D_BIT));

    ll_i2d_enable_clock_gate(I2D);
    ll_i2d_safe_reset(I2D);
    ll_i2d_set_outstanding_limit(I2D, EXAMPLE_I2D_OUTSTANDING_LIMIT);
    ll_i2d_set_timeout_value(I2D, UINT32_MAX);
    ll_i2d_enable_timeout_restart(I2D);
    ll_i2d_set_irq_mask(I2D, EXAMPLE_I2D_IRQ_ALL_MASK & ~EXAMPLE_I2D_IRQ_ENABLED_MASK);
    ll_i2d_clear_irq(I2D, EXAMPLE_I2D_IRQ_ALL_MASK);
    return IM_OK;
}

static void example_i2d_ll_deinit(void)
{
    ll_i2d_stop(I2D);
    ll_i2d_disable_irq(I2D, EXAMPLE_I2D_IRQ_ALL_MASK);
    ll_i2d_clear_irq(I2D, EXAMPLE_I2D_IRQ_ALL_MASK);
    ll_i2d_disable_clock_gate(I2D);
    /* Restore the AON gate, which turns the I2D bus clock off again. */
    ll_aon_hpclkgr1_set_stop_mask(AON_CLKGR_STOP_MASK(AON_HPCLKGR1_I2D_BIT));
}

/**
 * @brief Write all registers for one frame and start the block.
 *
 * UPDATE_ALL must be written before START: mode, size, addresses and
 * strides go through shadow registers, and without this write the block
 * uses the previous (or reset) values. SAFE_RST before START clears
 * internal state left over from an earlier run.
 */
static void example_i2d_ll_start(const example_i2d_layout_t *layout)
{
    ll_i2d_set_mode(I2D, EXAMPLE_I2D_DATA_TYPE, EXAMPLE_I2D_ROTATE,
                    EXAMPLE_I2D_HORIZONTAL_MIRROR, EXAMPLE_I2D_VERTICAL_FLIP);
    ll_i2d_set_image_size(I2D, EXAMPLE_I2D_WIDTH, EXAMPLE_I2D_HEIGHT);
    ll_i2d_set_source_addr(I2D, layout->src_y_addr, layout->src_uv_addr);
    ll_i2d_set_destination_addr(I2D, layout->dst_y_addr, layout->dst_uv_addr);
    ll_i2d_set_source_stride(I2D, layout->src_y_stride, layout->src_uv_stride);
    ll_i2d_set_destination_stride(I2D, layout->dst_y_stride, layout->dst_uv_stride);
    ll_i2d_update_shadow(I2D);

    ll_i2d_clear_irq(I2D, EXAMPLE_I2D_IRQ_ALL_MASK);
    ll_i2d_safe_reset(I2D);
    ll_i2d_start(I2D);
}

/**
 * @brief Poll until one frame is done.
 *
 * Reads IRQ_STATE directly: FRAME_DONE means done, TIMEOUT / OUTSTANDING
 * mean error. The status bits latch and are NOT cleared by reading, so
 * each observed bit is explicitly acknowledged through IRQ_CLEAR. This
 * works without registering the SoC interrupt line.
 */
static error_code_t example_i2d_ll_wait_done(uint32_t timeout_ms,
                                             uint32_t *status_out)
{
    uint32_t start_ms = sys_time_get_ms();

    for (;;) {
        uint32_t status = ll_i2d_get_irq_status(I2D) & EXAMPLE_I2D_IRQ_ENABLED_MASK;

        if (status != 0U) {
            ll_i2d_clear_irq(I2D, status);
            if (status_out != NULL) {
                *status_out |= status;
            }
            if ((status & I2D_IRQ_TIMEOUT_MASK) != 0U) {
                return IM_ERR_TIMEOUT;
            }
            if ((status & I2D_IRQ_OUTSTANDING_MASK) != 0U) {
                return IM_ERR_HARDWARE;
            }
            if ((status & I2D_IRQ_FRAME_DONE_MASK) != 0U) {
                return IM_OK;
            }
        }

        if ((uint32_t)(sys_time_get_ms() - start_ms) >= timeout_ms) {
            if (status_out != NULL) {
                *status_out |= ll_i2d_get_irq_status(I2D) & EXAMPLE_I2D_IRQ_ALL_MASK;
            }
            return IM_ERR_TIMEOUT;
        }
        sys_time_delay_us(100U);
    }
}

/*=======================================================
 * Running one transform
 *=====================================================*/

static error_code_t example_i2d_ll_run_single(bool *verify_failed)
{
    example_i2d_layout_t layout;
    error_code_t ret;
    uint32_t frame_size;
    uint32_t status = 0U;

    if (verify_failed == NULL) {
        return IM_ERR_INVALID_PARAM;
    }
    *verify_failed = false;

    ret = example_i2d_layout_build(&layout);
    if (ret != IM_OK) {
        IM_LOGE("I2D LL single case: layout invalid, ret=%d", (int)ret);
        return ret;
    }

    /* A 90/270 rotation swaps width and height, so the source and
     * destination frames can differ in size; allocate for the larger. */
    frame_size = layout.src_buffer_size > layout.dst_buffer_size ?
        layout.src_buffer_size : layout.dst_buffer_size;

    IM_LOGI("I2D LL single case: %ux%u %s %s mirror=%u flip=%u -> %ux%u, "
            "src_stride=%u dst_stride=%u frame=%u B x2",
            (unsigned int)EXAMPLE_I2D_WIDTH,
            (unsigned int)EXAMPLE_I2D_HEIGHT,
            example_i2d_data_type_name(EXAMPLE_I2D_DATA_TYPE),
            example_i2d_rotate_name(EXAMPLE_I2D_ROTATE),
            (unsigned int)EXAMPLE_I2D_HORIZONTAL_MIRROR,
            (unsigned int)EXAMPLE_I2D_VERTICAL_FLIP,
            (unsigned int)layout.output_width,
            (unsigned int)layout.output_height,
            (unsigned int)layout.src_y_stride,
            (unsigned int)layout.dst_y_stride,
            (unsigned int)frame_size);

    ret = example_i2d_alloc_buffers(frame_size);
    if (ret != IM_OK) {
        IM_LOGE("I2D LL single case: alloc %u B x2 failed, ret=%d",
                (unsigned int)frame_size, (int)ret);
        return ret;
    }

    /* The addresses in the layout were computed before allocation; rebuild
     * it with the real, aligned pointers. */
    ret = example_i2d_layout_build(&layout);
    if (ret != IM_OK) {
        return ret;
    }

    if (EXAMPLE_I2D_DATA_TYPE == I2D_MODE_DATA_TYPE_YUV422) {
        ret = example_i2d_fill_yuv422(&layout);
        if (ret != IM_OK) {
            IM_LOGE("I2D LL single case: YUV422 fill failed, ret=%d", (int)ret);
            return ret;
        }
    } else {
        example_i2d_fill_source(s_example_i2d_src_buf, layout.src_buffer_size,
                                EXAMPLE_I2D_DATA_TYPE + EXAMPLE_I2D_WIDTH);
    }
    (void)memset(s_example_i2d_dst_buf, 0xA5, layout.dst_buffer_size);

    /* The I2D block does not maintain cache coherency, so the caller does
     * it: clean the source to memory; for the destination, clean and
     * invalidate before the transfer so dirty CPU lines cannot overwrite
     * what the hardware writes, and invalidate again afterwards so the CPU
     * reads the hardware result. */
    sys_cache_data_clean_by_addr(s_example_i2d_src_buf, layout.src_buffer_size);
    sys_cache_data_clean_invalidate_by_addr(s_example_i2d_dst_buf, layout.dst_buffer_size);

    example_i2d_ll_start(&layout);

    ret = example_i2d_ll_wait_done(EXAMPLE_I2D_TIMEOUT_MS, &status);
    if (ret != IM_OK) {
        IM_LOGE("I2D LL single case: wait failed, ret=%d irq_state=0x%x ctrl=0x%08x",
                (int)ret,
                (unsigned int)status,
                (unsigned int)ll_i2d_get_control(I2D));
        return ret;
    }

    sys_cache_data_invalidate_by_addr(s_example_i2d_dst_buf, layout.dst_buffer_size);

    if (!example_i2d_verify(&layout)) {
        *verify_failed = true;
    }

    IM_LOGI("I2D LL single case done: verify=%s",
            (*verify_failed) ? "MISMATCH" : "OK");
    return IM_OK;
}

/**
 * @brief Run the default rotation once (1280x1280 ARGB8888, clockwise 90).
 *
 * All I2D register access goes through ll_i2d_*, including the AON clock
 * gate through ll_aon_*.
 */
error_code_t example_i2d_ll_run(void)
{
    error_code_t ret;
    bool verify_failed = false;

    ret = example_i2d_ll_init();
    if (ret != IM_OK) {
        IM_LOGE("I2D LL example: init failed, ret=%d", (int)ret);
        return ret;
    }

    ret = example_i2d_ll_run_single(&verify_failed);
    if ((ret == IM_OK) && verify_failed) {
        /* The hardware finished but the sampled comparison did not match:
         * keep the success code and let the MISMATCH log report it. */
        IM_LOGW("I2D LL example: output verify mismatch");
    }

    example_i2d_ll_deinit();
    example_i2d_free_buffers();

    if (ret == IM_OK) {
        IM_LOGI("I2D LL transform example finished");
    }
    return ret;
}
