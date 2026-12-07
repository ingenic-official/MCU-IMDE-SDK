/**
 * @file im_i2c_dev.h
 * @brief Device-oriented synchronous I2C master APIs.
 */
#ifndef IM_I2C_DEV_H
#define IM_I2C_DEV_H

#include <stddef.h>
#include <stdint.h>

#include "im_error.h"

#ifdef __cplusplus
extern "C" {
#endif

/** @brief Maximum messages in one I2C transaction. */
#define IM_I2C_MAX_MESSAGE_COUNT 8U
/** @brief Maximum supported 7-bit I2C target address. */
#define IM_I2C_ADDRESS_7BIT_MAX  0x7FU

/** @brief Direction of one I2C master message. */
typedef enum {
    IM_I2C_DIRECTION_WRITE = 0U,
    IM_I2C_DIRECTION_READ = 1U,
} im_i2c_direction_t;

/** @brief One non-empty message in a synchronous I2C master transaction. */
typedef struct {
    im_i2c_direction_t direction;
    const uint8_t *write_data;
    uint8_t *read_data;
    size_t data_len;
} im_i2c_msg_t;

/** @brief Registered I2C target device. */
typedef struct im_i2c_device im_i2c_device_t;

/**
 * @brief Register one 7-bit target device on a registered I2C bus.
 * @param device_out Receives the registered device handle.
 * @param bus_id Registered I2C bus identifier.
 * @param address 7-bit target address.
 * @param name Persistent descriptive device name.
 * @return IM_OK on success, otherwise an error code.
 */
error_code_t im_i2c_device_register(im_i2c_device_t **device_out,
                                    uint8_t bus_id,
                                    uint8_t address,
                                    const char *name);

/**
 * @brief Remove a registered I2C target device.
 * @param device Device returned by im_i2c_device_register().
 * @return IM_OK on success, otherwise an error code.
 */
error_code_t im_i2c_device_unregister(im_i2c_device_t *device);

/**
 * @brief Transfer one or more messages to a registered I2C target.
 * @param device Registered target device.
 * @param msgs Message array describing the transaction.
 * @param msg_count Number of non-empty messages, from 1 through
 *        IM_I2C_MAX_MESSAGE_COUNT.
 * @param timeout_ms Timeout for the complete transaction. Must be non-zero.
 * @return IM_OK on success, otherwise an error code.
 */
error_code_t im_i2c_device_transfer(im_i2c_device_t *device,
                                    const im_i2c_msg_t *msgs,
                                    size_t msg_count,
                                    uint32_t timeout_ms);

/**
 * @brief Probe a registered I2C target.
 * @param device Registered target device.
 * @param timeout_ms Timeout for the complete transaction. Must be non-zero.
 * @return IM_OK when the target acknowledges, otherwise an error code.
 */
error_code_t im_i2c_device_probe(im_i2c_device_t *device, uint32_t timeout_ms);

#ifdef __cplusplus
}
#endif

#endif /* IM_I2C_DEV_H */
