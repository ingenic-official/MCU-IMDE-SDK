#include "im_uart.h"

#include "im_log.h"

#include <stdint.h>

#define EXAMPLE_UART_PORT HAL_UART_PORT_1
#define EXAMPLE_UART_BAUD_RATE_BPS 115200U
#define EXAMPLE_UART_TIMEOUT_MS 1000U

static im_uart_t s_example_uart;

static void example_uart_callback(im_uart_t *dev,
                                  im_uart_event_t event,
                                  error_code_t status,
                                  void *user_data)
{
    (void)dev;
    (void)user_data;
    IM_LOGI("UART MID example: event=%u status=%d", (unsigned int)event, (int)status);
}

error_code_t example_uart_mid_loopback_run(void)
{
    static const uint8_t tx_data[] = "UART MID loopback\r\n";
    uint8_t rx_data[sizeof(tx_data)];
    im_uart_config_t config;
    error_code_t ret;

    im_uart_config_struct_init(&config);
    config.hal_config.port_id = EXAMPLE_UART_PORT;
    config.hal_config.baud_rate_bps = EXAMPLE_UART_BAUD_RATE_BPS;
    config.hal_config.loop_mode = true;
    config.tx_mode = IM_UART_TRANSFER_IRQ;
    config.rx_mode = IM_UART_TRANSFER_IRQ;
    config.timeout_ms = EXAMPLE_UART_TIMEOUT_MS;
    config.callback = example_uart_callback;

    ret = im_uart_init(&s_example_uart, &config);
    if (ret != IM_OK) {
        return ret;
    }
    ret = im_uart_send_timeout(&s_example_uart,
                               tx_data,
                               sizeof(tx_data),
                               EXAMPLE_UART_TIMEOUT_MS);
    if (ret == IM_OK) {
        ret = im_uart_receive_timeout(&s_example_uart,
                                      rx_data,
                                      sizeof(rx_data),
                                      EXAMPLE_UART_TIMEOUT_MS);
    }
    (void)im_uart_deinit(&s_example_uart);
    return ret;
}
