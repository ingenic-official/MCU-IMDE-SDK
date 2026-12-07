/**
 * @file main.c
 * @brief UART middleware loopback example.
 */

#include "im_uart.h"

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>

#include "im_error.h"
#include "im_log.h"
#include "im_time.h"

#define UART_EXAMPLE_PORT                HAL_UART_PORT_2
#define UART_EXAMPLE_BAUD_RATE_BPS       115200U
#define UART_EXAMPLE_TIMEOUT_MS          2000U
#define UART_EXAMPLE_POLL_LENGTH         32U
#define UART_EXAMPLE_IRQ_LENGTH          32U
#define UART_EXAMPLE_DMA_LENGTH          128U
#define UART_EXAMPLE_DMA_BUFFER_SIZE     256U

typedef struct {
    volatile uint32_t event_mask;
} uart_example_event_log_t;

static uint8_t s_uart_example_tx[UART_EXAMPLE_DMA_LENGTH];
static uint8_t s_uart_example_rx[UART_EXAMPLE_DMA_LENGTH];
static uint8_t s_uart_example_dma_buffer[UART_EXAMPLE_DMA_BUFFER_SIZE]
    __attribute__((aligned(IM_UART_RX_DMA_BUFFER_ALIGN)));

static void uart_example_callback(im_uart_t *dev,
                                  im_uart_event_t event,
                                  error_code_t status,
                                  void *user_data)
{
    uart_example_event_log_t *events = (uart_example_event_log_t *)user_data;

    (void)dev;
    (void)status;
    if (events != NULL) {
        events->event_mask |= 1U << (uint32_t)event;
    }
}

static void uart_example_fill(uint8_t *buffer, size_t length, uint8_t seed)
{
    size_t index;

    for (index = 0U; index < length; index++) {
        buffer[index] = (uint8_t)((seed + index * 37U) & 0xFFU);
    }
}

static error_code_t uart_example_verify(const char *name,
                                        const uint8_t *expected,
                                        const uint8_t *actual,
                                        size_t length)
{
    size_t index;

    for (index = 0U; index < length; index++) {
        if (expected[index] != actual[index]) {
            IM_LOGE("UART MID example: %s mismatch offset=%u exp=0x%02x got=0x%02x",
                    name,
                    (unsigned int)index,
                    (unsigned int)expected[index],
                    (unsigned int)actual[index]);
            return IM_ERR_IO;
        }
    }

    IM_LOGI("UART MID example: %s verify ok", name);
    return IM_OK;
}

static void uart_example_config_init(im_uart_config_t *config,
                                     im_uart_transfer_mode_t mode,
                                     uart_example_event_log_t *events)
{
    im_uart_config_struct_init(config);
    config->hal_config.port_id = UART_EXAMPLE_PORT;
    config->hal_config.baud_rate_bps = UART_EXAMPLE_BAUD_RATE_BPS;
    config->hal_config.data_bits = 8U;
    config->hal_config.stop_bits = 1U;
    config->hal_config.parity = HAL_UART_PARITY_NONE;
    config->hal_config.flow_control = HAL_UART_FLOW_CONTROL_NONE;
    config->hal_config.loop_mode = true;
    config->hal_config.fifo_enable = true;
    config->tx_mode = mode;
    config->rx_mode = mode;
    config->timeout_ms = UART_EXAMPLE_TIMEOUT_MS;
    config->callback = uart_example_callback;
    config->user_data = events;
}

static error_code_t uart_example_poll_transfer(void)
{
    im_uart_t uart;
    im_uart_config_t config;
    uart_example_event_log_t events = {0U};
    bool initialized = false;
    error_code_t ret;

    uart_example_config_init(&config, IM_UART_TRANSFER_POLLING, &events);
    uart_example_fill(s_uart_example_tx, UART_EXAMPLE_POLL_LENGTH, 0x35U);
    (void)memset(s_uart_example_rx, 0, UART_EXAMPLE_POLL_LENGTH);

    ret = im_uart_init(&uart, &config);
    initialized = (ret == IM_OK);
    if (ret == IM_OK) {
        ret = im_uart_send_timeout(&uart,
                                   s_uart_example_tx,
                                   UART_EXAMPLE_POLL_LENGTH,
                                   UART_EXAMPLE_TIMEOUT_MS);
    }
    if (ret == IM_OK) {
        ret = im_uart_receive_timeout(&uart,
                                      s_uart_example_rx,
                                      UART_EXAMPLE_POLL_LENGTH,
                                      UART_EXAMPLE_TIMEOUT_MS);
    }
    if (ret == IM_OK) {
        ret = uart_example_verify("polling loopback",
                                  s_uart_example_tx,
                                  s_uart_example_rx,
                                  UART_EXAMPLE_POLL_LENGTH);
    }

    if (initialized) {
        error_code_t deinit_ret = im_uart_deinit(&uart);

        if ((ret == IM_OK) && (deinit_ret != IM_OK)) {
            ret = deinit_ret;
        }
    }
    return ret;
}

