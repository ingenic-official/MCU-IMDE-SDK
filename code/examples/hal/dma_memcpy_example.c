#include "hal_dma.h"
#include "im_config.h"
#include "im_cache.h"
#include "im_dma.h"
#include "im_log.h"
#include "im_time.h"

/*
 * DMA memory-to-memory example.
 *
 * This example demonstrates DMA memory copy flows used during bring-up:
 * - non-descriptor single transfer;
 * - descriptor single transfer;
 * - linked descriptor transfer;
 * - cyclic descriptor transfer stopped at a descriptor boundary.
 *
 * The example handles data cache maintenance around memory buffers. Descriptor
 * cache maintenance is handled by the DMA HAL. Board code must initialize the SDK
 * time base before calling this example. This example initializes the DMA IRQ
 * middleware before starting transfers.
 */

#define EXAMPLE_DMA_MEMCPY_STRESS_SIZE   (4096U)
#define EXAMPLE_DMA_MEMCPY_TIMEOUT_MS    (1000U)
#define EXAMPLE_DMA_DESCRIPTOR_CAPACITY  (16U)
#define EXAMPLE_DMA_BUS_UNIT_SIZE        (4U)

static uint8_t s_example_dma_src[EXAMPLE_DMA_MEMCPY_STRESS_SIZE]
    __attribute__((aligned(IM_CACHE_MAX_LINE_SIZE_BYTES)));
static uint8_t s_example_dma_dst[EXAMPLE_DMA_MEMCPY_STRESS_SIZE]
    __attribute__((aligned(IM_CACHE_MAX_LINE_SIZE_BYTES)));
static uint8_t s_example_dma_desc[HAL_DMA_DESCRIPTOR_BUFFER_SIZE(EXAMPLE_DMA_DESCRIPTOR_CAPACITY)]
    __attribute__((aligned(4096)));
static volatile bool s_example_dma_done;
/* Retained only to establish IM-owned PDMA IRQ dispatch for this HAL example. */
static im_dma_t s_example_dma_irq_owner;

static error_code_t example_dma_check_ret(error_code_t ret, const char *step)
{
    if (ret != IM_OK) {
        IM_LOGE("DMA memcpy example: %s failed, ret=%d", step, (int)ret);
    }

    return ret;
}

static error_code_t example_dma_irq_initialize(void)
{
    im_dma_state_t state;
    error_code_t ret;

    ret = im_dma_get_state(&s_example_dma_irq_owner, &state);
    if (ret != IM_OK) {
        return ret;
    }
    if (state != IM_DMA_STATE_RELEASED) {
        return (state == IM_DMA_STATE_READY) ? IM_OK : IM_ERR_BUSY;
    }

    /* No start follows: this reserves no descriptor storage or HAL channel. */
    return im_dma_request(&s_example_dma_irq_owner,
                          HAL_DMA_REQUEST_MEM,
                          IM_DMA_BUS_WIDTH_32BIT,
                          EXAMPLE_DMA_BUS_UNIT_SIZE,
                          NULL,
                          NULL);
}

static void example_dma_log_section(const char *section)
{
    IM_LOGI("---------------- %s ----------------", section);
}

static void example_dma_stop_busy_wait(void)
{
    volatile uint32_t delay;

    for (delay = 0U; delay < 10000U; delay++) {
        __asm__ volatile ("nop");
    }
}

static void example_dma_callback(hal_dma_handle_t *handle, void *user_ctx)
{
    hal_dma_event_info_t event;

    (void)user_ctx;

    if (hal_dma_get_last_event(handle, &event) != IM_OK) {
        return;
    }

    if ((event.type == HAL_DMA_EVENT_TRANSFER_COMPLETE) ||
        (event.type == HAL_DMA_EVENT_ERROR)) {
        s_example_dma_done = true;
    }
}

static error_code_t example_dma_callback_register(hal_dma_handle_t *handle)
{
    hal_dma_callback_id_t callback_id;
    error_code_t ret;

    for (callback_id = HAL_DMA_CALLBACK_DESCRIPTOR_COMPLETE;
         callback_id < HAL_DMA_CALLBACK_COUNT;
         callback_id++) {
        ret = hal_dma_callback_register(handle, callback_id, example_dma_callback);
        if (ret != IM_OK) {
            return ret;
        }
    }

    return IM_OK;
}

static void example_dma_config_fill(hal_dma_config_t *config)
{
    hal_dma_config_t init_config = {0};

    *config = init_config;
    config->request = HAL_DMA_REQUEST_MEM;
    config->bus_width = HAL_DMA_BUS_WIDTH_32BIT;
    config->unit_size = EXAMPLE_DMA_BUS_UNIT_SIZE;
    config->descriptor = s_example_dma_desc;
    config->descriptor_capacity = EXAMPLE_DMA_DESCRIPTOR_CAPACITY;
}

