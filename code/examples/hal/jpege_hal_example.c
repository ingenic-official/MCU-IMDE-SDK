/**
 * @file jpege_hal_example.c
 * @brief Minimal JPEGE HAL example: embedded 1280x720 NV12 -> JPEG in RAM.
 *
 * This example uses the HAL directly instead of the JPEGE MID layer. The
 * encoded JPEG stays in memory; no SD or filesystem access is used.
 */
#include "hal_jpege.h"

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

#define EXAMPLE_ALIGN               256U
#define EXAMPLE_WIDTH               1280U
#define EXAMPLE_HEIGHT              720U
#define EXAMPLE_Y_SIZE \
    (EXAMPLE_WIDTH * EXAMPLE_HEIGHT)
#define EXAMPLE_NV12_SIZE \
    (EXAMPLE_Y_SIZE + (EXAMPLE_Y_SIZE / 2U))
#define EXAMPLE_JPEG_SIZE           (1024U * 1024U)

#define EXAMPLE_TIMEOUT_MS          3000U
#define EXAMPLE_IRQ_NAME            "jpege_hal_example"

static volatile bool s_frame_done;
static volatile error_code_t s_irq_result;

static void example_jpege_callback(hal_jpege_irq_event_t event)
{
    switch (event) {
    case HAL_JPEGE_IRQ_EVENT_FRAME_DONE:
        s_irq_result = IM_OK;
        break;
    case HAL_JPEGE_IRQ_EVENT_TIMEOUT:
        s_irq_result = IM_ERR_TIMEOUT;
        break;
    case HAL_JPEGE_IRQ_EVENT_OVERFLOW:
    case HAL_JPEGE_IRQ_EVENT_FRAME_START_ABNORMAL:
        s_irq_result = IM_ERR_HARDWARE;
        break;
    default:
        s_irq_result = IM_ERR_IO;
        break;
    }
    s_frame_done = true;
}

static void example_jpege_irq_entry(uint32_t irq_id, void *user_ctx)
{
    (void)irq_id;
    (void)user_ctx;

    hal_jpege_irq_handler();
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

    return s_irq_result;
}

error_code_t example_jpege_hal_minimal_run(void)
{
    hal_jpege_param_t param;
    hal_jpege_config_t config;
    hal_jpege_frame_t frame;
    uint8_t *src = NULL;
    uint8_t *jpeg = NULL;
    bool hal_initialized = false;
    bool irq_registered = false;
    bool irq_enabled = false;
    bool release_buffers = true;
    error_code_t ret = IM_OK;

    if (example_nv12_1280x720Size != EXAMPLE_NV12_SIZE) {
        IM_LOGE("JPEGE HAL example: embedded input size mismatch");
        return IM_ERR_INVALID_PARAM;
    }

    src = (uint8_t *)memalign(EXAMPLE_ALIGN, EXAMPLE_NV12_SIZE);
    jpeg = (uint8_t *)memalign(EXAMPLE_ALIGN, EXAMPLE_JPEG_SIZE);
    if ((src == NULL) || (jpeg == NULL)) {
        IM_LOGE("JPEGE HAL example: buffer allocation failed");
        ret = IM_ERR_NO_MEMORY;
        goto cleanup;
    }

    (void)memcpy(src, example_nv12_1280x720Data, EXAMPLE_NV12_SIZE);
    (void)memset(jpeg, 0, EXAMPLE_JPEG_SIZE);

    hal_jpege_struct_init(&param, &config, &frame);
    param.width = EXAMPLE_WIDTH;
    param.height = EXAMPLE_HEIGHT;
    param.pix_format = HAL_JPEGE_PIX_FMT_NV12;
    param.qp = 60U;

    /* Direct PSRAM input: no MSCALER/ISP linkage. The default hard-QP mode
     * uses the built-in base table and the QP above. */
    config.start_auto = false;
    config.isp_en = false;

    frame.src_addr = src;
    frame.src_uv_addr = src + EXAMPLE_Y_SIZE;
    frame.dst_addr = jpeg;
    frame.dst_buf_size = EXAMPLE_JPEG_SIZE;

    ret = hal_jpege_init();
    if (ret != IM_OK) {
        IM_LOGE("JPEGE HAL example: init failed ret=%d", (int)ret);
        goto cleanup;
    }
    hal_initialized = true;

    ret = hal_jpege_callback_register(example_jpege_callback);
    if (ret != IM_OK) {
        IM_LOGE("JPEGE HAL example: callback register failed ret=%d", (int)ret);
        goto cleanup;
    }

    ret = hal_jpege_sequence_configure(&param, &config);
    if (ret != IM_OK) {
        IM_LOGE("JPEGE HAL example: configure failed ret=%d", (int)ret);
        goto cleanup;
    }

    /* HAL handles the hardware interrupt source. The caller owns the SoC IRQ
     * lifecycle and forwards IRQ_JPEG_ENC to hal_jpege_irq_handler(). */
    ret = sys_irq_request((uint32_t)IRQ_JPEG_ENC,
                          example_jpege_irq_entry,
                          EXAMPLE_IRQ_NAME,
                          NULL);
    if (ret != IM_OK) {
        IM_LOGE("JPEGE HAL example: IRQ request failed ret=%d", (int)ret);
        goto cleanup;
    }
    irq_registered = true;

    ret = sys_irq_enable((uint32_t)IRQ_JPEG_ENC);
    if (ret != IM_OK) {
        IM_LOGE("JPEGE HAL example: IRQ enable failed ret=%d", (int)ret);
        goto cleanup;
    }
    irq_enabled = true;

    s_frame_done = false;
    s_irq_result = IM_ERR_BUSY;
    ret = hal_jpege_start_frame(&frame);
    if (ret != IM_OK) {
        IM_LOGE("JPEGE HAL example: start failed ret=%d", (int)ret);
        goto cleanup;
    }

    ret = example_wait_frame_done();
    if (ret != IM_OK) {
        IM_LOGE("JPEGE HAL example: frame wait failed ret=%d", (int)ret);
        goto cleanup;
    }

    ret = hal_jpege_get_result(&frame);
    if (ret != IM_OK) {
        IM_LOGE("JPEGE HAL example: get_result failed ret=%d", (int)ret);
        goto cleanup;
    }

    IM_LOGI("JPEGE HAL example: %ux%u encoded JPEG size=%u",
            (unsigned int)EXAMPLE_WIDTH,
            (unsigned int)EXAMPLE_HEIGHT,
            (unsigned int)frame.output_size);

cleanup:
    if (irq_enabled) {
        (void)sys_irq_disable((uint32_t)IRQ_JPEG_ENC);
    }
    if (irq_registered) {
        (void)sys_irq_release((uint32_t)IRQ_JPEG_ENC);
    }
    if (hal_initialized) {
        error_code_t deinit_ret;

        (void)hal_jpege_callback_register(NULL);
        deinit_ret = hal_jpege_deinit();
        if (deinit_ret != IM_OK) {
            IM_LOGE("JPEGE HAL example: deinit failed ret=%d; "
                    "retaining buffers because hardware may still be active",
                    (int)deinit_ret);
            release_buffers = false;
            if (ret == IM_OK) {
                ret = deinit_ret;
            }
        }
    }
    if (release_buffers) {
        free(jpeg);
        free(src);
    }

    if (ret != IM_OK) {
        IM_LOGE("JPEGE HAL example: exit ret=%d", (int)ret);
    }
    return ret;
}
