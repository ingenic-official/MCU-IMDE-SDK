/**
 * @file im_hal_i2c_bus.c
 * @brief HAL I2C bus adapter for the I2C middleware.
 */

#include "im_hal_i2c_bus.h"

#include "im_i2c.h"

static error_code_t im_hal_i2c_bus_init(void *context)
{
    return im_i2c_init(context);
}

static error_code_t im_hal_i2c_bus_deinit(void *context)
{
    return im_i2c_deinit(context);
}

static error_code_t im_hal_i2c_bus_transfer(void *context,
                                            uint8_t address,
                                            const im_i2c_msg_t *msgs,
                                            size_t msg_count,
                                            uint32_t timeout_ms)
{
    return im_i2c_transfer(context, address, msgs, msg_count, timeout_ms);
}

static error_code_t im_hal_i2c_bus_probe(void *context, uint8_t address, uint32_t timeout_ms)
{
    return im_i2c_probe(context, address, timeout_ms);
}

static const im_i2c_bus_ops_t s_im_hal_i2c_bus_ops = {
    .init = im_hal_i2c_bus_init,
    .deinit = im_hal_i2c_bus_deinit,
    .transfer = im_hal_i2c_bus_transfer,
    .probe = im_hal_i2c_bus_probe,
};

error_code_t im_hal_i2c_bus_register(im_i2c_bus_t *bus,
                                     uint8_t bus_id,
                                     const char *name,
                                     hal_i2c_init_t *i2c_init)
{
    void *context;
    error_code_t ret;

    ret = im_i2c_create(i2c_init, &context);
    if (ret != IM_OK) {
        return ret;
    }

    ret = im_i2c_bus_register(bus, bus_id, name, &s_im_hal_i2c_bus_ops, context);
    if (ret != IM_OK) {
        im_i2c_destroy(context);
    }
    return ret;
}

error_code_t im_hal_i2c_bus_unregister(im_i2c_bus_t *bus)
{
    void *context;
    error_code_t ret;

    if (bus == NULL) {
        return IM_ERR_INVALID_PARAM;
    }

    context = bus->context;
    ret = im_i2c_bus_unregister(bus);
    if (ret == IM_OK) {
        im_i2c_destroy(context);
    }
    return ret;
}
