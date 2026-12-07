/**
 * @file i2d_callback_transform_example.c
 * @brief I2D HAL callback example: rotate one 1280x1280 frame 90 degrees
 *        clockwise and wait for the completion in the calling task.
 *
 * One combination only: allocate two full frames -> fill the source with a
 * test pattern -> hal_i2d_start() -> wait for the flag set by the HAL
 * callback -> sample-check the output -> release. To change resolution,
 * format or rotation, edit only the "Tunables" section; the frame size is
 * recomputed by hal_i2d_layout_get().
 *
 * This example uses the interrupt path:
 *
 *   I2D frame done -> IRQ_I2D -> ISR calls hal_i2d_irq_handler()
 *                  -> the HAL updates its state and calls the registered
 *                     callback -> the callback sets the flag
 *                  -> the waiting task continues
 *
 * The HAL does not register the SoC interrupt, so the example does it with
 * sys_irq_request() / sys_irq_enable() and passes the HAL handle as user_ctx.
 * The application must already have the interrupt framework and CPU
 * interrupts enabled.
 *
 * The HAL callback runs in interrupt context: it may only set flags and
 * update counters, never log or block. One interrupt can deliver several
 * event callbacks, so the callback OR-accumulates the events.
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
#include "im_irq.h"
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

/* How long the task waits for the HAL callback (milliseconds). This is a
 * task-side limit, not a hardware timeout. */
#define EXAMPLE_I2D_TIMEOUT_MS          (500U)

/*=======================================================
 * Buffers and callback state
 *=====================================================*/

static uint8_t *s_example_i2d_src_raw;
static uint8_t *s_example_i2d_dst_raw;
static uint8_t *s_example_i2d_src_buf;
static uint8_t *s_example_i2d_dst_buf;

/* Written by the HAL callback in interrupt context, read by the task. */
static volatile bool s_example_i2d_done;
static volatile uint32_t s_example_i2d_events;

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
 * Interrupt and callback
 *=====================================================*/

/* HAL callback: runs in the I2D interrupt context, so it only records the
 * event and sets the flag. One interrupt can deliver several events, hence
 * the bitwise OR. */
static void example_i2d_complete_callback(hal_i2d_handle_t *hi2d,
                                          hal_i2d_event_t event,
                                          void *user_ctx)
{
    (void)hi2d;
    (void)user_ctx;

    s_example_i2d_events |= (uint32_t)event;
    s_example_i2d_done = true;
}

/* SoC interrupt entry: hal_i2d_irq_handler() clears the hardware status,
 * updates the HAL state and calls the callback above. The HAL handle was
 * passed as user_ctx at registration. */
static void example_i2d_irq_entry(uint32_t irq_id, void *user_ctx)
{
    (void)irq_id;
    hal_i2d_irq_handler((hal_i2d_handle_t *)user_ctx);
}

static error_code_t example_i2d_irq_open(hal_i2d_handle_t *hi2d)
{
    error_code_t ret;

    ret = sys_irq_request((uint32_t)IRQ_I2D, example_i2d_irq_entry, "hal_i2d", hi2d);
    if (ret != IM_OK) {
        return ret;
    }

    ret = sys_irq_enable((uint32_t)IRQ_I2D);
    if (ret != IM_OK) {
        (void)sys_irq_release((uint32_t)IRQ_I2D);
    }
    return ret;
}

static void example_i2d_irq_close(void)
{
    (void)sys_irq_disable((uint32_t)IRQ_I2D);
    (void)sys_irq_release((uint32_t)IRQ_I2D);
}

/**
 * @brief Wait for the HAL callback to set the completion flag.
 *
 * Reaching the limit only means this example waited long enough (the
 * hardware timeout is off by default). On failure the caller reads the HAL
 * state and error bits for details.
 */