static error_code_t uart_example_irq_transfer(void)
{
    im_uart_t uart;
    im_uart_config_t config;
    uart_example_event_log_t events = {0U};
    bool initialized = false;
    error_code_t ret;

    uart_example_config_init(&config, IM_UART_TRANSFER_IRQ, &events);
    uart_example_fill(s_uart_example_tx, UART_EXAMPLE_IRQ_LENGTH, 0xA7U);
    (void)memset(s_uart_example_rx, 0, UART_EXAMPLE_IRQ_LENGTH);

    ret = im_uart_init(&uart, &config);
    initialized = (ret == IM_OK);
    if (ret == IM_OK) {
        ret = im_uart_send_timeout(&uart,
                                   s_uart_example_tx,
                                   UART_EXAMPLE_IRQ_LENGTH,
                                   UART_EXAMPLE_TIMEOUT_MS);
    }
    if (ret == IM_OK) {
        ret = im_uart_receive_timeout(&uart,
                                      s_uart_example_rx,
                                      UART_EXAMPLE_IRQ_LENGTH,
                                      UART_EXAMPLE_TIMEOUT_MS);
    }
    if ((ret == IM_OK) &&
        ((events.event_mask & (1U << (uint32_t)IM_UART_EVENT_TX_DONE)) != 0U) &&
        ((events.event_mask & (1U << (uint32_t)IM_UART_EVENT_RX_DONE)) != 0U)) {
        ret = uart_example_verify("IRQ loopback",
                                  s_uart_example_tx,
                                  s_uart_example_rx,
                                  UART_EXAMPLE_IRQ_LENGTH);
    } else if (ret == IM_OK) {
        IM_LOGE("UART MID example: IRQ completion check failed events=0x%x",
                (unsigned int)events.event_mask);
        ret = IM_ERR_NOT_READY;
    }

    if (initialized) {
        error_code_t deinit_ret = im_uart_deinit(&uart);

        if ((ret == IM_OK) && (deinit_ret != IM_OK)) {
            ret = deinit_ret;
        }
    }
    return ret;
}

static error_code_t uart_example_dma_stream(void)
{
    im_uart_t uart;
    im_uart_config_t config;
    im_uart_rx_stream_config_t stream_config;
    uart_example_event_log_t events = {0U};
    size_t copied = 0U;
    uint32_t start_ms;
    error_code_t ret;

    uart_example_config_init(&config, IM_UART_TRANSFER_IRQ, &events);
    uart_example_fill(s_uart_example_tx, UART_EXAMPLE_DMA_LENGTH, 0xD3U);
    (void)memset(s_uart_example_rx, 0, UART_EXAMPLE_DMA_LENGTH);
    (void)memset(s_uart_example_dma_buffer, 0, sizeof(s_uart_example_dma_buffer));

    ret = im_uart_init(&uart, &config);
    if (ret != IM_OK) {
        return ret;
    }

    stream_config.buffer = s_uart_example_dma_buffer;
    stream_config.buffer_size = sizeof(s_uart_example_dma_buffer);
    stream_config.manage_cache = true;
    ret = im_uart_rx_stream_start(&uart, &stream_config);
    if (ret == IM_OK) {
        ret = im_uart_send_timeout(&uart,
                                   s_uart_example_tx,
                                   UART_EXAMPLE_DMA_LENGTH,
                                   UART_EXAMPLE_TIMEOUT_MS);
    }

    start_ms = sys_time_get_ms();
    while ((ret == IM_OK) && (copied < UART_EXAMPLE_DMA_LENGTH)) {
        size_t read_len = 0U;

        ret = im_uart_rx_stream_read(&uart,
                                     &s_uart_example_rx[copied],
                                     UART_EXAMPLE_DMA_LENGTH - copied,
                                     &read_len);
        copied += read_len;
        if ((ret == IM_OK) && (copied < UART_EXAMPLE_DMA_LENGTH) &&
            ((uint32_t)(sys_time_get_ms() - start_ms) >= UART_EXAMPLE_TIMEOUT_MS)) {
            ret = IM_ERR_TIMEOUT;
        }
    }
    if ((ret == IM_OK) && (copied == UART_EXAMPLE_DMA_LENGTH)) {
        ret = uart_example_verify("RX DMA stream loopback",
                                  s_uart_example_tx,
                                  s_uart_example_rx,
                                  UART_EXAMPLE_DMA_LENGTH);
    }

    (void)im_uart_rx_stream_stop(&uart);
    {
        error_code_t deinit_ret = im_uart_deinit(&uart);

        if ((ret == IM_OK) && (deinit_ret != IM_OK)) {
            ret = deinit_ret;
        }
    }
    return ret;
}

static error_code_t uart_example_run(void)
{
    error_code_t ret;

    IM_LOGI("UART MID example: begin port=%u baud=%u loopback=1",
            (unsigned int)UART_EXAMPLE_PORT,
            (unsigned int)UART_EXAMPLE_BAUD_RATE_BPS);

    ret = uart_example_poll_transfer();
    if (ret != IM_OK) {
        return ret;
    }
    ret = uart_example_irq_transfer();
    if (ret != IM_OK) {
        return ret;
    }
    ret = uart_example_dma_stream();
    if (ret == IM_OK) {
        IM_LOGI("UART MID example: done");
    }
    return ret;
}

int main(void)
{
    error_code_t ret = uart_example_run();

    if (ret != IM_OK) {
        IM_LOGE("UART MID example: exit ret=%d", (int)ret);
    }
    return (int)ret;
}
