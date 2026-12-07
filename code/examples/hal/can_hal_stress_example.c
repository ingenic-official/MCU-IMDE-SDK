#include "im_cache.h"
#include "hal_can.h"
#include "im_error.h"
#include "im_log.h"
#include "im_can.h"
#include "im_time.h"
#include "os/os.h"

#include <stdbool.h>
#include <string.h>

#ifndef EXAMPLE_CAN_HAL_FRAME_COUNT
#define EXAMPLE_CAN_HAL_FRAME_COUNT 4096U
#endif

#ifndef EXAMPLE_CAN_HAL_TIMEOUT_MS
#define EXAMPLE_CAN_HAL_TIMEOUT_MS 1000U
#endif

#ifndef EXAMPLE_CAN_HAL_ENABLE_RX_DMA
#define EXAMPLE_CAN_HAL_ENABLE_RX_DMA 1U
#endif

#ifndef EXAMPLE_CAN_HAL_ENABLE_TX_DMA
#define EXAMPLE_CAN_HAL_ENABLE_TX_DMA 1U
#endif

#define EXAMPLE_CAN_HAL_RX_QUEUE_COUNT 16U
#define EXAMPLE_CAN_HAL_RX_DMA_BUFFER_SIZE (64U * 1024U)
#define EXAMPLE_CAN_HAL_ID 0x123U
#define EXAMPLE_CAN_HAL_FILTER_INDEX 0U
#define EXAMPLE_CAN_HAL_NOMINAL_BITRATE 1000000U
#define EXAMPLE_CAN_HAL_DATA_BITRATE 4000000U
#define EXAMPLE_CAN_HAL_CLOCK_RATE_HZ 24000000U
#define EXAMPLE_CAN_HAL_THREAD_STACK_SIZE 8192U
#define EXAMPLE_CAN_HAL_RX_READY_DELAY_MS 10U
#define EXAMPLE_CAN_HAL_WAIT_POLL_MS 50U
#define EXAMPLE_CAN_HAL_PROGRESS_MS 1000U
#define EXAMPLE_CAN_HAL_WAIT_LIMIT_MS 300000U
#define EXAMPLE_CAN_HAL_FAIL_LIMIT 10U

typedef struct {
    im_can_t *can;
    uint32_t seq_base;
    bool receive;
    volatile bool done;
    volatile uint32_t *peer_pass_count;
    volatile uint32_t pass_count;
    uint32_t fail_count;
    error_code_t first_error;
} example_can_transfer_context_t;

static im_can_frame_t s_example_can_rx_queue[HAL_CAN_INSTANCE_COUNT]
                                               [EXAMPLE_CAN_HAL_RX_QUEUE_COUNT];
static uint8_t *s_example_can_rx_dma_buffer[HAL_CAN_INSTANCE_COUNT];

static const hal_can_timing_t s_example_can_1m_timing = {
    .nominal = {
        .tseg1 = 14U,
        .tseg2 = 7U,
        .sjw = 3U,
        .divider = 0U,
    },
    .data = {
        .tseg1 = 14U,
        .tseg2 = 7U,
        .sjw = 3U,
        .divider = 0U,
    },
    .triple_sampling = false,
};

static uint32_t example_can_index(const can_regs_t *canx)
{
    return (canx == CAN1) ? 1U : 0U;
}

static error_code_t example_can_fail(const char *step, error_code_t ret)
{
    IM_LOGE("CAN MID example: %s failed, ret=%d", step, (int)ret);
    return ret;
}

static error_code_t example_can_dma_buffer_alloc(const can_regs_t *canx)
{
    uint32_t index = example_can_index(canx);

    if (s_example_can_rx_dma_buffer[index] != NULL) {
        return IM_OK;
    }

    s_example_can_rx_dma_buffer[index] =
        (uint8_t *)sys_cache_aligned_malloc(EXAMPLE_CAN_HAL_RX_DMA_BUFFER_SIZE);
    if (s_example_can_rx_dma_buffer[index] == NULL) {
        return example_can_fail("alloc_rx_dma_buffer", IM_ERR_NO_MEMORY);
    }

    return IM_OK;
}

