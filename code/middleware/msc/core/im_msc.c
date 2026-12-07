/* MSC device lifecycle, media publication, and block I/O bridge. */
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <common/im_utils.h>
#include <im_msc.h>
#include <im_storage_block_device.h>
#include <im_storage_partition_map.h>

#include "im_msc_device_internal.h"
#include "msc_card.h"
#include "msc_ctrl.h"

struct im_msc_event_listener {
    im_msc_event_cb_t cb;
    void *ctx;
    struct im_msc_event_listener *next;
};

static DEFINE_MUTEX(s_event_registry_lock);
static struct im_msc_event_listener *s_event_listeners;

static error_code_t msc_storage_read(im_storage_block_device_t *device,
                                 uint64_t offset, void *buffer,
                                 uint32_t length, uint32_t *transferred_out);
static error_code_t msc_storage_write(im_storage_block_device_t *device,
                                  uint64_t offset, const void *buffer,
                                  uint32_t length,
                                  uint32_t *transferred_out);
static error_code_t msc_storage_erase(im_storage_block_device_t *device,
                                  uint64_t offset, uint32_t length);

static const im_storage_block_device_ops_t s_msc_storage_ops = {
    .read = msc_storage_read,
    .write = msc_storage_write,
    .erase = msc_storage_erase,
};

static const im_storage_block_device_ops_t s_msc_storage_ops_no_erase = {
    .read = msc_storage_read,
    .write = msc_storage_write,
    .erase = NULL,
};

static im_msc_device_t *device_from_block(im_storage_block_device_t *block)
{
    return block == NULL ? NULL : (im_msc_device_t *)block->context;
}

void im_msc_core_device_prepare(im_msc_device_t *device)
{
    if (device == NULL)
        return;

    (void)snprintf(device->block_name, sizeof(device->block_name),
                   "mscblk%lu", (unsigned long)device->ctrl_id);
    memset(&device->block_device, 0, sizeof(device->block_device));
    device->block_device.name = device->block_name;
    device->block_device.ops = &s_msc_storage_ops;
    device->block_device.context = device;
    device->parent.device = &device->block_device;
    device->parent.msc_device = device;
    os_mutex_init(&device->io_lock);
}

static error_code_t msc_block_read(im_msc_device_t *device,
                                   uint64_t address, uint32_t length,
                                   void *buffer,
                                   uint32_t *completed_blocks_out)
{
    uint32_t block_size;

    if (device == NULL || device->card == NULL)
        return IM_ERR_NO_DEVICE;
    block_size = device->block_device.geometry.logical_block_size;
    if (block_size == 0U || address % block_size != 0U ||
        length % block_size != 0U)
        return IM_ERR_INVALID_PARAM;
    return msc_card_read(device->card, address / block_size, buffer,
                         length / block_size, completed_blocks_out);
}

static error_code_t msc_block_write(im_msc_device_t *device,
                                    uint64_t address, uint32_t length,
                                    const void *buffer,
                                    uint32_t *completed_blocks_out)
{
    uint32_t block_size;

    if (device == NULL || device->card == NULL)
        return IM_ERR_NO_DEVICE;
    block_size = device->block_device.geometry.logical_block_size;
    if (block_size == 0U || address % block_size != 0U ||
        length % block_size != 0U)
        return IM_ERR_INVALID_PARAM;
    return msc_card_write(device->card, address / block_size, buffer,
                          length / block_size, completed_blocks_out);
}

static error_code_t msc_block_erase(im_msc_device_t *device,
                                    uint64_t address, uint32_t length)
{
    uint32_t block_size;

    if (device == NULL || device->card == NULL)
        return IM_ERR_NO_DEVICE;
    block_size = device->block_device.geometry.logical_block_size;
    if (block_size == 0U || address % block_size != 0U ||
        length % block_size != 0U)
        return IM_ERR_INVALID_PARAM;
    return msc_card_erase(device->card, address / block_size,
                          length / block_size);
}

