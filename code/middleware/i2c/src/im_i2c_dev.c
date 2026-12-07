/**
 * @file im_i2c_dev.c
 * @brief I2C bus and device registry for middleware clients.
 */

#include "im_i2c_bus.h"

#include <stdbool.h>
#include <stdlib.h>

#include "lib/im_list.h"

struct im_i2c_device {
    uint8_t bus_id;
    uint8_t address;
    const char *name;
    im_i2c_bus_t *bus;
    bool is_registered;
    struct list_head link;
};

static LIST_HEAD(s_i2c_bus_list);
static DEFINE_MUTEX(s_i2c_bus_list_lock);

static im_i2c_bus_t *im_i2c_find_bus(uint8_t bus_id)
{
    struct list_head *pos;
    im_i2c_bus_t *bus;

    list_for_each(pos, &s_i2c_bus_list) {
        bus = container_of(pos, im_i2c_bus_t, link);
        if (bus->is_registered && (bus->bus_id == bus_id)) {
            return bus;
        }
    }

    return NULL;
}

static bool im_i2c_message_is_valid(const im_i2c_msg_t *msg)
{
    if (msg == NULL) {
        return false;
    }

    if (msg->data_len == 0U) {
        return false;
    }

    if (msg->direction == IM_I2C_DIRECTION_WRITE) {
        return msg->write_data != NULL;
    }
    if (msg->direction == IM_I2C_DIRECTION_READ) {
        return msg->read_data != NULL;
    }

    return false;
}

static error_code_t im_i2c_device_validate_transfer(const im_i2c_device_t *device,
                                                    const im_i2c_msg_t *msgs,
                                                    size_t msg_count,
                                                    uint32_t timeout_ms)
{
    size_t index;

    if (device == NULL) {
        return IM_ERR_INVALID_PARAM;
    }
    if (!device->is_registered || (device->bus == NULL) || !device->bus->is_registered) {
        return IM_ERR_NOT_READY;
    }
    if ((msgs == NULL) || (msg_count == 0U) ||
        (msg_count > IM_I2C_MAX_MESSAGE_COUNT) || (timeout_ms == 0U)) {
        return IM_ERR_INVALID_PARAM;
    }
    if ((device->bus->ops == NULL) || (device->bus->ops->transfer == NULL)) {
        return IM_ERR_NOT_READY;
    }

    for (index = 0U; index < msg_count; index++) {
        if (!im_i2c_message_is_valid(&msgs[index])) {
            return IM_ERR_INVALID_PARAM;
        }
    }

    return IM_OK;
}

static bool im_i2c_bus_has_registered_device(const im_i2c_bus_t *bus)
{
    struct list_head *pos;

    list_for_each(pos, &bus->devices) {
        return true;
    }

    return false;
}

static im_i2c_device_t *im_i2c_bus_find_device_by_address(const im_i2c_bus_t *bus,
                                                          uint8_t address)
{
    struct list_head *pos;
    im_i2c_device_t *device;

    list_for_each(pos, &bus->devices) {
        device = container_of(pos, im_i2c_device_t, link);
        if (device->is_registered && (device->address == address)) {
            return device;
        }
    }

    return NULL;
}

error_code_t im_i2c_bus_register(im_i2c_bus_t *bus,
                                 uint8_t bus_id,
                                 const char *name,
                                 const im_i2c_bus_ops_t *ops,
                                 void *context)
{
    error_code_t ret;

    if ((bus == NULL) || (name == NULL) || (ops == NULL) ||
        (ops->init == NULL) || (ops->deinit == NULL) ||
        (ops->transfer == NULL) || (ops->probe == NULL) || (context == NULL)) {
        return IM_ERR_INVALID_PARAM;
    }
    if (bus->is_registered) {
        return IM_ERR_ALREADY_REGISTERED;
    }

    os_mutex_lock(&s_i2c_bus_list_lock);
    if (im_i2c_find_bus(bus_id) != NULL) {
        os_mutex_unlock(&s_i2c_bus_list_lock);
        return IM_ERR_ALREADY_EXISTS;
    }

    ret = ops->init(context);
    if (ret != IM_OK) {
        os_mutex_unlock(&s_i2c_bus_list_lock);
        return ret;
    }

    bus->bus_id = bus_id;
    bus->name = name;
    bus->ops = ops;
    bus->context = context;
    bus->is_registered = true;
    os_mutex_init(&bus->lock);
    INIT_LIST_HEAD(&bus->devices);
    INIT_LIST_HEAD(&bus->link);
    list_add_tail(&bus->link, &s_i2c_bus_list);
    os_mutex_unlock(&s_i2c_bus_list_lock);
    return IM_OK;
}