static void example_can_dma_buffer_free(const can_regs_t *canx)
{
    uint32_t index = example_can_index(canx);

    sys_cache_free(s_example_can_rx_dma_buffer[index]);
    s_example_can_rx_dma_buffer[index] = NULL;
}

static void example_can_frame_make(im_can_frame_t *frame, uint32_t sequence)
{
    uint32_t index;

    im_can_frame_struct_init(frame);
    frame->id = EXAMPLE_CAN_HAL_ID;
    switch (sequence % 5U) {
    case 0U:
        frame->len = IM_CAN_CLASSIC_MAX_DATA_LEN;
        break;
    case 1U:
        frame->len = IM_CAN_CLASSIC_MAX_DATA_LEN;
        frame->is_fd = true;
        frame->brs = true;
        break;
    case 2U:
        frame->len = 16U;
        frame->is_fd = true;
        frame->brs = true;
        break;
    case 3U:
        frame->len = 12U;
        frame->is_fd = true;
        frame->brs = true;
        break;
    default:
        frame->len = IM_CAN_MAX_DATA_LEN;
        frame->is_fd = true;
        frame->brs = true;
        break;
    }
    for (index = 0U; index < frame->len; index++) {
        frame->data[index] = (uint8_t)((sequence + index) & 0xFFU);
    }
}

static error_code_t example_can_frame_verify(const im_can_frame_t *expected,
                                             const im_can_frame_t *actual,
                                             uint32_t sequence)
{
    if ((actual->id != expected->id) ||
        (actual->len != expected->len) ||
        (actual->is_fd != expected->is_fd) ||
        (actual->brs != expected->brs) ||
        (memcmp(actual->data, expected->data, expected->len) != 0)) {
        IM_LOGE("CAN MID example: frame mismatch sequence=%lu",
                (unsigned long)sequence);
        return IM_ERR_IO;
    }
    return IM_OK;
}

static error_code_t example_can_open(im_can_t *can,
                                     can_regs_t *canx,
                                     bool manual_timing,
                                     im_can_transfer_mode_t tx_mode,
                                     im_can_transfer_mode_t rx_mode)
{
    im_can_config_t config;
    im_can_filter_t filter;
    uint32_t index = example_can_index(canx);
    error_code_t ret;

    im_can_config_struct_init(&config);
    config.hal_config.instance = canx;
    config.hal_config.module_clock_hz = EXAMPLE_CAN_HAL_CLOCK_RATE_HZ;
    config.use_timing_table = !manual_timing;
    config.nominal_bitrate = EXAMPLE_CAN_HAL_NOMINAL_BITRATE;
    config.data_bitrate = EXAMPLE_CAN_HAL_DATA_BITRATE;
    if (manual_timing) {
        config.hal_config.timing = s_example_can_1m_timing;
    }
    config.irq_name = (canx == CAN1) ? "can1_mid" : "can0_mid";
    config.tx_mode = tx_mode;
    config.rx_mode = rx_mode;
    config.rx_queue = s_example_can_rx_queue[index];
    config.rx_queue_count = EXAMPLE_CAN_HAL_RX_QUEUE_COUNT;

    if (config.rx_mode == IM_CAN_TRANSFER_DMA) {
        ret = example_can_dma_buffer_alloc(canx);
        if (ret != IM_OK) {
            return ret;
        }
        config.rx_dma_buffer = s_example_can_rx_dma_buffer[index];
        config.rx_dma_buffer_size = EXAMPLE_CAN_HAL_RX_DMA_BUFFER_SIZE;
    }

    ret = im_can_init(can, &config);
    if (ret != IM_OK) {
        example_can_dma_buffer_free(canx);
        return ret;
    }

    im_can_filter_struct_init(&filter);
    filter.id = EXAMPLE_CAN_HAL_ID;
    filter.mask = 0U;
    ret = im_can_filter_config(can,
                               EXAMPLE_CAN_HAL_FILTER_INDEX,
                               &filter,
                               true);
    if (ret != IM_OK) {
        (void)im_can_deinit(can);
        example_can_dma_buffer_free(canx);
    }
    return ret;
}