static error_code_t msc_storage_read(im_storage_block_device_t *block,
                                 uint64_t offset, void *buffer,
                                 uint32_t length, uint32_t *transferred_out)
{
    im_msc_device_t *device = device_from_block(block);
    uint32_t completed_blocks = 0U;
    uint32_t block_size;
    error_code_t status;

    if (device == NULL || transferred_out == NULL ||
        (buffer == NULL && length != 0U))
        return IM_ERR_INVALID_PARAM;
    *transferred_out = 0U;
    block_size = block->geometry.logical_block_size;
    if (block_size == 0U || offset % block_size != 0U ||
        length % block_size != 0U)
        return IM_ERR_INVALID_PARAM;
    os_mutex_lock(&device->io_lock);
    if (!block->available) {
        os_mutex_unlock(&device->io_lock);
        return IM_ERR_NO_DEVICE;
    }
    status = im_msc_device_root_io_access_check(device);
    if (status != IM_OK) {
        os_mutex_unlock(&device->io_lock);
        return status;
    }
    status = msc_block_read(device, offset, length, buffer,
                            &completed_blocks);
    os_mutex_unlock(&device->io_lock);
    if (block_size != 0U)
        *transferred_out = completed_blocks * block_size;
    return status;
}

static error_code_t msc_storage_write(im_storage_block_device_t *block,
                                  uint64_t offset, const void *buffer,
                                  uint32_t length, uint32_t *transferred_out)
{
    im_msc_device_t *device = device_from_block(block);
    uint32_t completed_blocks = 0U;
    uint32_t block_size;
    error_code_t status;

    if (device == NULL || transferred_out == NULL ||
        (buffer == NULL && length != 0U))
        return IM_ERR_INVALID_PARAM;
    *transferred_out = 0U;
    block_size = block->geometry.logical_block_size;
    if (block_size == 0U || offset % block_size != 0U ||
        length % block_size != 0U)
        return IM_ERR_INVALID_PARAM;
    os_mutex_lock(&device->io_lock);
    if (!block->available) {
        os_mutex_unlock(&device->io_lock);
        return IM_ERR_NO_DEVICE;
    }
    status = im_msc_device_root_io_access_check(device);
    if (status != IM_OK) {
        os_mutex_unlock(&device->io_lock);
        return status;
    }
    status = msc_block_write(device, offset, length, buffer,
                             &completed_blocks);
    os_mutex_unlock(&device->io_lock);
    if (block_size != 0U)
        *transferred_out = completed_blocks * block_size;
    return status;
}

static error_code_t msc_storage_erase(im_storage_block_device_t *block,
                                  uint64_t offset, uint32_t length)
{
    im_msc_device_t *device = device_from_block(block);
    uint32_t block_size;
    error_code_t status;

    if (device == NULL)
        return IM_ERR_INVALID_PARAM;
    block_size = block->geometry.logical_block_size;
    if (block_size == 0U || offset % block_size != 0U ||
        length % block_size != 0U)
        return IM_ERR_INVALID_PARAM;
    os_mutex_lock(&device->io_lock);
    if (!block->available) {
        os_mutex_unlock(&device->io_lock);
        return IM_ERR_NO_DEVICE;
    }
    status = im_msc_device_root_io_access_check(device);
    if (status != IM_OK) {
        os_mutex_unlock(&device->io_lock);
        return status;
    }
    status = msc_block_erase(device, offset, length);
    os_mutex_unlock(&device->io_lock);
    return status;
}

static void im_msc_event_emit(im_msc_device_t *device,
                              im_msc_event_t event)
{
    struct im_msc_event_listener *listener;
    struct im_msc_event_listener *snapshot;
    size_t count = 0U;
    size_t index = 0U;

    if (device == NULL)
        return;
    os_mutex_lock(&s_event_registry_lock);
    for (listener = s_event_listeners; listener != NULL;
         listener = listener->next)
        count++;
    snapshot = count == 0U ? NULL : calloc(count, sizeof(*snapshot));
    if (count != 0U && snapshot == NULL) {
        os_mutex_unlock(&s_event_registry_lock);
        printf("msc event: listener snapshot allocation failed\n");
        return;
    }
    for (listener = s_event_listeners; listener != NULL;
         listener = listener->next) {
        snapshot[index].cb = listener->cb;
        snapshot[index].ctx = listener->ctx;
        index++;
    }
    os_mutex_unlock(&s_event_registry_lock);
    for (index = 0U; index < count; ++index) {
        snapshot[index].cb(device, event, &device->parent,
                           snapshot[index].ctx);
    }
    free(snapshot);
}

