#include <stddef.h>
#include <stdlib.h>
#include <string.h>
#include <im_storage_block_device.h>
#include <os/os.h>

struct block_device_registration {
    im_storage_block_device_t *device;
    struct block_device_registration *next;
};

static DEFINE_MUTEX(s_registry_lock);
static struct block_device_registration *s_registry;

error_code_t im_storage_block_device_register(im_storage_block_device_t *device)
{
    struct block_device_registration *node;
    struct block_device_registration *current;
    uint64_t capacity;
    uint64_t parent_capacity;
    if (device == NULL || device->name == NULL ||
        device->geometry.logical_block_size == 0U ||
        (device->ops == NULL && device->parent == NULL))
        return IM_ERR_INVALID_PARAM;
    if (device->ops != NULL && device->ops->erase != NULL &&
        device->geometry.erase_granularity_blocks == 0U)
        return IM_ERR_INVALID_PARAM;
    if (device->parent != NULL && !device->parent->available)
        return IM_ERR_NO_DEVICE;
    if (device->geometry.block_count >
        UINT64_MAX / device->geometry.logical_block_size)
        return IM_ERR_INVALID_PARAM;
    capacity = device->geometry.block_count * device->geometry.logical_block_size;
    if (device->parent != NULL) {
        if (device->parent->geometry.block_count >
            UINT64_MAX / device->parent->geometry.logical_block_size)
            return IM_ERR_INVALID_PARAM;
        parent_capacity = device->parent->geometry.block_count *
                          device->parent->geometry.logical_block_size;
        if (device->parent_offset > parent_capacity ||
            capacity > parent_capacity - device->parent_offset)
            return IM_ERR_INVALID_PARAM;
    }
    node = malloc(sizeof(*node));
    if (node == NULL)
        return IM_ERR_NO_MEMORY;
    node->device = device;
    node->next = NULL;
    os_mutex_lock(&s_registry_lock);
    for (current = s_registry; current != NULL; current = current->next) {
        if (current->device == device ||
            strcmp(current->device->name, device->name) == 0) {
            os_mutex_unlock(&s_registry_lock);
            free(node);
            return IM_ERR_ALREADY_REGISTERED;
        }
    }
    node->next = s_registry;
    s_registry = node;
    device->available = true;
    os_mutex_unlock(&s_registry_lock);
    return IM_OK;
}

error_code_t im_storage_block_device_unregister(im_storage_block_device_t *device)
{
    struct block_device_registration **link;
    struct block_device_registration *current;

    if (device == NULL)
        return IM_ERR_INVALID_PARAM;
    os_mutex_lock(&s_registry_lock);
    for (current = s_registry; current != NULL; current = current->next) {
        if (current->device->parent == device) {
            os_mutex_unlock(&s_registry_lock);
            return IM_ERR_BUSY;
        }
    }
    for (link = &s_registry; *link != NULL; link = &(*link)->next) {
        if ((*link)->device == device) {
            current = *link;
            *link = current->next;
            device->available = false;
            os_mutex_unlock(&s_registry_lock);
            free(current);
            return IM_OK;
        }
    }
    os_mutex_unlock(&s_registry_lock);
    return IM_ERR_NOT_FOUND;
}

error_code_t im_storage_block_device_find(const char *name,
                                   im_storage_block_device_t **device_out)
{
    struct block_device_registration *current;

    if (name == NULL || device_out == NULL)
        return IM_ERR_INVALID_PARAM;
    *device_out = NULL;
    os_mutex_lock(&s_registry_lock);
    for (current = s_registry; current != NULL; current = current->next) {
        if (strcmp(current->device->name, name) == 0) {
            *device_out = current->device;
            os_mutex_unlock(&s_registry_lock);
            return IM_OK;
        }
    }
    os_mutex_unlock(&s_registry_lock);
    return IM_ERR_NOT_FOUND;
}

static error_code_t validate(im_storage_block_device_t *device, uint64_t offset,
                             uint32_t length)
{
    uint64_t capacity;
    if (device == NULL || !device->available) return IM_ERR_NO_DEVICE;
    if (device->geometry.block_count >
        UINT64_MAX / device->geometry.logical_block_size)
        return IM_ERR_INVALID_PARAM;
    capacity = device->geometry.block_count * device->geometry.logical_block_size;
    if (offset > capacity || (uint64_t)length > capacity - offset)
        return IM_ERR_INVALID_PARAM;
    return IM_OK;
}

error_code_t im_storage_block_read(im_storage_block_device_t *device, uint64_t offset,
                            void *buffer, uint32_t length,
                            uint32_t *transferred_out)
{
    error_code_t status = validate(device, offset, length);
    if (status != IM_OK) return status;
    if (transferred_out == NULL || (buffer == NULL && length != 0U))
        return IM_ERR_INVALID_PARAM;
    if (device->ops != NULL && device->ops->read != NULL)
        return device->ops->read(device, offset, buffer, length, transferred_out);
    if (device->parent != NULL)
        return im_storage_block_read(device->parent, device->parent_offset + offset,
                              buffer, length, transferred_out);
    return IM_ERR_UNSUPPORTED;
}

error_code_t im_storage_block_write(im_storage_block_device_t *device, uint64_t offset,
                             const void *buffer, uint32_t length,
                             uint32_t *transferred_out)
{
    error_code_t status = validate(device, offset, length);
    if (status != IM_OK) return status;
    if (transferred_out == NULL || (buffer == NULL && length != 0U))
        return IM_ERR_INVALID_PARAM;
    if (device->ops != NULL && device->ops->write != NULL)
        return device->ops->write(device, offset, buffer, length, transferred_out);
    if (device->parent != NULL)
        return im_storage_block_write(device->parent, device->parent_offset + offset,
                               buffer, length, transferred_out);
    return IM_ERR_UNSUPPORTED;
}

error_code_t im_storage_block_erase(im_storage_block_device_t *device, uint64_t offset,
                             uint32_t length)
{
    error_code_t status = validate(device, offset, length);
    if (status != IM_OK) return status;
    if (device->ops != NULL && device->ops->erase != NULL) {
        uint64_t alignment;

        if (device->geometry.erase_granularity_blocks == 0U ||
            device->geometry.logical_block_size == 0U)
            return IM_ERR_UNSUPPORTED;
        alignment = (uint64_t)device->geometry.erase_granularity_blocks *
                    device->geometry.logical_block_size;
        if (alignment == 0U || offset % alignment != 0U ||
            (uint64_t)length % alignment != 0U)
            return IM_ERR_INVALID_PARAM;
        return device->ops->erase(device, offset, length);
    }
    if (device->parent != NULL)
        return im_storage_block_erase(device->parent, device->parent_offset + offset,
                               length);
    return IM_ERR_UNSUPPORTED;
}
