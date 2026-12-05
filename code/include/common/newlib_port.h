/**
 * @file newlib_port.h
 * @brief SDK newlib port helper interfaces.
 */
#ifndef IM_NEWLIB_PORT_H
#define IM_NEWLIB_PORT_H

#include <stddef.h>
#include <sys/types.h>

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief Write data for newlib stdout and stderr file descriptors.
 *
 * The SDK provides a weak default implementation that writes through the
 * configured console driver. Board or application code may override this
 * symbol when standard output needs to be routed to another device.
 *
 * @param ptr Pointer to the bytes to write. It may be NULL only when len is 0.
 * @param len Number of bytes to write.
 *
 * @return Number of bytes written on success, or -1 on failure. The weak
 *         default implementation records an SDK errno value before returning
 *         -1.
 *
 * @note This function is called from newlib syscall glue. Avoid calling stdio
 *       APIs from an override to prevent recursion.
 * @note The default implementation is blocking for the duration required by
 *       the selected console driver.
 */
ssize_t newlib_port_stdout_write(const void *ptr, size_t len);

/**
 * @brief Read data for the newlib stdin file descriptor.
 *
 * The SDK provides a weak default implementation that reads through the
 * configured console driver. Board or application code may override this
 * symbol when standard input needs to be routed to another device.
 *
 * @param ptr Pointer to the receive buffer. It may be NULL only when len is 0.
 * @param len Maximum number of bytes to read.
 *
 * @return Number of bytes read on success, or -1 on failure. The weak default
 *         implementation records an SDK errno value before returning -1. A
 *         short positive read may be returned if an error occurs after some
 *         bytes have already been received.
 *
 * @note This function is called from newlib syscall glue. Avoid calling stdio
 *       APIs from an override to prevent recursion.
 * @note The default implementation waits until data is available from the
 *       selected console driver.
 */
ssize_t newlib_port_stdin_read(void *ptr, size_t len);

#ifdef __cplusplus
}
#endif

#endif /* IM_NEWLIB_PORT_H */
