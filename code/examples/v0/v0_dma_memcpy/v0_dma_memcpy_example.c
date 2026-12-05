#include "hal_dma.h"
#include "hal_ipc_regs.h"
#include "im_error.h"
#include "im_irq.h"
#include "im_log.h"

#include <stdbool.h>
#include <stdint.h>

/*
 * V0 DMA memory-to-memory example.
 *
 * V0 does not use the V1 cache maintenance CSRs, so this example allocates
 * DMA-visible buffers from the uncached V0 shared-memory area and uses the
 * DMA non-descriptor mode only. HAL DMA does not own SoC IRQs, so this direct
 * HAL example registers the PDMA0 completion IRQ itself.
 */

#define EXAMPLE_V0_DMA_MEMCPY_SIZE        512U
#define EXAMPLE_V0_DMA_MEMCPY_ALIGN       64U
#define EXAMPLE_V0_DMA_WAIT_POLL_LIMIT    10000000U
#define EXAMPLE_V0_DMA_BUS_UNIT_SIZE      8U

static volatile bool s_example_v0_dma_done;
static volatile error_code_t s_example_v0_dma_status;

static void example_v0_dma_irq_entry(uint32_t irq_id, void *user_data)
{
    (void)irq_id;
    (void)user_data;

    hal_dma_irq_handler(HAL_DMA_CONTROLLER_PDMA0);
}

static error_code_t example_v0_dma_irq_open(void)
{
    error_code_t ret;

    ret = sys_irq_request((uint32_t)IRQ_PDMA0,
                         example_v0_dma_irq_entry,
                         "v0_pdma0",
                         NULL);
    if (ret != IM_OK) {
        return ret;
    }

    ret = sys_irq_enable((uint32_t)IRQ_PDMA0);
    if (ret != IM_OK) {
        (void)sys_irq_release((uint32_t)IRQ_PDMA0);
    }
    return ret;
}

static void example_v0_dma_irq_close(void)
{
    (void)sys_irq_disable((uint32_t)IRQ_PDMA0);
    (void)sys_irq_release((uint32_t)IRQ_PDMA0);
}

static void example_v0_dma_callback(hal_dma_handle_t *handle, void *user_data)
{
    hal_dma_event_info_t event;
    error_code_t ret;

    (void)user_data;

    ret = hal_dma_get_last_event(handle, &event);
    if (ret != IM_OK) {
        s_example_v0_dma_status = ret;
        s_example_v0_dma_done = true;
        return;
    }

    if (event.type == HAL_DMA_EVENT_TRANSFER_COMPLETE) {
        s_example_v0_dma_status = IM_OK;
        s_example_v0_dma_done = true;
    } else if (event.type == HAL_DMA_EVENT_ERROR) {
        s_example_v0_dma_status = IM_ERR_HARDWARE;
        s_example_v0_dma_done = true;
    }
}

static error_code_t example_v0_dma_callbacks_register(hal_dma_handle_t *handle)
{
    error_code_t ret;

    ret = hal_dma_callback_register(handle,
                                    HAL_DMA_CALLBACK_TRANSFER_COMPLETE,
                                    example_v0_dma_callback);
    if (ret != IM_OK) {
        return ret;
    }

    return hal_dma_callback_register(handle,
                                     HAL_DMA_CALLBACK_ERROR,
                                     example_v0_dma_callback);
}

static error_code_t example_v0_dma_alloc_buffer(uint8_t **buf_out)
{
    void *mem = NULL;
    error_code_t ret;

    if (buf_out == NULL) {
        return IM_ERR_INVALID_PARAM;
    }

    *buf_out = NULL;
    ret = hal_ipc_regs_shared_alloc(EXAMPLE_V0_DMA_MEMCPY_SIZE,
                                    EXAMPLE_V0_DMA_MEMCPY_ALIGN,
                                    &mem);
    if (ret != IM_OK) {
        return ret;
    }

    *buf_out = (uint8_t *)mem;
    return IM_OK;
}

static void example_v0_dma_fill_buffers(uint8_t *src, uint8_t *dst)
{
    uint32_t index;

    for (index = 0U; index < EXAMPLE_V0_DMA_MEMCPY_SIZE; index++) {
        src[index] = (uint8_t)((index * 17U) ^ 0x5AU ^ (index >> 3U));
        dst[index] = 0U;
    }
}