static error_code_t example_i2d_wait_done(uint32_t timeout_ms)
{
    uint32_t start_ms = sys_time_get_ms();

    while (!s_example_i2d_done) {
        if ((uint32_t)(sys_time_get_ms() - start_ms) >= timeout_ms) {
            return IM_ERR_TIMEOUT;
        }
    }

    if ((s_example_i2d_events & ((uint32_t)HAL_I2D_EVENT_TIMEOUT |
                                 (uint32_t)HAL_I2D_EVENT_OUTSTANDING)) != 0U) {
        return IM_ERR_HARDWARE;
    }
    if ((s_example_i2d_events & (uint32_t)HAL_I2D_EVENT_FRAME_DONE) == 0U) {
        return IM_ERR_NOT_READY;
    }
    return IM_OK;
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

    IM_LOGI("I2D HAL callback case: %ux%u %s %s mirror=%u flip=%u -> %ux%u, "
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
        IM_LOGE("I2D HAL callback case: alloc %u B x2 failed, ret=%d",
                (unsigned int)frame_size, (int)ret);
        return ret;
    }

    example_i2d_fill_source(s_example_i2d_src_buf, frame_size,
                            (uint32_t)config.format + config.width);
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

    /* Clear the flags before start so an event from a previous frame
     * cannot be mistaken for this one. */
    s_example_i2d_events = 0U;
    s_example_i2d_done = false;

    ret = hal_i2d_start(hi2d, &config);
    if (ret != IM_OK) {
        IM_LOGE("I2D HAL callback case: start failed, ret=%d", (int)ret);
        return ret;
    }

    ret = example_i2d_wait_done(EXAMPLE_I2D_TIMEOUT_MS);
    if (ret != IM_OK) {
        state = HAL_I2D_STATE_RESET;
        (void)hal_i2d_state_get(hi2d, &state);
        error = hal_i2d_error_get(hi2d);
        IM_LOGE("I2D HAL callback case: wait failed, ret=%d state=%u err=0x%x "
                "events=0x%x",
                (int)ret,
                (unsigned int)state,
                (unsigned int)error,
                (unsigned int)s_example_i2d_events);
        return ret;
    }

    sys_cache_data_invalidate_by_addr(config.dst_buf, frame_size);

    if (!example_i2d_verify_output(&config, s_example_i2d_src_buf, s_example_i2d_dst_buf)) {
        *verify_failed = true;
    }

    IM_LOGI("I2D HAL callback case done: verify=%s",
            (*verify_failed) ? "MISMATCH" : "OK");
    return IM_OK;
}

/**
 * @brief Run the default rotation once (1280x1280, clockwise 90; settings
 *        are the macros in the file header).
 */
error_code_t example_i2d_callback_transform_run(void)
{
    hal_i2d_handle_t hi2d;
    hal_i2d_init_config_t init;
    error_code_t ret;
    bool i2d_inited = false;
    bool irq_opened = false;
    bool verify_failed = false;

    (void)memset(&hi2d, 0, sizeof(hi2d));

    ret = hal_i2d_init_config_default(&init);
    if (ret != IM_OK) {
        IM_LOGE("I2D HAL callback example: init config failed, ret=%d", (int)ret);
        return ret;
    }
    init.instance = I2D;

    ret = hal_i2d_init(&hi2d, &init);
    if (ret != IM_OK) {
        IM_LOGE("I2D HAL callback example: init failed, ret=%d", (int)ret);
        return ret;
    }
    i2d_inited = true;

    ret = hal_i2d_callback_register(&hi2d, example_i2d_complete_callback, NULL);
    if (ret != IM_OK) {
        IM_LOGE("I2D HAL callback example: callback register failed, ret=%d", (int)ret);
        goto cleanup;
    }

    ret = example_i2d_irq_open(&hi2d);
    if (ret != IM_OK) {
        IM_LOGE("I2D HAL callback example: IRQ open failed, ret=%d", (int)ret);
        goto cleanup;
    }
    irq_opened = true;

    ret = example_i2d_run_single(&hi2d, &verify_failed);
    if ((ret == IM_OK) && verify_failed) {
        /* The hardware finished but the sampled comparison did not match:
         * keep the success code and let the MISMATCH log report it. */
        IM_LOGW("I2D HAL callback example: output verify mismatch");
    }

cleanup:
    /* Close the interrupt first so no callback can reach the handle on
     * this stack frame during cleanup. */
    if (irq_opened) {
        example_i2d_irq_close();
    }
    example_i2d_free_buffers();
    if (i2d_inited) {
        (void)hal_i2d_callback_register(&hi2d, NULL, NULL);
        (void)hal_i2d_stop(&hi2d);
        (void)hal_i2d_deinit(&hi2d);
    }
    if (ret == IM_OK) {
        IM_LOGI("I2D HAL callback transform example finished");
    }
    return ret;
}