error_code_t im_msc_media_start(im_msc_device_t *device)
{
    error_code_t status;
    bool parent_published = false;
    bool children_published = false;

    if (device == NULL)
        return IM_ERR_INVALID_PARAM;
    if (device->card != NULL || device->block_device.available)
        return IM_ERR_BUSY;
    status = msc_card_attach(device->ctrl_id, &device->attachment,
                             &device->card);
    if (status != IM_OK)
        return status;
    status = msc_card_get_geometry(device->card,
                                   &device->block_device.geometry);
    if (status != IM_OK)
        goto rollback;
    device->block_device.ops =
        device->block_device.geometry.erase_granularity_blocks != 0U ?
        &s_msc_storage_ops : &s_msc_storage_ops_no_erase;
    status = im_storage_block_device_register(&device->block_device);
    if (status != IM_OK)
        goto rollback;
    parent_published = true;
    status = im_storage_partition_publish(&device->block_device);
    if (status != IM_OK)
        goto rollback;
    children_published = true;
    device->block_device.available = true;
    device->media_state = IM_MSC_MEDIA_AVAILABLE;
    im_msc_event_emit(device, IM_MSC_EVENT_AVAILABLE);
    return IM_OK;

rollback:
    device->block_device.available = false;
    if (children_published)
        (void)im_storage_partition_unpublish(&device->block_device);
    if (parent_published)
        (void)im_storage_block_device_unregister(&device->block_device);
    if (device->card != NULL) {
        (void)msc_card_detach(device->card);
        device->card = NULL;
    }
    return status;
}

error_code_t im_msc_media_stop(im_msc_device_t *device)
{
    error_code_t first = IM_OK;
    error_code_t status;

    if (device == NULL)
        return IM_ERR_INVALID_PARAM;
    if (device->card == NULL && !device->block_device.available)
        return IM_ERR_NOT_READY;
    device->block_device.available = false;
    os_mutex_lock(&device->io_lock);
    os_mutex_unlock(&device->io_lock);
    if (device->card != NULL) {
        status = msc_card_cancel(device->card, IM_ERR_NO_DEVICE);
        if (first == IM_OK && status != IM_OK)
            first = status;
    }
    device->media_state = IM_MSC_MEDIA_REMOVING;
    im_msc_event_emit(device, IM_MSC_EVENT_REMOVING);
    status = im_storage_partition_unpublish(&device->block_device);
    if (status != IM_OK && status != IM_ERR_NOT_FOUND && first == IM_OK)
        first = status;
    status = im_storage_block_device_unregister(&device->block_device);
    if (status != IM_OK && status != IM_ERR_NOT_FOUND && first == IM_OK)
        first = status;
    if (device->card != NULL) {
        status = msc_card_detach(device->card);
        device->card = NULL;
        if (first == IM_OK && status != IM_OK)
            first = status;
    }
    device->block_device.available = false;
    device->media_state = IM_MSC_MEDIA_ABSENT;
    im_msc_event_emit(device, IM_MSC_EVENT_REMOVED);
    return first;
}

static error_code_t selected_device_block(im_msc_device_t *device,
                                          im_msc_blk_t **blk_out)
{
    if (device == NULL || blk_out == NULL)
        return IM_ERR_INVALID_PARAM;
    *blk_out = NULL;
    if (device->state != IM_MSC_DEVICE_READY ||
        !device->block_device.available)
        return IM_ERR_NO_DEVICE;
    *blk_out = &device->parent;
    return IM_OK;
}

