#include "driver_console.h"

#include <stdbool.h>
#include <string.h>

#include "im_config.h"

#ifndef CONFIG_DRIVER_CONSOLE_UART_PREINITIALIZED
#define CONFIG_DRIVER_CONSOLE_UART_PREINITIALIZED 0
#endif

#define DRIVER_CONSOLE_UART_BAUD_RATE_BPS CONFIG_DRIVER_CONSOLE_UART_BAUD_RATE_BPS

#if defined(CONFIG_DRIVER_CONSOLE_UART1)
#define DRIVER_CONSOLE_UART_PORT HAL_UART_PORT_1
#else
#define DRIVER_CONSOLE_UART_PORT HAL_UART_PORT_0
#endif

#if defined(CONFIG_MIDDLEWARE_UART)
#include "im_uart.h"

static im_uart_t s_console_uart;

static bool console_port_is_ready(void)
{
    return s_console_uart.hal_handle.is_initialized;
}

static error_code_t console_port_init(void)
{
    im_uart_config_t config;

    im_uart_config_struct_init(&config);
    config.hal_config.port_id = DRIVER_CONSOLE_UART_PORT;
    config.hal_config.baud_rate_bps = DRIVER_CONSOLE_UART_BAUD_RATE_BPS;
    config.hal_config.preinitialized =
        (CONFIG_DRIVER_CONSOLE_UART_PREINITIALIZED != 0);

    return im_uart_init(&s_console_uart, &config);
}

static error_code_t console_port_write(const uint8_t *data, size_t data_len)
{
    return im_uart_send_timeout(&s_console_uart,
                                data,
                                data_len,
                                IM_UART_DEFAULT_TIMEOUT_MS);
}

static error_code_t console_port_read_byte(uint8_t *data_out)
{
    error_code_t ret;
    size_t fifo_size;

    ret = im_uart_rx_fifo_count_get(&s_console_uart, &fifo_size);
    if (ret != IM_OK) {
        return ret;
    }
    if (fifo_size == 0U) {
        return IM_ERR_NOT_READY;
    }

    *data_out = im_uart_get_char_timeout(&s_console_uart, 1U);
    return IM_OK;
}
#else
#include "hal_uart.h"

static hal_uart_handle_t s_console_uart;

#define DRIVER_CONSOLE_TX_POLL_TIMEOUT  100000U

static error_code_t console_wait_tx_idle(hal_uart_handle_t *handle)
{
    error_code_t ret;
    uint32_t status;
    uint32_t timeout = DRIVER_CONSOLE_TX_POLL_TIMEOUT;

    while (timeout != 0U) {
        ret = hal_uart_status_get(handle, &status);
        if (ret != IM_OK) {
            return ret;
        }
        if ((status & (uint32_t)HAL_UART_STATUS_TX_IDLE) != 0U) {
            return IM_OK;
        }
        timeout--;
    }

    return IM_ERR_TIMEOUT;
}

static bool console_port_is_ready(void)
{
    return s_console_uart.is_initialized;
}

static error_code_t console_port_init(void)
{
    hal_uart_config_t config;
    error_code_t ret;

    hal_uart_config_struct_init(&config);
    config.port_id = DRIVER_CONSOLE_UART_PORT;
    config.baud_rate_bps = DRIVER_CONSOLE_UART_BAUD_RATE_BPS;
    config.preinitialized = (CONFIG_DRIVER_CONSOLE_UART_PREINITIALIZED != 0);

#if CONFIG_DRIVER_CONSOLE_UART_PREINITIALIZED
    ret = hal_uart_bind(&s_console_uart, &config);
#else
    ret = hal_uart_init(&s_console_uart, &config);
    if (ret == IM_OK) {
        ret = hal_uart_enable(&s_console_uart);
    }
#endif

    return ret;
}

static error_code_t console_port_write(const uint8_t *data, size_t data_len)
{
    for (size_t index = 0U; index < data_len; index++) {
        uint32_t timeout = DRIVER_CONSOLE_TX_POLL_TIMEOUT;

        while (hal_uart_fifo_write(&s_console_uart, data[index]) != IM_OK) {
            if (timeout == 0U) {
                return IM_ERR_TIMEOUT;
            }
            timeout--;
        }
    }

    return console_wait_tx_idle(&s_console_uart);
}

static error_code_t console_port_read_byte(uint8_t *data_out)
{
    error_code_t ret;
    hal_uart_fifo_level_t level;

    ret = hal_uart_fifo_level_get(&s_console_uart, &level);
    if (ret != IM_OK) {
        return ret;
    }
    if (level.rx_count == 0U) {
        return IM_ERR_NOT_READY;
    }

    return hal_uart_fifo_read(&s_console_uart, data_out);
}
#endif

static error_code_t console_write_with_crlf(const uint8_t *data,
                                            size_t data_len)
{
    static const uint8_t crlf[] = {'\r', '\n'};
    /* Keep CR state across calls so split "\r" and "\n" stays unchanged. */
    static bool last_char_was_cr;
    bool previous_char_was_cr = last_char_was_cr;
    size_t segment_start = 0U;
    error_code_t ret;

    for (size_t index = 0U; index < data_len; index++) {
        if ((data[index] == '\n') && !previous_char_was_cr) {
            if (index > segment_start) {
                ret = console_port_write(&data[segment_start],
                                         index - segment_start);
                if (ret != IM_OK) {
                    return ret;
                }
            }

            ret = console_port_write(crlf, sizeof(crlf));
            if (ret != IM_OK) {
                return ret;
            }
            segment_start = index + 1U;
        }

        previous_char_was_cr = (data[index] == '\r');
    }

    if (segment_start < data_len) {
        ret = console_port_write(&data[segment_start],
                                 data_len - segment_start);
        if (ret != IM_OK) {
            return ret;
        }
    }

    last_char_was_cr = previous_char_was_cr;
    return IM_OK;
}

error_code_t driver_console_init(void)
{
    error_code_t ret;

    if (console_port_is_ready()) {
        return IM_OK;
    }

    ret = console_port_init();

    if ((ret == IM_ERR_BUSY) && console_port_is_ready()) {
        return IM_OK;
    }

    return ret;
}

error_code_t driver_console_write(const char *string)
{
    if (string == NULL) {
        return IM_ERR_INVALID_PARAM;
    }

    return driver_console_write_buffer((const uint8_t *)string,
                                       strlen(string));
}

error_code_t driver_console_write_buffer(const uint8_t *data, size_t data_len)
{
    error_code_t ret;

    if ((data == NULL) && (data_len != 0U)) {
        return IM_ERR_INVALID_PARAM;
    }

    if (data_len == 0U) {
        return IM_OK;
    }

    ret = driver_console_init();
    if (ret != IM_OK) {
        return ret;
    }

    return console_write_with_crlf(data, data_len);
}

error_code_t driver_console_read_byte(uint8_t *data_out)
{
    error_code_t ret;

    if (data_out == NULL) {
        return IM_ERR_INVALID_PARAM;
    }

    ret = driver_console_init();
    if (ret != IM_OK) {
        return ret;
    }

    return console_port_read_byte(data_out);
}
