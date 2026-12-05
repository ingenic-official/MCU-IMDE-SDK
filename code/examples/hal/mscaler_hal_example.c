/**
 * @file mscaler_hal_example.c
 * @brief Minimal MSCALER HAL example: embedded 1280x720 NV12 -> 640x360 NV12.
 *
 * This example intentionally uses the HAL directly instead of the MID layer.
 * The input and output buffers stay in RAM; no SD or filesystem access is used.
 */
#include "hal_mscaler.h"

#include <malloc.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include "im_error.h"
#include "im_include_bin.h"
#include "im_irq.h"
#include "im_log.h"
#include "im_time.h"

IM_INCBIN(example_nv12_1280x720,
          "../code/examples/resource/input_1280x720_nv12.bin");

#define EXAMPLE_ALIGN               8U
#define EXAMPLE_SRC_WIDTH           1280U
#define EXAMPLE_SRC_HEIGHT          720U
#define EXAMPLE_DST_WIDTH           640U
#define EXAMPLE_DST_HEIGHT          360U

#define EXAMPLE_SRC_Y_SIZE \
    (EXAMPLE_SRC_WIDTH * EXAMPLE_SRC_HEIGHT)
#define EXAMPLE_SRC_SIZE \
    (EXAMPLE_SRC_Y_SIZE + (EXAMPLE_SRC_Y_SIZE / 2U))
#define EXAMPLE_DST_Y_SIZE \
    (EXAMPLE_DST_WIDTH * EXAMPLE_DST_HEIGHT)
#define EXAMPLE_DST_SIZE \
    (EXAMPLE_DST_Y_SIZE + (EXAMPLE_DST_Y_SIZE / 2U))

#define EXAMPLE_TIMEOUT_MS          3000U
#define EXAMPLE_IRQ_NAME            "mscaler_hal_example"

static volatile bool s_frame_done;

static void example_mscaler_callback(hal_mscaler_irq_event_t event)
{
    if (event == HAL_MSCALER_IRQ_EVENT_FRAME_DONE) {
        s_frame_done = true;
    }
}

static void example_mscaler_irq_entry(uint32_t irq_id, void *user_ctx)
{
    (void)irq_id;
    (void)user_ctx;

    hal_mscaler_irq_handler();
}

static error_code_t example_wait_frame_done(void)
{
    const uint64_t deadline_us =
        sys_time_get_us() + ((uint64_t)EXAMPLE_TIMEOUT_MS * 1000ULL);

    while (!s_frame_done) {
        if (sys_time_get_us() >= deadline_us) {
            return IM_ERR_TIMEOUT;
        }
        sys_time_delay_us(100U);
    }

    return IM_OK;
}