error_code_t im_msc_card_info_get(im_msc_device_t *device,
                                  im_msc_card_info_t *info_out)
{
    error_code_t status;

    if (device == NULL || info_out == NULL)
        return IM_ERR_INVALID_PARAM;
    if (device->state != IM_MSC_DEVICE_READY)
        return IM_ERR_NOT_READY;
    os_mutex_lock(&device->io_lock);
    status = device->block_device.available ?
        msc_card_info_get(device->card, info_out) : IM_ERR_NO_DEVICE;
    os_mutex_unlock(&device->io_lock);
    return status;
}

error_code_t im_msc_device_io_state_get(
    uint32_t ctrl_id, im_msc_io_state_t *state_out)
{
    im_msc_device_t *device = im_msc_device_get(ctrl_id);
    error_code_t status;

    if (state_out == NULL)
        return IM_ERR_INVALID_PARAM;
    if (device == NULL)
        return IM_ERR_NOT_FOUND;
    os_mutex_lock(&device->io_lock);
    if (device->card == NULL || !device->block_device.available)
        status = IM_ERR_NO_DEVICE;
    else if (device->state != IM_MSC_DEVICE_READY)
        status = IM_ERR_NOT_READY;
    else
        status = msc_card_io_state_get(device->card, state_out);
    if (status == IM_OK &&
        device->runtime_config.type == IM_MSC_DEVICE_EMMC)
        state_out->signal_voltage =
            device->runtime_config.variant.emmc.io_voltage;
    os_mutex_unlock(&device->io_lock);
    return status;
}

error_code_t im_msc_blk_get(im_msc_device_t *device,
                            im_msc_blk_t **blk_out)
{
    return selected_device_block(device, blk_out);
}

error_code_t im_msc_part_get(im_msc_device_t *device, uint32_t idx,
                             im_msc_blk_t **part_out)
{
    char name[24];
    im_storage_block_device_t *partition;
    error_code_t status;

    if (device == NULL || part_out == NULL ||
        idx >= IM_STORAGE_PARTITION_MAP_CAPACITY)
        return IM_ERR_INVALID_PARAM;
    *part_out = NULL;
    if (device->block_device.name == NULL)
        return IM_ERR_NOT_READY;
    (void)snprintf(name, sizeof(name), "%sp%lu", device->block_device.name,
                   (unsigned long)idx);
    status = im_storage_block_device_find(name, &partition);
    if (status != IM_OK)
        return status;
    device->parts[idx].device = partition;
    device->parts[idx].msc_device = device;
    device->parts[idx].partition = true;
    *part_out = &device->parts[idx];
    return IM_OK;
}

error_code_t im_msc_blk_info_get(im_msc_blk_t *blk,
                                 im_msc_blk_info_t *info_out)
{
    if (blk == NULL || info_out == NULL || blk->device == NULL)
        return IM_ERR_INVALID_PARAM;
    info_out->geometry = blk->device->geometry;
    info_out->available = blk->device->available;
    info_out->partition = blk->partition;
    return IM_OK;
}

static error_code_t im_msc_blk_range(im_msc_blk_t *blk, uint64_t start,
                                     uint32_t count, uint64_t *offset_out,
                                     uint32_t *length_out)
{
    uint32_t block_size;

    if (blk == NULL || blk->device == NULL || offset_out == NULL ||
        length_out == NULL)
        return IM_ERR_INVALID_PARAM;
    if (!blk->device->available)
        return IM_ERR_NO_DEVICE;
    block_size = blk->device->geometry.logical_block_size;
    if (block_size == 0U || start > UINT64_MAX / block_size ||
        count > UINT32_MAX / block_size)
        return IM_ERR_INVALID_PARAM;
    *offset_out = start * block_size;
    *length_out = count * block_size;
    return IM_OK;
}