static void example_can_close(im_can_t *can)
{
    can_regs_t *canx;
    bool uses_rx_dma;

    if ((can == NULL) || !can->hal_handle.is_initialized) {
        return;
    }
    canx = can->hal_handle.instance;
    uses_rx_dma = can->config.rx_mode == IM_CAN_TRANSFER_DMA;
    (void)im_can_deinit(can);
    if (uses_rx_dma) {
        example_can_dma_buffer_free(canx);
    }
}

static bool example_can_error_record(example_can_transfer_context_t *context,
                                     error_code_t ret)
{
    if (context->first_error == IM_OK) {
        context->first_error = ret;
    }
    context->fail_count++;
    return context->fail_count > EXAMPLE_CAN_HAL_FAIL_LIMIT;
}

static error_code_t example_can_wait_for_peer(volatile uint32_t *peer_pass_count,
                                              uint32_t required_count)
{
    uint32_t start_ms = sys_time_get_ms();

    if (peer_pass_count == NULL) {
        return IM_ERR_INVALID_PARAM;
    }
    /*
     * Polling TX can otherwise enqueue short CAN FD frames much faster than
     * the same-priority polling RX task is scheduled to drain them.  Yield
     * here so every polling frame is consumed before the next one is sent.
     */
    while (*peer_pass_count < required_count) {
        if ((uint32_t)(sys_time_get_ms() - start_ms) >=
            EXAMPLE_CAN_HAL_TIMEOUT_MS) {
            return IM_ERR_TIMEOUT;
        }
        os_thread_yield();
    }
    return IM_OK;
}

static void example_can_transfer_thread(void *data)
{
    example_can_transfer_context_t *context =
        (example_can_transfer_context_t *)data;
    im_can_frame_t expected;
    im_can_frame_t actual;
    uint32_t sequence;

    context->first_error = IM_OK;
    for (sequence = 0U; sequence < EXAMPLE_CAN_HAL_FRAME_COUNT; sequence++) {
        error_code_t ret;

        example_can_frame_make(&expected, context->seq_base + sequence);
        if (context->receive) {
            ret = im_can_receive(context->can,
                                 &actual,
                                 EXAMPLE_CAN_HAL_TIMEOUT_MS);
            if (ret == IM_OK) {
                ret = example_can_frame_verify(&expected,
                                               &actual,
                                               context->seq_base + sequence);
            }
        } else {
            ret = im_can_transfer(context->can,
                                  &expected,
                                  EXAMPLE_CAN_HAL_TIMEOUT_MS);
            if ((ret == IM_OK) && (context->peer_pass_count != NULL)) {
                ret = example_can_wait_for_peer(context->peer_pass_count,
                                                sequence + 1U);
            }
        }

        if (ret != IM_OK) {
            if (example_can_error_record(context, ret)) {
                break;
            }
        } else {
            context->pass_count++;
        }
    }
    context->done = true;
}

static void example_can_thread_cleanup(thread_ptr_t thread,
                                       volatile bool *done)
{
    if (thread == NULL) {
        return;
    }
    if ((done != NULL) && !(*done)) {
        os_thread_delete(thread);
    }
    (void)os_thread_join(thread, NULL);
}