static error_code_t example_v0_dma_wait_done(hal_dma_handle_t *handle)
{
    uint32_t poll;

    for (poll = 0U; poll < EXAMPLE_V0_DMA_WAIT_POLL_LIMIT; poll++) {
        if (s_example_v0_dma_done) {
            return s_example_v0_dma_status;
        }
        __asm__ volatile ("nop");
    }

    (void)hal_dma_stop(handle);
    return IM_ERR_TIMEOUT;
}

static error_code_t example_v0_dma_verify_buffers(const uint8_t *src, const uint8_t *dst)
{
    uint32_t index;

    for (index = 0U; index < EXAMPLE_V0_DMA_MEMCPY_SIZE; index++) {
        if (dst[index] != src[index]) {
            IM_LOGE("V0 DMA memcpy mismatch index=%lu src=0x%02x dst=0x%02x",
                    (unsigned long)index,
                    (unsigned int)src[index],
                    (unsigned int)dst[index]);
            return IM_ERR_NOT_READY;
        }
    }

    return IM_OK;
}

error_code_t example_v0_dma_memcpy_run(void)
{
    uint8_t *src;
    uint8_t *dst;
    hal_dma_handle_t handle;
    hal_dma_config_t config = {0};
    bool dma_opened = false;
    bool irq_opened = false;
    error_code_t ret;

    IM_LOGI("---------------- v0 dma memcpy ----------------");

    ret = example_v0_dma_alloc_buffer(&src);
    if (ret != IM_OK) {
        IM_LOGE("V0 DMA memcpy alloc src failed, ret=%d", (int)ret);
        return ret;
    }

    ret = example_v0_dma_alloc_buffer(&dst);
    if (ret != IM_OK) {
        IM_LOGE("V0 DMA memcpy alloc dst failed, ret=%d", (int)ret);
        return ret;
    }

    example_v0_dma_fill_buffers(src, dst);
    s_example_v0_dma_done = false;
    s_example_v0_dma_status = IM_ERR_NOT_READY;

    config.request = HAL_DMA_REQUEST_MEM;
    config.bus_width = HAL_DMA_BUS_WIDTH_32BIT;
    config.unit_size = EXAMPLE_V0_DMA_BUS_UNIT_SIZE;
    config.descriptor = NULL;
    config.descriptor_capacity = 0U;

    ret = hal_dma_open(&handle, &config);
    if (ret != IM_OK) {
        IM_LOGE("V0 DMA memcpy open failed, ret=%d", (int)ret);
        return ret;
    }
    dma_opened = true;

    ret = example_v0_dma_callbacks_register(&handle);
    if (ret != IM_OK) {
        IM_LOGE("V0 DMA memcpy callback register failed, ret=%d", (int)ret);
        goto out;
    }

    ret = example_v0_dma_irq_open();
    if (ret != IM_OK) {
        IM_LOGE("V0 DMA memcpy irq request failed, ret=%d", (int)ret);
        goto out;
    }
    irq_opened = true;

    ret = hal_dma_start_nondescriptor(&handle,
                                      src,
                                      dst,
                                      EXAMPLE_V0_DMA_MEMCPY_SIZE);
    if (ret != IM_OK) {
        IM_LOGE("V0 DMA memcpy start failed, ret=%d", (int)ret);
        goto out;
    }

    ret = example_v0_dma_wait_done(&handle);
    if (ret != IM_OK) {
        IM_LOGE("V0 DMA memcpy wait failed, ret=%d", (int)ret);
        goto out;
    }

    ret = example_v0_dma_verify_buffers(src, dst);

out:
    if (handle.state == HAL_DMA_STATE_BUSY) {
        (void)hal_dma_stop(&handle);
    }
    if (irq_opened) {
        example_v0_dma_irq_close();
    }
    if (dma_opened) {
        error_code_t close_ret = hal_dma_close(&handle);

        if ((ret == IM_OK) && (close_ret != IM_OK)) {
            ret = close_ret;
        }
    }
    if (ret != IM_OK) {
        IM_LOGE("V0 DMA memcpy failed, ret=%d", (int)ret);
        return ret;
    }

    IM_LOGI("V0 DMA memcpy success");
    return IM_OK;
}