error_code_t im_msc_blk_read(im_msc_blk_t *blk, uint64_t start,
                             uint32_t count, void *buffer,
                             uint32_t *completed_blocks_out)
{
    uint64_t offset;
    uint32_t length;
    uint32_t transferred = 0U;
    uint32_t block_size;
    if (completed_blocks_out == NULL)
        return IM_ERR_INVALID_PARAM;
    *completed_blocks_out = 0U;
    error_code_t status = im_msc_blk_range(blk, start, count, &offset,
                                           &length);
    if (status != IM_OK)
        return status;
    status = im_storage_block_read(blk->device, offset, buffer, length, &transferred);
    block_size = blk->device->geometry.logical_block_size;
    if (block_size != 0U)
        *completed_blocks_out = transferred / block_size;
    return status;
}

error_code_t im_msc_blk_write(im_msc_blk_t *blk, uint64_t start,
                              uint32_t count, const void *buffer,
                              uint32_t *completed_blocks_out)
{
    uint64_t offset;
    uint32_t length;
    uint32_t transferred = 0U;
    uint32_t block_size;
    if (completed_blocks_out == NULL)
        return IM_ERR_INVALID_PARAM;
    *completed_blocks_out = 0U;
    error_code_t status = im_msc_blk_range(blk, start, count, &offset,
                                           &length);
    if (status != IM_OK)
        return status;
    status = im_storage_block_write(blk->device, offset, buffer, length,
                             &transferred);
    block_size = blk->device->geometry.logical_block_size;
    if (block_size != 0U)
        *completed_blocks_out = transferred / block_size;
    return status;
}

error_code_t im_msc_blk_erase(im_msc_blk_t *blk, uint64_t start,
                              uint32_t count)
{
    uint64_t offset;
    uint32_t length;
    error_code_t status = im_msc_blk_range(blk, start, count, &offset,
                                           &length);
    if (status != IM_OK)
        return status;
    return im_storage_block_erase(blk->device, offset, length);
}

error_code_t im_msc_event_register(im_msc_event_cb_t cb, void *ctx)
{
    struct im_msc_event_listener *listener;
    uint32_t ctrl_id;

    if (cb == NULL)
        return IM_ERR_INVALID_PARAM;
    listener = malloc(sizeof(*listener));
    if (listener == NULL)
        return IM_ERR_NO_MEMORY;
    listener->cb = cb;
    listener->ctx = ctx;
    listener->next = NULL;
    os_mutex_lock(&s_event_registry_lock);
    {
        struct im_msc_event_listener *current;

        for (current = s_event_listeners; current != NULL;
             current = current->next) {
            if (current->cb == cb && current->ctx == ctx) {
                os_mutex_unlock(&s_event_registry_lock);
                free(listener);
                return IM_ERR_ALREADY_REGISTERED;
            }
        }
    }
    listener->next = s_event_listeners;
    s_event_listeners = listener;
    os_mutex_unlock(&s_event_registry_lock);

    for (ctrl_id = 0U; ctrl_id < msc_ctrl_count(); ++ctrl_id) {
        im_msc_device_t *device = im_msc_device_get(ctrl_id);
        bool available = false;

        if (device != NULL) {
            os_mutex_lock(&device->lock);
            available = device->media_state == IM_MSC_MEDIA_AVAILABLE;
            os_mutex_unlock(&device->lock);
        }
        if (available)
            cb(device, IM_MSC_EVENT_AVAILABLE, &device->parent, ctx);
    }
    return IM_OK;
}

error_code_t im_msc_event_unregister(im_msc_event_cb_t cb, void *ctx)
{
    struct im_msc_event_listener **link;
    struct im_msc_event_listener *listener;

    if (cb == NULL)
        return IM_ERR_INVALID_PARAM;
    os_mutex_lock(&s_event_registry_lock);
    for (link = &s_event_listeners; *link != NULL; link = &(*link)->next) {
        if ((*link)->cb == cb && (*link)->ctx == ctx) {
            listener = *link;
            *link = listener->next;
            os_mutex_unlock(&s_event_registry_lock);
            free(listener);
            return IM_OK;
        }
    }
    os_mutex_unlock(&s_event_registry_lock);
    return IM_ERR_NOT_FOUND;
}
