#include "hal_spi.h"

#include "im_error.h"
#include "im_irq.h"
#include "im_log.h"
#include "os/os.h"

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>

#define EXAMPLE_SPI_INSTANCE                    SPI1
#define EXAMPLE_SPI_IRQ_ID                      IRQ_SSI1
#define EXAMPLE_SPI_HARDWARE_CHIP_SELECT        HAL_SPI_HARDWARE_CHIP_SELECT_NONE
#define EXAMPLE_SPI_CLOCK_HZ                    (100U * 1000U)
#define EXAMPLE_SPI_TIMEOUT_MS                  1000U
#define EXAMPLE_SPI_BITS_PER_WORD               8U
#define EXAMPLE_SPI_TRANSFER_LEN                4096U
#define EXAMPLE_SPI_DUMMY_DATA                  0U
#define EXAMPLE_SPI_TX_THRESHOLD                8U
#define EXAMPLE_SPI_RX_THRESHOLD                1U

typedef struct {
    hal_spi_handle_t *handle;
    thread_waiter_t waiter;
    volatile error_code_t status;
    const uint8_t *tx_buf;
    uint8_t *rx_buf;
    size_t tx_remaining;
    size_t rx_remaining;
    size_t clock_remaining;
    size_t rx_to_read;
    bool done;
} example_spi_transfer_context_t;

static void example_spi_irq_entry(uint32_t irq_id, void *user_ctx)
{
    hal_spi_handle_t *handle = (hal_spi_handle_t *)user_ctx;

    (void)irq_id;
    if (handle != NULL) {
        hal_spi_irq_handler(handle);
    }
}

static void example_spi_irq_cleanup(uint32_t irq_id,
                                    bool irq_enabled,
                                    bool irq_registered)
{
    if (irq_enabled) {
        (void)sys_irq_disable(irq_id);
    }
    if (irq_registered) {
        (void)sys_irq_release(irq_id);
    }
}

static error_code_t example_spi_verify(const uint8_t *expected,
                                       const uint8_t *actual,
                                       uint32_t len)
{
    uint32_t index;

    for (index = 0U; index < len; index++) {
        if (expected[index] == actual[index]) {
            continue;
        }

        IM_LOGE("SPI HAL example: verify mismatch index=%lu exp=0x%02lx got=0x%02lx",
                (unsigned long)index,
                (unsigned long)expected[index],
                (unsigned long)actual[index]);
        return IM_ERR_IO;
    }

    IM_LOGI("SPI HAL example: verify ok");
    return IM_OK;
}

static void example_spi_context_prepare(example_spi_transfer_context_t *ctx,
                                        hal_spi_handle_t *handle,
                                        const uint8_t *tx_buf,
                                        uint8_t *rx_buf,
                                        size_t frame_count)
{
    (void)memset(ctx, 0, sizeof(*ctx));
    ctx->handle = handle;
    ctx->status = IM_ERR_NOT_READY;
    ctx->tx_buf = tx_buf;
    ctx->rx_buf = rx_buf;
    ctx->tx_remaining = frame_count;
    ctx->rx_remaining = frame_count;
    ctx->clock_remaining = frame_count;
    ctx->rx_to_read = frame_count;
    os_thread_waiter_init(&ctx->waiter);
}

static uint32_t example_spi_tx_word_next(example_spi_transfer_context_t *ctx)
{
    uint32_t value;

    if (ctx->tx_remaining == 0U) {
        return EXAMPLE_SPI_DUMMY_DATA;
    }

    value = *ctx->tx_buf;
    ctx->tx_buf++;
    ctx->tx_remaining--;
    return value;
}

static void example_spi_rx_word_save(example_spi_transfer_context_t *ctx,
                                     uint32_t value)
{
    if (ctx->rx_remaining == 0U) {
        return;
    }

    *ctx->rx_buf = (uint8_t)value;
    ctx->rx_buf++;
    ctx->rx_remaining--;
}

static void example_spi_rx_fifo_drain(hal_spi_handle_t *handle,
                                      example_spi_transfer_context_t *ctx,
                                      uint32_t frame_count)
{
    uint32_t index;
    uint32_t value;

    if (frame_count > ctx->rx_to_read) {
        frame_count = (uint32_t)ctx->rx_to_read;
    }

    for (index = 0U; index < frame_count; index++) {
        if (hal_spi_fifo_read(handle, &value) != IM_OK) {
            return;
        }
        example_spi_rx_word_save(ctx, value);
        ctx->rx_to_read--;
    }
}

