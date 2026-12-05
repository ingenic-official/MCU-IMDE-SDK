#include "im_cache.h"
#include "im_dma.h"
#include "im_log.h"
#include "im_time.h"

#include <stdbool.h>
#include <stdint.h>

/*
 * The middleware example deliberately exposes only the compact IM DMA API.
 * Descriptor allocation and IRQ ownership are internal to IM DMA; data-buffer
 * cache maintenance remains explicit because it belongs to the caller.
 */

#define EXAMPLE_IM_DMA_MEMCPY_SIZE          (4096U)
#define EXAMPLE_IM_DMA_SEGMENT_COUNT        (4U)
#define EXAMPLE_IM_DMA_BUS_UNIT_SIZE        (4U)
#define EXAMPLE_IM_DMA_TIMEOUT_MS           (1000U)

static uint8_t s_example_im_dma_src[EXAMPLE_IM_DMA_MEMCPY_SIZE]
    __attribute__((aligned(IM_CACHE_MAX_LINE_SIZE_BYTES)));
static uint8_t s_example_im_dma_dst[EXAMPLE_IM_DMA_MEMCPY_SIZE]
    __attribute__((aligned(IM_CACHE_MAX_LINE_SIZE_BYTES)));
static volatile bool s_example_im_dma_done;
static volatile error_code_t s_example_im_dma_status;

static void example_im_dma_callback(im_dma_t *dma,
                                    error_code_t status,
                                    void *user_data)
{
    (void)dma;
    (void)user_data;
    s_example_im_dma_status = status;
    s_example_im_dma_done = true;
}

static void example_im_dma_prepare_buffers(uint32_t pattern)
{
    uint32_t index;

    for (index = 0U; index < EXAMPLE_IM_DMA_MEMCPY_SIZE; index++) {
        s_example_im_dma_src[index] = (uint8_t)((index * 17U) ^ pattern ^ (index >> 3U));
        s_example_im_dma_dst[index] = 0U;
    }
    sys_cache_data_clean_by_addr(s_example_im_dma_src,
                                EXAMPLE_IM_DMA_MEMCPY_SIZE);
    sys_cache_data_clean_invalidate_by_addr(s_example_im_dma_dst,
                                           EXAMPLE_IM_DMA_MEMCPY_SIZE);
}

static error_code_t example_im_dma_wait_done(im_dma_t *dma)
{
    uint64_t start_ms = sys_time_get_ms();

    while (!s_example_im_dma_done) {
        if ((sys_time_get_ms() - start_ms) >= EXAMPLE_IM_DMA_TIMEOUT_MS) {
            (void)im_dma_stop(dma);
            return IM_ERR_TIMEOUT;
        }
    }

    return s_example_im_dma_status;
}

static error_code_t example_im_dma_verify_buffers(void)
{
    uint32_t index;

    sys_cache_data_invalidate_by_addr(s_example_im_dma_dst,
                                     EXAMPLE_IM_DMA_MEMCPY_SIZE);
    for (index = 0U; index < EXAMPLE_IM_DMA_MEMCPY_SIZE; index++) {
        if (s_example_im_dma_dst[index] != s_example_im_dma_src[index]) {
            IM_LOGE("IM DMA memcpy mismatch index=%lu src=0x%02x dst=0x%02x",
                    (unsigned long)index,
                    (unsigned int)s_example_im_dma_src[index],
                    (unsigned int)s_example_im_dma_dst[index]);
            return IM_ERR_IO;
        }
    }

    return IM_OK;
}

static bool example_im_dma_buffers_match(void)
{
    uint32_t index;

    sys_cache_data_invalidate_by_addr(s_example_im_dma_dst,
                                     EXAMPLE_IM_DMA_MEMCPY_SIZE);
    for (index = 0U; index < EXAMPLE_IM_DMA_MEMCPY_SIZE; index++) {
        if (s_example_im_dma_dst[index] != s_example_im_dma_src[index]) {
            return false;
        }
    }

    return true;
}

static error_code_t example_im_dma_wait_cyclic_pass(im_dma_t *dma)
{
    uint64_t start_ms = sys_time_get_ms();

    for (;;) {
        im_dma_state_t state;
        error_code_t ret;

        if (s_example_im_dma_done && (s_example_im_dma_status != IM_OK)) {
            return s_example_im_dma_status;
        }

        ret = im_dma_get_state(dma, &state);
        if (ret != IM_OK) {
            return ret;
        }
        if (state == IM_DMA_STATE_ERROR) {
            return IM_ERR_HARDWARE;
        }
        if (state != IM_DMA_STATE_BUSY) {
            return IM_ERR_NOT_READY;
        }

        /* A cyclic callback marks descriptor progress, not one full loop. */
        if (s_example_im_dma_done && example_im_dma_buffers_match()) {
            return IM_OK;
        }
        if ((sys_time_get_ms() - start_ms) >= EXAMPLE_IM_DMA_TIMEOUT_MS) {
            return IM_ERR_TIMEOUT;
        }

        sys_time_delay_ms(1U);
    }
}

typedef error_code_t (*example_im_dma_start_fn)(im_dma_t *dma,
                                                const void *source,
                                                void *destination,
                                                uint32_t length,
                                                uint32_t segment_count);

