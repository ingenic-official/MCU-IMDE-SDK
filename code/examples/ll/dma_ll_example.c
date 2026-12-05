#include <stdint.h>

#include "im_cache.h"
#include "im_config.h"
#include "im_error.h"
#include "im_log.h"
#include "im_mmio.h"
#include "ll_aon.h"
#include "ll_dma.h"

/*
 * LL DMA polling memcpy example.
 *
 * Copy 64 bytes with PDMA0 channel 0 in non-descriptor mode, then verify them.
 * SP=0 / DP=0 means 32-bit ports; TSZ=0 means 4 bytes per transfer count.
 * TIE and LINK are left clear: completion is polled, with no IRQ or descriptor.
 *
 * Run on V1 after platform initialization. Buffers use the V1 cache APIs;
 * V0 returns IM_ERR_UNSUPPORTED instead of executing V1 cache operations.
 * Reserve PDMA0 exclusively for this example; do not run it concurrently with
 * DMA HAL, middleware, another task, or the other core.
 *
 * Add this file to the V1 application target, declare
 * error_code_t example_dma_ll_memcpy_run(void), and call it once from main.
 */

#define EXAMPLE_DMA_INSTANCE        PDMA0
#define EXAMPLE_DMA_CLOCK_STOP_MASK AON_CLKGR_STOP_MASK(AON_HPCLKGR0_PDMA_BIT)
#define EXAMPLE_DMA_CHANNEL         (0U)
#define EXAMPLE_DMA_CHANNEL_MASK    (1U << EXAMPLE_DMA_CHANNEL)
#define EXAMPLE_DMA_REQUEST_AUTO    (0x08U) /* DRT: memory-to-memory request. */
#define EXAMPLE_DMA_WORD_COUNT      (16U)
#define EXAMPLE_DMA_POLL_LIMIT      (1000000U) /* Iterations, not milliseconds. */

static uint32_t s_example_dma_src[EXAMPLE_DMA_WORD_COUNT]
    __attribute__((aligned(IM_CACHE_MAX_LINE_SIZE_BYTES)));
static uint32_t s_example_dma_dst[EXAMPLE_DMA_WORD_COUNT]
    __attribute__((aligned(IM_CACHE_MAX_LINE_SIZE_BYTES)));

static error_code_t example_dma_ll_wait_done(void) {
    uint32_t poll;

    for (poll = 0U; poll < EXAMPLE_DMA_POLL_LIMIT; poll++) {
        uint32_t status = ll_dma_get_channel_status(EXAMPLE_DMA_INSTANCE,
                                                    EXAMPLE_DMA_CHANNEL);

        if ((status & (DCS_AR_MASK | DCS_HLT_MASK)) != 0U) {
            return IM_ERR_HARDWARE;
        }
        if ((status & DCS_TT_MASK) != 0U) {
            return IM_OK;
        }
    }
    return IM_ERR_TIMEOUT;
}

static error_code_t example_dma_ll_stop_channel(void) {
    dma_channel_regs_t *channel = &EXAMPLE_DMA_INSTANCE->channel[EXAMPLE_DMA_CHANNEL];
    uint32_t poll;
    uint32_t status;

    /* Clear CTE first, retaining the current TT/HLT status for the read-back. */
    status = ll_dma_get_channel_status(EXAMPLE_DMA_INSTANCE, EXAMPLE_DMA_CHANNEL);
    channel->dcs = status & ~DCS_CTE_MASK;
    __asm__ volatile ("fence" : : : "memory");

    for (poll = 0U; poll < EXAMPLE_DMA_POLL_LIMIT; poll++) {
        /* Read TT/HLT/CTE together; CTE reads as zero only once the channel stops. */
        status = ll_dma_get_channel_status(EXAMPLE_DMA_INSTANCE, EXAMPLE_DMA_CHANNEL);
        if ((status & DCS_CTE_MASK) == 0U) {
            ll_dma_clear_channel_status(EXAMPLE_DMA_INSTANCE, EXAMPLE_DMA_CHANNEL);
            if ((channel->dtc & DTC_DTC_MASK) != 0U) {
                ll_dma_set_transfer_count(EXAMPLE_DMA_INSTANCE, EXAMPLE_DMA_CHANNEL, 0U);
            }
            return IM_OK;
        }
    }

    return IM_ERR_TIMEOUT;
}

