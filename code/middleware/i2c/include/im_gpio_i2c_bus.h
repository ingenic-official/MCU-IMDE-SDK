/**
 * @file im_gpio_i2c_bus.h
 * @brief GPIO I2C backend registration for I2C middleware.
 */
#ifndef IM_GPIO_I2C_BUS_H
#define IM_GPIO_I2C_BUS_H

#include "im_gpio_i2c.h"
#include "im_i2c_bus.h"

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief Register a GPIO I2C backend bus with I2C middleware.
 * @param bus Caller-owned I2C backend bus object.
 * @param bus_id Unique I2C bus identifier.
 * @param name Persistent descriptive bus name.
 * @param gpio_bus GPIO I2C timing handle.
 * @return IM_OK on success, otherwise an error code.
 * @note BSP pinmux owns the GPIO pins. This function does not request,
 *       configure, or release either pin. The backend is initialized as part
 *       of successful registration.
 */
error_code_t im_gpio_i2c_bus_register(im_i2c_bus_t *bus,
                                      uint8_t bus_id,
                                      const char *name,
                                      im_gpio_i2c_t *gpio_bus);

/**
 * @brief Unregister a GPIO I2C backend bus.
 * @param bus Registered GPIO I2C backend bus.
 * @return IM_OK on success, otherwise an error code.
 */
error_code_t im_gpio_i2c_bus_unregister(im_i2c_bus_t *bus);

#ifdef __cplusplus
}
#endif

#endif /* IM_GPIO_I2C_BUS_H */
