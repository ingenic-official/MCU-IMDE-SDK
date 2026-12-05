/**
 * @file im_i2c.h
 * @brief Hardware I2C backend operations for the I2C bus adapter.
 *
 * This layer owns the HAL callback, SoC IRQ lifecycle, task waiter, master
 * transaction timeout, and abort recovery. It is used by im_hal_i2c_bus.c;
 * device drivers must use im_i2c_device_transfer() and
 * im_i2c_device_probe() instead.
 */
#ifndef IM_I2C_H
#define IM_I2C_H

#include "hal_i2c.h"
#include "im_i2c_bus.h"

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief Allocate a HAL I2C backend context.
 * @param i2c_init Persistent HAL configuration for one I2C controller.
 * @param context_out Receives the allocated backend context.
 * @return IM_OK on success, IM_ERR_NO_MEMORY on allocation failure, otherwise
 *         an error code.
 */
error_code_t im_i2c_create(hal_i2c_init_t *i2c_init, void **context_out);

/**
 * @brief Release a backend context created by im_i2c_create().
 * @param context Idle backend context to release.
 */
void im_i2c_destroy(void *context);

/**
 * @brief Initialize HAL hardware, callback, waiter, and SoC IRQ resources.
 * @param context Backend context created by im_i2c_create().
 * @return IM_OK on success, otherwise an error code.
 */
error_code_t im_i2c_init(void *context);

/**
 * @brief Release SoC IRQ resources and deinitialize the HAL controller.
 * @param context Initialized backend context.
 * @return IM_OK on success, otherwise an error code.
 */
error_code_t im_i2c_deinit(void *context);

/**
 * @brief Execute one synchronous middleware transaction through HAL I2C.
 * @param context Initialized backend context.
 * @param address 7-bit I2C target address.
 * @param msgs Non-empty transaction message array.
 * @param msg_count Number of messages in the transaction.
 * @param timeout_ms Timeout for the complete transaction.
 * @return IM_OK on success, otherwise an error code.
 * @note This function waits in task context. On timeout it aborts the HAL
 *       transfer before returning IM_ERR_TIMEOUT.
 */
error_code_t im_i2c_transfer(void *context,
                             uint8_t address,
                             const im_i2c_msg_t *msgs,
                             size_t msg_count,
                             uint32_t timeout_ms);

/**
 * @brief Probe one 7-bit target through the HAL I2C backend.
 * @param context Initialized backend context.
 * @param address 7-bit I2C target address.
 * @param timeout_ms Timeout for the complete probe transaction.
 * @return IM_OK when the target acknowledges, otherwise an error code.
 */
error_code_t im_i2c_probe(void *context, uint8_t address, uint32_t timeout_ms);

#ifdef __cplusplus
}
#endif

#endif /* IM_I2C_H */