error_code_t example_dma_ll_memcpy_run(void) {
    uint32_t index;
    error_code_t ret;
    error_code_t stop_ret;

#if defined(CONFIG_BUILD_CORE_V0)
    return IM_ERR_UNSUPPORTED;
#endif

    ll_aon_hpclkgr0_clear_stop_mask(EXAMPLE_DMA_CLOCK_STOP_MASK);

    /* 1. Prepare data. Cleean the source cache and invalidate target cache before DMA transfer */
    for (index = 0U; index < EXAMPLE_DMA_WORD_COUNT; index++) {
        s_example_dma_src[index] = index + 1U;
        s_example_dma_dst[index] = 0U;
    }
    sys_cache_data_clean_by_addr(s_example_dma_src, sizeof(s_example_dma_src));
    sys_cache_data_clean_invalidate_by_addr(s_example_dma_dst, sizeof(s_example_dma_dst));

    /* 2. Enable controller and clear DMA channel status */
    ll_dma_global_enable(EXAMPLE_DMA_INSTANCE);
    ll_dma_clear_channel_status(EXAMPLE_DMA_INSTANCE, EXAMPLE_DMA_CHANNEL);
    ll_dma_clear_irq_pending(EXAMPLE_DMA_INSTANCE, EXAMPLE_DMA_CHANNEL_MASK);
    ll_dma_clear_descriptor_irq_pending(EXAMPLE_DMA_INSTANCE, EXAMPLE_DMA_CHANNEL_MASK);

    /* 3. Set address, transfer count and request type. */
    ll_dma_set_src_addr(EXAMPLE_DMA_INSTANCE, EXAMPLE_DMA_CHANNEL,
                        (uint32_t)im_mmio_virt_to_phys(s_example_dma_src));
    ll_dma_set_dst_addr(EXAMPLE_DMA_INSTANCE, EXAMPLE_DMA_CHANNEL,
                        (uint32_t)im_mmio_virt_to_phys(s_example_dma_dst));
    ll_dma_set_transfer_count(EXAMPLE_DMA_INSTANCE, EXAMPLE_DMA_CHANNEL,
                              EXAMPLE_DMA_WORD_COUNT); /* 16 * 4 = 64 bytes. */
    ll_dma_set_request_type(EXAMPLE_DMA_INSTANCE, EXAMPLE_DMA_CHANNEL,
                            EXAMPLE_DMA_REQUEST_AUTO);
    ll_dma_set_channel_command(EXAMPLE_DMA_INSTANCE, EXAMPLE_DMA_CHANNEL,
                               DCM_SAI_MASK | DCM_DAI_MASK);
    ll_dma_set_stride(EXAMPLE_DMA_INSTANCE, EXAMPLE_DMA_CHANNEL, 0U);

    /* 4. Start non-descriptor transfer, polling TT for finish sign, check if there's any error */
    __asm__ volatile ("fence" : : : "memory");
    ll_dma_start_nondescriptor_transfer(EXAMPLE_DMA_INSTANCE, EXAMPLE_DMA_CHANNEL);
    ret = example_dma_ll_wait_done();

    /* Stop and confirm completion before clearing status or gating the clock. */
    stop_ret = example_dma_ll_stop_channel();
    if (stop_ret != IM_OK) {
        /* Keep DMA and its clock enabled while the channel may still be active. */
        IM_LOGE("DMA LL channel stop timed out, transfer ret=%d", (int)ret);
        return stop_ret;
    }

    ll_dma_clear_irq_pending(EXAMPLE_DMA_INSTANCE, EXAMPLE_DMA_CHANNEL_MASK);
    ll_dma_clear_descriptor_irq_pending(EXAMPLE_DMA_INSTANCE,
                                        EXAMPLE_DMA_CHANNEL_MASK);
    ll_dma_global_disable(EXAMPLE_DMA_INSTANCE);
    __asm__ volatile ("fence" : : : "memory");
    ll_aon_hpclkgr0_set_stop_mask(EXAMPLE_DMA_CLOCK_STOP_MASK);
    if (ret != IM_OK) {
        IM_LOGE("DMA LL memcpy failed, ret=%d", (int)ret);
        return ret;
    }

    /* 5. After transfer, invalidate cache and verify data. */
    __asm__ volatile ("fence" : : : "memory");
    sys_cache_data_invalidate_by_addr(s_example_dma_dst, sizeof(s_example_dma_dst));
    for (index = 0U; index < EXAMPLE_DMA_WORD_COUNT; index++) {
        if (s_example_dma_dst[index] != s_example_dma_src[index]) {
            IM_LOGE("DMA LL memcpy mismatch, word=%u", (unsigned int)index);
            return IM_ERR_IO;
        }
    }

    IM_LOGI("DMA LL memcpy passed: 64 bytes, PDMA0 channel 0");
    return IM_OK;
}