static void example_dma_nondescriptor_config_fill(hal_dma_config_t *config)
{
    hal_dma_config_t init_config = {0};

    *config = init_config;
    config->request = HAL_DMA_REQUEST_MEM;
    config->bus_width = HAL_DMA_BUS_WIDTH_32BIT;
    config->unit_size = EXAMPLE_DMA_BUS_UNIT_SIZE;
    config->descriptor = NULL;
    config->descriptor_capacity = 0U;
}

static void example_dma_dump(const char *name,
                             const char *stage,
                             const hal_dma_handle_t *dma_handle,
                             bool dump_desc)
{
#if (CONFIG_SDK_ENABLE_DEBUG_HELPERS) && (CONFIG_DMA_ENABLE_DEBUG_HELPERS)
    IM_LOGI("DMA memcpy example: %s %s dump", name, stage);
    (void)hal_dma_dump_regs(dma_handle);
    if (dump_desc) {
        (void)hal_dma_dump_desc(dma_handle);
    }
#else
    (void)name;
    (void)stage;
    (void)dma_handle;
    (void)dump_desc;
#endif
}

static void example_dma_fill_buffers(uint32_t size, uint32_t pattern)
{
    uint32_t index;

    for (index = 0U; index < size; index++) {
        s_example_dma_src[index] = (uint8_t)((index * 17U) ^ pattern ^ (index >> 3U));
        s_example_dma_dst[index] = 0U;
    }
}

static error_code_t example_dma_verify_buffers(uint32_t size)
{
    uint32_t index;

    for (index = 0U; index < size; index++) {
        if (s_example_dma_dst[index] != s_example_dma_src[index]) {
            IM_LOGE("DMA memcpy example: mismatch index=%lu src=0x%02x dst=0x%02x",
                    (unsigned long)index,
                    (unsigned int)s_example_dma_src[index],
                    (unsigned int)s_example_dma_dst[index]);
            return IM_ERR_NOT_READY;
        }
    }

    return IM_OK;
}

static void example_dma_prepare_buffers(uint32_t size, uint32_t pattern)
{
    example_dma_fill_buffers(size, pattern);
    s_example_dma_done = false;

    sys_cache_data_clean_by_addr(s_example_dma_src, size);
    sys_cache_data_clean_invalidate_by_addr(s_example_dma_dst, size);
}

static error_code_t example_dma_wait_done(hal_dma_handle_t *dma_handle)
{
    uint64_t start_ms;

    start_ms = sys_time_get_ms();
    while (!s_example_dma_done) {
        if ((sys_time_get_ms() - start_ms) > EXAMPLE_DMA_MEMCPY_TIMEOUT_MS) {
            (void)hal_dma_stop(dma_handle);
            return example_dma_check_ret(IM_ERR_TIMEOUT, "wait_done");
        }
    }

    return IM_OK;
}

static error_code_t example_dma_finish_transfer(hal_dma_handle_t *dma_handle,
                                                const char *name,
                                                bool dump_desc,
                                                uint32_t size)
{
    error_code_t ret;

    example_dma_dump(name, "started", dma_handle, dump_desc);

    ret = example_dma_wait_done(dma_handle);
    if (ret != IM_OK) {
        (void)hal_dma_close(dma_handle);
        return ret;
    }

    example_dma_dump(name, "completed", dma_handle, dump_desc);

    sys_cache_data_invalidate_by_addr(s_example_dma_dst, size);

    ret = example_dma_verify_buffers(size);
    if (ret != IM_OK) {
        (void)hal_dma_close(dma_handle);
        return ret;
    }

    ret = hal_dma_close(dma_handle);
    if (ret != IM_OK) {
        return example_dma_check_ret(ret, "close");
    }

    IM_LOGI("DMA memcpy example: %s success", name);
    return IM_OK;
}

static error_code_t example_dma_memcpy_run_common(const char *name,
                                                  bool linked,
                                                  uint32_t size,
                                                  uint32_t count,
                                                  uint32_t pattern)
{
    hal_dma_handle_t dma_handle;
    hal_dma_config_t dma_config;
    error_code_t ret;

    example_dma_log_section(name);
    IM_LOGI("DMA memcpy example: %s start", name);

    ret = example_dma_irq_initialize();
    if (ret != IM_OK) {
        return example_dma_check_ret(ret, "im_dma_irq_initialize");
    }

    example_dma_config_fill(&dma_config);
    example_dma_prepare_buffers(size, pattern);

    ret = hal_dma_open(&dma_handle, &dma_config);
    if (ret != IM_OK) {
        return example_dma_check_ret(ret, "open");
    }
    ret = example_dma_callback_register(&dma_handle);
    if (ret != IM_OK) {
        (void)hal_dma_close(&dma_handle);
        return example_dma_check_ret(ret, "callback_register");
    }

    if (linked) {
        ret = hal_dma_start_linked(&dma_handle,
                                   s_example_dma_src,
                                   s_example_dma_dst,
                                   size,
                                   count);
    } else {
        ret = hal_dma_start(&dma_handle,
                            s_example_dma_src,
                            s_example_dma_dst,
                            size);
    }
    if (ret != IM_OK) {
        (void)hal_dma_close(&dma_handle);
        return example_dma_check_ret(ret, linked ? "start_linked" : "start");
    }

    return example_dma_finish_transfer(&dma_handle, name, true, size);
}

