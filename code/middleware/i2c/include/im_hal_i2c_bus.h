/**
 * @file im_hal_i2c_bus.h
 * @brief HAL I2C backend registration for I2C middleware.
 */
#ifndef IM_HAL_I2C_BUS_H
#define IM_HAL_I2C_BUS_H

#include "hal_i2c.h"
#include "im_i2c_bus.h"

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief Register an I2C HAL configuration with I2C middleware.
 * @param bus Caller-owned I2C backend bus object.
 * @param bus_id Unique I2C bus identifier.
 * @param name Persistent descriptive bus name.
 * @param i2c_init I2C HAL configuration copied into the bus context.
 * @return IM_OK on success, otherwise an error code.
 * @note Successful registration initializes the HAL backend. The caller must
 *       keep @p bus valid until it is unregistered.
 */
error_code_t im_hal_i2c_bus_register(im_i2c_bus_t *bus,
                                     uint8_t bus_id,
                                     const char *name,
                                     hal_i2c_init_t *i2c_init);

/**
 * @brief Unregister an I2C HAL backend bus.
 * @param bus Registered I2C HAL backend bus.
 * @return IM_OK on success, otherwise an error code.
 */
error_code_t im_hal_i2c_bus_unregister(im_i2c_bus_t *bus);

#ifdef __cplusplus
}
#endif

#endif /* IM_HAL_I2C_BUS_H */