static error_code_t example_can_transfer(im_can_t *tx_can,
                                         im_can_t *rx_can,
                                         const char *name,
                                         uint32_t sequence_base)
{
    example_can_transfer_context_t tx_context = {
        .can = tx_can,
        .seq_base = sequence_base,
    };
    example_can_transfer_context_t rx_context = {
        .can = rx_can,
        .seq_base = sequence_base,
        .receive = true,
    };
    thread_ptr_t tx_thread = NULL;
    thread_ptr_t rx_thread = NULL;
    uint32_t wait_ms = 0U;
    error_code_t ret = IM_OK;

    if ((tx_can->config.tx_mode == IM_CAN_TRANSFER_POLLING) &&
        (rx_can->config.rx_mode == IM_CAN_TRANSFER_POLLING)) {
        tx_context.peer_pass_count = &rx_context.pass_count;
    }

    rx_thread = os_thread_create("can_rx",
                                 EXAMPLE_CAN_HAL_THREAD_STACK_SIZE,
                                 example_can_transfer_thread,
                                 &rx_context);
    if (rx_thread == NULL) {
        return IM_ERR_NO_MEMORY;
    }
    os_msleep(EXAMPLE_CAN_HAL_RX_READY_DELAY_MS);

    tx_thread = os_thread_create("can_tx",
                              EXAMPLE_CAN_HAL_THREAD_STACK_SIZE,
                              example_can_transfer_thread,
                              &tx_context);
    if (tx_thread == NULL) {
        example_can_thread_cleanup(rx_thread, &rx_context.done);
        return IM_ERR_NO_MEMORY;
    }

    while (!tx_context.done || !rx_context.done) {
        os_msleep(EXAMPLE_CAN_HAL_WAIT_POLL_MS);
        wait_ms += EXAMPLE_CAN_HAL_WAIT_POLL_MS;
        if ((wait_ms % EXAMPLE_CAN_HAL_PROGRESS_MS) == 0U) {
            IM_LOGI("CAN MID example: %s tx=%lu rx=%lu",
                    name,
                    (unsigned long)tx_context.pass_count,
                    (unsigned long)rx_context.pass_count);
        }
        if (wait_ms >= EXAMPLE_CAN_HAL_WAIT_LIMIT_MS) {
            ret = IM_ERR_TIMEOUT;
            break;
        }
    }

    example_can_thread_cleanup(tx_thread, &tx_context.done);
    example_can_thread_cleanup(rx_thread, &rx_context.done);
    if ((ret == IM_OK) && (tx_context.fail_count != 0U)) {
        ret = tx_context.first_error;
    }
    if ((ret == IM_OK) && (rx_context.fail_count != 0U)) {
        ret = rx_context.first_error;
    }
    return ret;
}

static error_code_t example_can_direction_run(bool manual_timing,
                                              im_can_transfer_mode_t mode,
                                              can_regs_t *tx_canx,
                                              can_regs_t *rx_canx,
                                              const char *name,
                                              uint32_t sequence_base)
{
    im_can_t tx_can;
    im_can_t rx_can;
    error_code_t ret;

    ret = example_can_open(&tx_can,
                           tx_canx,
                           manual_timing,
                           mode,
                           IM_CAN_TRANSFER_POLLING);
    if (ret != IM_OK) {
        return ret;
    }
    ret = example_can_open(&rx_can,
                           rx_canx,
                           manual_timing,
                           IM_CAN_TRANSFER_POLLING,
                           mode);
    if (ret == IM_OK) {
        ret = example_can_transfer(&tx_can, &rx_can, name, sequence_base);
        example_can_close(&rx_can);
    }
    example_can_close(&tx_can);
    return ret;
}

static error_code_t example_can_case_run(const char *name,
                                         bool manual_timing,
                                         im_can_transfer_mode_t mode)
{
    error_code_t ret;

    IM_LOGI("CAN MID example: %s begin", name);
    ret = example_can_direction_run(manual_timing,
                                    mode,
                                    CAN0,
                                    CAN1,
                                    "CAN0->CAN1",
                                    0U);
    if (ret == IM_OK) {
        ret = example_can_direction_run(manual_timing,
                                        mode,
                                        CAN1,
                                        CAN0,
                                        "CAN1->CAN0",
                                        EXAMPLE_CAN_HAL_FRAME_COUNT);
    }
    return ret;
}

error_code_t example_can_hal_stress_run(void)
{
    error_code_t ret;

    ret = example_can_case_run("standard table polling", false,
                               IM_CAN_TRANSFER_POLLING);
    if (ret == IM_OK) {
        os_msleep(10U);
        ret = example_can_case_run("standard table irq", false,
                                   IM_CAN_TRANSFER_IRQ);
    }
    if ((ret == IM_OK) && (EXAMPLE_CAN_HAL_ENABLE_TX_DMA != 0U) &&
        (EXAMPLE_CAN_HAL_ENABLE_RX_DMA != 0U)) {
        os_msleep(10U);
        ret = example_can_case_run("standard table dma", false,
                                   IM_CAN_TRANSFER_DMA);
    }
    if (ret == IM_OK) {
        os_msleep(10U);
        ret = example_can_case_run("explicit timing", true,
                                   IM_CAN_TRANSFER_IRQ);
    }
    if (ret != IM_OK) {
        return example_can_fail("stress", ret);
    }

    IM_LOGI("CAN MID example: all tests pass");
    return IM_OK;
}