static error_code_t example_im_dma_start_normal(im_dma_t *dma,
                                                const void *source,
                                                void *destination,
                                                uint32_t length,
                                                uint32_t segment_count)
{
    (void)segment_count;
    return im_dma_start(dma, source, destination, length);
}

static error_code_t example_im_dma_start_linked(im_dma_t *dma,
                                                const void *source,
                                                void *destination,
                                                uint32_t length,
                                                uint32_t segment_count)
{
    return im_dma_start_linked(dma, source, destination, length, segment_count);
}

static error_code_t example_im_dma_start_cyclic(im_dma_t *dma,
                                                const void *source,
                                                void *destination,
                                                uint32_t length,
                                                uint32_t segment_count)
{
    return im_dma_start_cyclic(dma, source, destination, length, segment_count);
}

static error_code_t example_im_dma_memcpy_run(const char *name,
                                              example_im_dma_start_fn start,
                                              uint32_t segment_count,
                                              bool cyclic,
                                              uint32_t pattern)
{
    im_dma_t dma = {0};
    im_dma_state_t state;
    uintptr_t source_address;
    uintptr_t destination_address;
    error_code_t ret;

    example_im_dma_prepare_buffers(pattern);
    s_example_im_dma_done = false;
    s_example_im_dma_status = IM_ERR_NOT_READY;

    ret = im_dma_request(&dma,
                         HAL_DMA_REQUEST_MEM,
                         IM_DMA_BUS_WIDTH_32BIT,
                         EXAMPLE_IM_DMA_BUS_UNIT_SIZE,
                         example_im_dma_callback,
                         NULL);
    if (ret != IM_OK) {
        IM_LOGE("IM DMA %s request failed, ret=%d", name, (int)ret);
        return ret;
    }
    ret = im_dma_get_state(&dma, &state);
    if ((ret != IM_OK) || (state != IM_DMA_STATE_READY)) {
        ret = (ret == IM_OK) ? IM_ERR_NOT_READY : ret;
        goto release;
    }

    ret = start(&dma,
                s_example_im_dma_src,
                s_example_im_dma_dst,
                EXAMPLE_IM_DMA_MEMCPY_SIZE,
                segment_count);
    if (ret != IM_OK) {
        goto release;
    }
    ret = im_dma_get_state(&dma, &state);
    if ((ret != IM_OK) ||
        ((state != IM_DMA_STATE_BUSY) && (state != IM_DMA_STATE_READY))) {
        ret = (ret == IM_OK) ? IM_ERR_NOT_READY : ret;
        goto stop;
    }

    ret = cyclic ? example_im_dma_wait_cyclic_pass(&dma) :
                   example_im_dma_wait_done(&dma);
    if (ret != IM_OK) {
        goto stop;
    }

    /* Cyclic callbacks report descriptor progress and leave the request busy. */
    ret = im_dma_get_state(&dma, &state);
    if ((ret != IM_OK) || (state == IM_DMA_STATE_ERROR)) {
        ret = (ret == IM_OK) ? IM_ERR_HARDWARE : ret;
        goto stop;
    }
    if (state == IM_DMA_STATE_BUSY) {
        ret = im_dma_stop(&dma);
        if (ret != IM_OK) {
            goto release;
        }
    }

    ret = im_dma_read_src_addr(&dma, &source_address);
    if (ret == IM_OK) {
        ret = im_dma_read_dst_addr(&dma, &destination_address);
    }
    if ((ret == IM_OK) && ((source_address == 0U) || (destination_address == 0U))) {
        ret = IM_ERR_IO;
    }
    if (ret == IM_OK) {
        ret = example_im_dma_verify_buffers();
    }
    goto release;

stop:
    (void)im_dma_stop(&dma);
release:
    if (im_dma_get_state(&dma, &state) == IM_OK &&
        state == IM_DMA_STATE_BUSY) {
        (void)im_dma_stop(&dma);
    }
    if (im_dma_release(&dma) != IM_OK && ret == IM_OK) {
        ret = IM_ERR_NOT_READY;
    }
    if (ret != IM_OK) {
        IM_LOGE("IM DMA %s failed, ret=%d", name, (int)ret);
    }
    return ret;
}

int main(void)
{
    error_code_t ret;

    IM_LOGI("---------------- im dma memcpy ----------------");

    ret = example_im_dma_memcpy_run("normal",
                                    example_im_dma_start_normal,
                                    1U,
                                    false,
                                    0x5AU);
    if (ret == IM_OK) {
        ret = example_im_dma_memcpy_run("linked",
                                        example_im_dma_start_linked,
                                        EXAMPLE_IM_DMA_SEGMENT_COUNT,
                                        false,
                                        0xC3U);
    }
    if (ret == IM_OK) {
        ret = example_im_dma_memcpy_run("cyclic",
                                        example_im_dma_start_cyclic,
                                        EXAMPLE_IM_DMA_SEGMENT_COUNT,
                                        true,
                                        0x3CU);
    }
    if (ret != IM_OK) {
        IM_LOGE("IM DMA memcpy example: exit ret=%d", (int)ret);
    } else {
        IM_LOGI("IM DMA memcpy success");
    }

    return (int)ret;
}