static void example_spi_tx_fifo_fill(hal_spi_handle_t *handle,
                                     example_spi_transfer_context_t *ctx)
{
    hal_spi_fifo_level_t level;
    uint32_t index;

    if (hal_spi_fifo_level_get(handle, &level) != IM_OK) {
        return;
    }

    if (level.tx_space > ctx->clock_remaining) {
        level.tx_space = (uint32_t)ctx->clock_remaining;
    }

    for (index = 0U; index < level.tx_space; index++) {
        if (hal_spi_fifo_write(handle, example_spi_tx_word_next(ctx)) != IM_OK) {
            return;
        }
        ctx->clock_remaining--;
    }
}

static void example_spi_transfer_cleanup(hal_spi_handle_t *handle)
{
    (void)hal_spi_irq_config(handle, 0U);
    (void)hal_spi_dma_request_config(handle, 0U);
    (void)hal_spi_disable(handle);
    (void)hal_spi_fifo_flush(handle);
    (void)hal_spi_receive_count_config(handle, 0U);
}

static void example_spi_finish(example_spi_transfer_context_t *ctx,
                               error_code_t status)
{
    if (ctx->done) {
        return;
    }

    ctx->done = true;
    example_spi_transfer_cleanup(ctx->handle);
    ctx->status = status;
    os_thread_waiter_wakeup(&ctx->waiter);
}

static void example_spi_service(hal_spi_handle_t *handle, void *user_data)
{
    example_spi_transfer_context_t *ctx =
        (example_spi_transfer_context_t *)user_data;
    hal_spi_fifo_level_t level;

    if ((ctx == NULL) || (handle == NULL) || ctx->done) {
        return;
    }

    if (hal_spi_fifo_level_get(handle, &level) == IM_OK) {
        if (level.rx_count != 0U) {
            example_spi_rx_fifo_drain(handle, ctx, level.rx_count);
        }
        example_spi_tx_fifo_fill(handle, ctx);
    }

    if (ctx->rx_to_read == 0U) {
        example_spi_finish(ctx, IM_OK);
    }
}

static void example_spi_error(hal_spi_handle_t *handle, void *user_data)
{
    example_spi_transfer_context_t *ctx =
        (example_spi_transfer_context_t *)user_data;

    (void)handle;
    if (ctx != NULL) {
        example_spi_finish(ctx, IM_ERR_IO);
    }
}

static error_code_t example_spi_transfer_start(example_spi_transfer_context_t *ctx,
                                               hal_spi_handle_t *handle,
                                               const uint8_t *tx_buf,
                                               uint8_t *rx_buf,
                                               size_t frame_count)
{
    error_code_t ret;

    example_spi_context_prepare(ctx, handle, tx_buf, rx_buf, frame_count);
    handle->error_code = HAL_SPI_ERROR_NONE;

    ret = hal_spi_disable(handle);
    if (ret != IM_OK) {
        return ret;
    }

    ret = hal_spi_irq_config(handle, 0U);
    if (ret != IM_OK) {
        return ret;
    }

    ret = hal_spi_dma_request_config(handle, 0U);
    if (ret != IM_OK) {
        return ret;
    }

    ret = hal_spi_fifo_flush(handle);
    if (ret != IM_OK) {
        return ret;
    }

    ret = hal_spi_receive_count_config(handle, (uint32_t)frame_count);
    if (ret != IM_OK) {
        return ret;
    }

    ret = hal_spi_threshold_config(handle,
                                   EXAMPLE_SPI_TX_THRESHOLD,
                                   EXAMPLE_SPI_RX_THRESHOLD);
    if (ret != IM_OK) {
        return ret;
    }

    ret = hal_spi_irq_config(handle,
                             (uint32_t)HAL_SPI_IRQ_RX_THRESHOLD |
                             (uint32_t)HAL_SPI_IRQ_TX_UNDERRUN |
                             (uint32_t)HAL_SPI_IRQ_RX_OVERRUN |
                             (uint32_t)HAL_SPI_IRQ_END);
    if (ret != IM_OK) {
        return ret;
    }

    ret = hal_spi_enable(handle);
    if (ret != IM_OK) {
        return ret;
    }

    example_spi_tx_fifo_fill(handle, ctx);
    return IM_OK;
}

