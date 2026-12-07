/**
 * @file driver_console.h
 * @brief Common SDK console driver interfaces.
 */
#ifndef DRIVER_CONSOLE_H
#define DRIVER_CONSOLE_H

#include <stddef.h>
#include <stdint.h>

#include "im_error.h"

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief Initialize the SDK console backend.
 * @return IM_OK on success, otherwise an error code.
 * @note The console uses the UART and baud rate selected by
 *       CONFIG_DRIVER_CONSOLE_UARTx and
 *       CONFIG_DRIVER_CONSOLE_UART_BAUD_RATE_BPS. The implementation brings the
 *       port up itself unless CONFIG_DRIVER_CONSOLE_UART_PREINITIALIZED is
 *       selected, in which case an earlier stage must already have configured
 *       the clock, the baud rate and the pinmux. Board-level pinmux setup must
 *       be completed before calling this function. The implementation
 *       serializes concurrent first-use initialization of the singleton
 *       console instance.
 */
error_code_t driver_console_init(void);

/**
 * @brief Write a zero-terminated string to the SDK console.
 * @param string Zero-terminated string. It must not be NULL.
 * @return IM_OK on success, otherwise an error code.
 * @note This function blocks until the bytes are accepted by the UART HAL, then
 *       flushes the console output path before returning. A line feed that is
 *       not already preceded by a carriage return is emitted as "\r\n".
 */
error_code_t driver_console_write(const char *string);

/**
 * @brief Write one byte buffer to the SDK console.
 * @param data Input byte buffer. It may be NULL only when data_len is 0.
 * @param data_len Buffer length in bytes.
 * @return IM_OK on success, otherwise an error code.
 * @note This function blocks until all bytes have been transmitted. A line
 *       feed that is not already preceded by a carriage return is emitted as
 *       "\r\n".
 */
error_code_t driver_console_write_buffer(const uint8_t *data, size_t data_len);

/**
 * @brief Read one byte from the SDK console.
 * @param data_out Output byte storage. It must not be NULL.
 * @return IM_OK on success, otherwise an error code.
 * @note Returns IM_ERR_NOT_READY when no byte is available.
 */
error_code_t driver_console_read_byte(uint8_t *data_out);

#ifdef __cplusplus
}
#endif

#endif /* DRIVER_CONSOLE_H */