error_code_t im_i2c_bus_unregister(im_i2c_bus_t *bus)
{
    error_code_t ret;

    if (bus == NULL) {
        return IM_ERR_INVALID_PARAM;
    }
    if (!bus->is_registered || (bus->ops == NULL) || (bus->ops->deinit == NULL)) {
        return IM_ERR_NOT_READY;
    }

    os_mutex_lock(&s_i2c_bus_list_lock);
    os_mutex_lock(&bus->lock);
    if (im_i2c_bus_has_registered_device(bus)) {
        os_mutex_unlock(&bus->lock);
        os_mutex_unlock(&s_i2c_bus_list_lock);
        return IM_ERR_BUSY;
    }

    ret = bus->ops->deinit(bus->context);
    if (ret != IM_OK) {
        os_mutex_unlock(&bus->lock);
        os_mutex_unlock(&s_i2c_bus_list_lock);
        return ret;
    }

    list_del(&bus->link);
    bus->bus_id = 0U;
    bus->name = NULL;
    bus->ops = NULL;
    bus->context = NULL;
    bus->is_registered = false;
    os_mutex_unlock(&bus->lock);
    os_mutex_unlock(&s_i2c_bus_list_lock);
    os_mutex_uninit(&bus->lock);
    return IM_OK;
}

error_code_t im_i2c_device_register(im_i2c_device_t **device_out,
                                    uint8_t bus_id,
                                    uint8_t address,
                                    const char *name)
{
    im_i2c_bus_t *bus;
    im_i2c_device_t *device;

    if ((device_out == NULL) || (address > IM_I2C_ADDRESS_7BIT_MAX) ||
        (name == NULL)) {
        return IM_ERR_INVALID_PARAM;
    }
    *device_out = NULL;

    os_mutex_lock(&s_i2c_bus_list_lock);
    bus = im_i2c_find_bus(bus_id);
    if ((bus == NULL) || !bus->is_registered) {
        os_mutex_unlock(&s_i2c_bus_list_lock);
        return IM_ERR_NOT_READY;
    }

    os_mutex_lock(&bus->lock);
    os_mutex_unlock(&s_i2c_bus_list_lock);
    if (im_i2c_bus_find_device_by_address(bus, address) != NULL) {
        os_mutex_unlock(&bus->lock);
        return IM_ERR_ALREADY_EXISTS;
    }

    device = (im_i2c_device_t *)malloc(sizeof(*device));
    if (device == NULL) {
        os_mutex_unlock(&bus->lock);
        return IM_ERR_NO_MEMORY;
    }

    device->bus_id = bus_id;
    device->address = address;
    device->name = name;
    device->bus = bus;
    device->is_registered = true;
    INIT_LIST_HEAD(&device->link);
    list_add_tail(&device->link, &bus->devices);
    *device_out = device;
    os_mutex_unlock(&bus->lock);
    return IM_OK;
}

error_code_t im_i2c_device_unregister(im_i2c_device_t *device)
{
    im_i2c_bus_t *bus;

    if (device == NULL) {
        return IM_ERR_INVALID_PARAM;
    }
    if (!device->is_registered || (device->bus == NULL)) {
        return IM_ERR_NOT_READY;
    }

    bus = device->bus;
    os_mutex_lock(&bus->lock);
    if (!device->is_registered) {
        os_mutex_unlock(&bus->lock);
        return IM_ERR_NOT_READY;
    }

    list_del(&device->link);
    device->bus_id = 0U;
    device->address = 0U;
    device->name = NULL;
    device->bus = NULL;
    device->is_registered = false;
    os_mutex_unlock(&bus->lock);
    free(device);
    return IM_OK;
}

error_code_t im_i2c_device_transfer(im_i2c_device_t *device,
                                    const im_i2c_msg_t *msgs,
                                    size_t msg_count,
                                    uint32_t timeout_ms)
{
    error_code_t ret;
    im_i2c_bus_t *bus;

    if (device == NULL) {
        return IM_ERR_INVALID_PARAM;
    }
    bus = device->bus;
    if (bus == NULL) {
        return IM_ERR_NOT_READY;
    }

    os_mutex_lock(&bus->lock);
    ret = im_i2c_device_validate_transfer(device, msgs, msg_count, timeout_ms);
    if (ret != IM_OK) {
        os_mutex_unlock(&bus->lock);
        return ret;
    }

    ret = device->bus->ops->transfer(device->bus->context,
                                     device->address,
                                     msgs,
                                     msg_count,
                                     timeout_ms);
    os_mutex_unlock(&bus->lock);
    return ret;
}

error_code_t im_i2c_device_probe(im_i2c_device_t *device, uint32_t timeout_ms)
{
    error_code_t ret;
    im_i2c_bus_t *bus;

    if (device == NULL) {
        return IM_ERR_INVALID_PARAM;
    }
    bus = device->bus;
    if (bus == NULL) {
        return IM_ERR_NOT_READY;
    }

    os_mutex_lock(&bus->lock);
    if (!device->is_registered || !bus->is_registered) {
        os_mutex_unlock(&bus->lock);
        return IM_ERR_NOT_READY;
    }
    if (timeout_ms == 0U) {
        os_mutex_unlock(&bus->lock);
        return IM_ERR_INVALID_PARAM;
    }
    if ((bus->ops == NULL) || (bus->ops->probe == NULL)) {
        os_mutex_unlock(&bus->lock);
        return IM_ERR_NOT_READY;
    }

    ret = bus->ops->probe(bus->context, device->address, timeout_ms);
    os_mutex_unlock(&bus->lock);
    return ret;
}