error_code_t example_mscaler_hal_minimal_run(void)
{
    hal_mscaler_input_param_t param;
    hal_mscaler_frame_t frame;
    uint8_t *src = NULL;
    uint8_t *dst = NULL;
    bool hal_initialized = false;
    bool irq_registered = false;
    bool irq_enabled = false;
    bool release_buffers = true;
    error_code_t ret = IM_OK;

    if (example_nv12_1280x720Size != EXAMPLE_SRC_SIZE) {
        IM_LOGE("MSCALER HAL example: embedded input size mismatch");
        return IM_ERR_INVALID_PARAM;
    }

    src = (uint8_t *)memalign(EXAMPLE_ALIGN, EXAMPLE_SRC_SIZE);
    dst = (uint8_t *)memalign(EXAMPLE_ALIGN, EXAMPLE_DST_SIZE);
    if ((src == NULL) || (dst == NULL)) {
        IM_LOGE("MSCALER HAL example: buffer allocation failed");
        ret = IM_ERR_NO_MEMORY;
        goto cleanup;
    }

    (void)memcpy(src, example_nv12_1280x720Data, EXAMPLE_SRC_SIZE);
    (void)memset(dst, 0, EXAMPLE_DST_SIZE);

    hal_mscaler_struct_init(&param, &frame);
    param.out_fmt = HAL_MSCALER_FORMAT_NV12;
    param.src_width = EXAMPLE_SRC_WIDTH;
    param.src_height = EXAMPLE_SRC_HEIGHT;
    param.dst_width = EXAMPLE_DST_WIDTH;
    param.dst_height = EXAMPLE_DST_HEIGHT;

    frame.src_y_addr = src;
    frame.src_uv_addr = src + EXAMPLE_SRC_Y_SIZE;
    frame.dst_y_addr = dst;
    frame.dst_uv_addr = dst + EXAMPLE_DST_Y_SIZE;

    ret = hal_mscaler_init();
    if (ret != IM_OK) {
        IM_LOGE("MSCALER HAL example: init failed ret=%d", (int)ret);
        goto cleanup;
    }
    hal_initialized = true;

    ret = hal_mscaler_callback_register(example_mscaler_callback);
    if (ret != IM_OK) {
        IM_LOGE("MSCALER HAL example: callback register failed ret=%d", (int)ret);
        goto cleanup;
    }

    ret = hal_mscaler_set_configure(&param);
    if (ret != IM_OK) {
        IM_LOGE("MSCALER HAL example: configure failed ret=%d", (int)ret);
        goto cleanup;
    }

    /* HAL does not own the SoC IRQ. Register and enable IRQ_SCALER here while
     * the IRQ entry forwards the hardware event to hal_mscaler_irq_handler(). */
    ret = sys_irq_request((uint32_t)IRQ_SCALER,
                          example_mscaler_irq_entry,
                          EXAMPLE_IRQ_NAME,
                          NULL);
    if (ret != IM_OK) {
        IM_LOGE("MSCALER HAL example: IRQ request failed ret=%d", (int)ret);
        goto cleanup;
    }
    irq_registered = true;

    ret = sys_irq_enable((uint32_t)IRQ_SCALER);
    if (ret != IM_OK) {
        IM_LOGE("MSCALER HAL example: IRQ enable failed ret=%d", (int)ret);
        goto cleanup;
    }
    irq_enabled = true;

    s_frame_done = false;
    ret = hal_mscaler_start(&frame);
    if (ret != IM_OK) {
        IM_LOGE("MSCALER HAL example: start failed ret=%d", (int)ret);
        goto cleanup;
    }

    ret = example_wait_frame_done();
    if (ret != IM_OK) {
        IM_LOGE("MSCALER HAL example: frame wait failed ret=%d", (int)ret);
        goto cleanup;
    }

    ret = hal_mscaler_get_result(&frame);
    if (ret != IM_OK) {
        IM_LOGE("MSCALER HAL example: get_result failed ret=%d", (int)ret);
        goto cleanup;
    }

    IM_LOGI("MSCALER HAL example: %ux%u -> %ux%u done",
            (unsigned int)EXAMPLE_SRC_WIDTH,
            (unsigned int)EXAMPLE_SRC_HEIGHT,
            (unsigned int)EXAMPLE_DST_WIDTH,
            (unsigned int)EXAMPLE_DST_HEIGHT);

cleanup:
    if (irq_enabled) {
        (void)sys_irq_disable((uint32_t)IRQ_SCALER);
    }
    if (irq_registered) {
        (void)sys_irq_release((uint32_t)IRQ_SCALER);
    }
    if (hal_initialized) {
        error_code_t deinit_ret;

        (void)hal_mscaler_callback_register(NULL);
        deinit_ret = hal_mscaler_deinit();
        if (deinit_ret != IM_OK) {
            IM_LOGE("MSCALER HAL example: deinit failed ret=%d; "
                    "retaining buffers because hardware may still be active",
                    (int)deinit_ret);
            release_buffers = false;
            if (ret == IM_OK) {
                ret = deinit_ret;
            }
        }
    }
    if (release_buffers) {
        free(dst);
        free(src);
    }

    if (ret != IM_OK) {
        IM_LOGE("MSCALER HAL example: exit ret=%d", (int)ret);
    }
    return ret;
}
