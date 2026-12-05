/**
 * @file im_gpio_i2c_bus.c
 * @brief GPIO I2C bus adapter for the I2C middleware.
 */

#include "im_gpio_i2c_bus.h"

static error_code_t im_gpio_i2c_bus_init(void *context)
{
    return im_gpio_i2c_init((im_gpio_i2c_t *)context);
}

static error_code_t im_gpio_i2c_bus_deinit(void *context)
{
    return im_gpio_i2c_deinit((im_gpio_i2c_t *)context);
}

static error_code_t im_gpio_i2c_bus_transfer(void *context, uint8_t address,
                                             const im_i2c_msg_t *msgs, size_t msg_count,
                                             uint32_t timeout_ms)
{
    im_gpio_i2c_msg_t gpio_msgs[IM_I2C_MAX_MESSAGE_COUNT];
    error_code_t ret;
    size_t index;

    for (index = 0U; index < msg_count; index++) {
        gpio_msgs[index].direction = (msgs[index].direction == IM_I2C_DIRECTION_READ) ?
                                     IM_GPIO_I2C_DIRECTION_READ : IM_GPIO_I2C_DIRECTION_WRITE;
        gpio_msgs[index].write_data = msgs[index].write_data;
        gpio_msgs[index].read_data = msgs[index].read_data;
        gpio_msgs[index].data_len = msgs[index].data_len;
    }

    ret = im_gpio_i2c_master_transfer((im_gpio_i2c_t *)context, address, gpio_msgs, msg_count,
                                      timeout_ms);
    if (ret == IM_ERR_TIMEOUT) {
        error_code_t recover_ret = im_gpio_i2c_recover((im_gpio_i2c_t *)context, timeout_ms);

        if (recover_ret != IM_OK) {
            return recover_ret;
        }
    }
    return ret;
}

static error_code_t im_gpio_i2c_bus_probe(void *context, uint8_t address,
                                          uint32_t timeout_ms)
{
    uint8_t probe_data;
    const im_i2c_msg_t msg = {
        .direction = IM_I2C_DIRECTION_READ,
        .write_data = NULL,
        .read_data = &probe_data,
        .data_len = 1U,
    };

    return im_gpio_i2c_bus_transfer(context, address, &msg, 1U, timeout_ms);
}

static const im_i2c_bus_ops_t s_im_gpio_i2c_bus_ops = {
    .init = im_gpio_i2c_bus_init,
    .deinit = im_gpio_i2c_bus_deinit,
    .transfer = im_gpio_i2c_bus_transfer,
    .probe = im_gpio_i2c_bus_probe,
};

error_code_t im_gpio_i2c_bus_register(im_i2c_bus_t *bus,
                                      uint8_t bus_id,
                                      const char *name,
                                      im_gpio_i2c_t *gpio_bus)
{
    if (gpio_bus == NULL) {
        return IM_ERR_INVALID_PARAM;
    }

    return im_i2c_bus_register(bus, bus_id, name, &s_im_gpio_i2c_bus_ops, gpio_bus);
}

error_code_t im_gpio_i2c_bus_unregister(im_i2c_bus_t *bus)
{
    return im_i2c_bus_unregister(bus);
}