static error_code_t example_spi_wait_done(example_spi_transfer_context_t *ctx)
{
    if (os_thread_waiter_wait_timeout(&ctx->waiter, EXAMPLE_SPI_TIMEOUT_MS) != 0) {
        return IM_ERR_TIMEOUT;
    }

    return ctx->status;
}

error_code_t example_spi_hal_run(void)
{
    static uint8_t tx_buf[EXAMPLE_SPI_TRANSFER_LEN];
    static uint8_t rx_buf[EXAMPLE_SPI_TRANSFER_LEN];
    example_spi_transfer_context_t transfer_ctx;
    hal_spi_handle_t handle;
    hal_spi_config_t config;
    uint32_t index;
    uint32_t irq_id = EXAMPLE_SPI_IRQ_ID;
    bool irq_registered = false;
    bool irq_enabled = false;
    bool handle_ready = false;
    error_code_t ret;

    IM_LOGI("SPI HAL example: begin");

    for (index = 0U; index < EXAMPLE_SPI_TRANSFER_LEN; index++) {
        tx_buf[index] = (uint8_t)((0x5AU + (index * 3U)) & 0xFFU);
    }
    (void)memset(rx_buf, 0, sizeof(rx_buf));

    hal_spi_config_struct_init(&config);
    config.instance = EXAMPLE_SPI_INSTANCE;
    config.clock_hz = EXAMPLE_SPI_CLOCK_HZ;
    config.bits_per_word = EXAMPLE_SPI_BITS_PER_WORD;
    config.hardware_chip_select = EXAMPLE_SPI_HARDWARE_CHIP_SELECT;
    config.tx_endian = HAL_SPI_ENDIAN_MSB_FIRST;
    config.rx_endian = HAL_SPI_ENDIAN_MSB_FIRST;
    config.clock_phase = HAL_SPI_CLOCK_PHASE_FIRST_EDGE;
    config.clock_polarity = HAL_SPI_CLOCK_POLARITY_LOW;
    config.loopback = false;

    ret = hal_spi_init(&handle, &config);
    if (ret != IM_OK) {
        goto out;
    }
    handle_ready = true;

    ret = hal_spi_user_data_set(&handle, &transfer_ctx);
    if (ret != IM_OK) {
        goto out;
    }

    ret = hal_spi_callback_register(&handle,
                                    HAL_SPI_CALLBACK_RX_READY,
                                    example_spi_service);
    if (ret != IM_OK) {
        goto out;
    }
    ret = hal_spi_callback_register(&handle,
                                    HAL_SPI_CALLBACK_END,
                                    example_spi_service);
    if (ret != IM_OK) {
        goto out;
    }
    ret = hal_spi_callback_register(&handle,
                                    HAL_SPI_CALLBACK_ERROR,
                                    example_spi_error);
    if (ret != IM_OK) {
        goto out;
    }

    ret = sys_irq_request(irq_id, example_spi_irq_entry, "spi_example", &handle);
    if (ret != IM_OK) {
        goto out;
    }
    irq_registered = true;

    ret = sys_irq_enable(irq_id);
    if (ret != IM_OK) {
        goto out;
    }
    irq_enabled = true;

    ret = example_spi_transfer_start(&transfer_ctx,
                                     &handle,
                                     tx_buf,
                                     rx_buf,
                                     EXAMPLE_SPI_TRANSFER_LEN);
    if (ret == IM_OK) {
        ret = example_spi_wait_done(&transfer_ctx);
    }
    if (ret == IM_OK) {
        ret = example_spi_verify(tx_buf, rx_buf, EXAMPLE_SPI_TRANSFER_LEN);
    }

out:
    example_spi_irq_cleanup(irq_id, irq_enabled, irq_registered);
    if (handle_ready) {
        example_spi_transfer_cleanup(&handle);
        (void)hal_spi_deinit(&handle);
    }

    if (ret == IM_OK) {
        IM_LOGI("SPI HAL example: done");
    } else {
        IM_LOGE("SPI HAL example: failed ret=%d", (int)ret);
    }

    return ret;
}