error_code_t example_dma_nondescriptor_memcpy_run(void)
{
    hal_dma_handle_t dma_handle;
    hal_dma_config_t dma_config;
    error_code_t ret;

    example_dma_log_section("nondescriptor");
    IM_LOGI("DMA memcpy example: nondescriptor start");

    ret = example_dma_irq_initialize();
    if (ret != IM_OK) {
        return example_dma_check_ret(ret, "im_dma_irq_initialize");
    }

    example_dma_nondescriptor_config_fill(&dma_config);
    example_dma_prepare_buffers(EXAMPLE_DMA_MEMCPY_STRESS_SIZE, 0xC3U);

    ret = hal_dma_open(&dma_handle, &dma_config);
    if (ret != IM_OK) {
        return example_dma_check_ret(ret, "open_nondescriptor");
    }
    ret = example_dma_callback_register(&dma_handle);
    if (ret != IM_OK) {
        (void)hal_dma_close(&dma_handle);
        return example_dma_check_ret(ret, "callback_register_nondescriptor");
    }

    ret = hal_dma_start_nondescriptor(&dma_handle,
                                      s_example_dma_src,
                                      s_example_dma_dst,
                                      EXAMPLE_DMA_MEMCPY_STRESS_SIZE);
    if (ret != IM_OK) {
        (void)hal_dma_close(&dma_handle);
        return example_dma_check_ret(ret, "start_nondescriptor");
    }

    return example_dma_finish_transfer(&dma_handle,
                                       "nondescriptor",
                                       false,
                                       EXAMPLE_DMA_MEMCPY_STRESS_SIZE);
}

error_code_t example_dma_memcpy_run(void)
{
    return example_dma_memcpy_run_common("single",
                                         false,
                                         EXAMPLE_DMA_MEMCPY_STRESS_SIZE,
                                         1U,
                                         0x5AU);
}

error_code_t example_dma_linked_memcpy_run(void)
{
    return example_dma_memcpy_run_common("linked",
                                         true,
                                         EXAMPLE_DMA_MEMCPY_STRESS_SIZE,
                                         EXAMPLE_DMA_DESCRIPTOR_CAPACITY,
                                         0xA5U);
}

static error_code_t example_dma_cyclic_memcpy_run_common(const char *name,
                                                         uint32_t size,
                                                         uint32_t count,
                                                         uint32_t stop_index,
                                                         uint32_t pattern)
{
    hal_dma_handle_t dma_handle;
    hal_dma_config_t dma_config;
    error_code_t ret;

    example_dma_log_section(name);
    IM_LOGI("DMA memcpy example: %s start", name);

    ret = example_dma_irq_initialize();
    if (ret != IM_OK) {
        return example_dma_check_ret(ret, "im_dma_irq_initialize");
    }

    example_dma_config_fill(&dma_config);
    example_dma_prepare_buffers(size, pattern);

    ret = hal_dma_open(&dma_handle, &dma_config);
    if (ret != IM_OK) {
        return example_dma_check_ret(ret, "open_cyclic");
    }
    ret = example_dma_callback_register(&dma_handle);
    if (ret != IM_OK) {
        (void)hal_dma_close(&dma_handle);
        return example_dma_check_ret(ret, "callback_register_cyclic");
    }

    ret = hal_dma_start_cyclic(&dma_handle,
                               s_example_dma_src,
                               s_example_dma_dst,
                               size,
                               count);
    if (ret != IM_OK) {
        (void)hal_dma_close(&dma_handle);
        return example_dma_check_ret(ret, "start_cyclic");
    }

    example_dma_dump(name, "started", &dma_handle, true);

    example_dma_stop_busy_wait();

    ret = hal_dma_stop_after_current_transfer(&dma_handle,
                                              &s_example_dma_src[stop_index]);
    if (ret != IM_OK) {
        (void)hal_dma_stop(&dma_handle);
        (void)hal_dma_close(&dma_handle);
        return example_dma_check_ret(ret, "stop_after_current");
    }

    example_dma_dump(name, "stop_after_current", &dma_handle, true);

    ret = example_dma_finish_transfer(&dma_handle, name, true, size);
    if (ret != IM_OK) {
        return ret;
    }

    return IM_OK;
}

error_code_t example_dma_cyclic_memcpy_run(void)
{
    return example_dma_cyclic_memcpy_run_common(
        "cyclic",
        EXAMPLE_DMA_MEMCPY_STRESS_SIZE,
        EXAMPLE_DMA_DESCRIPTOR_CAPACITY,
        EXAMPLE_DMA_MEMCPY_STRESS_SIZE -
            (EXAMPLE_DMA_MEMCPY_STRESS_SIZE / EXAMPLE_DMA_DESCRIPTOR_CAPACITY),
        0x3CU);
}
