/**
 * @file im_storage_block_device.h
 * @brief Backend-neutral block-device registry.
 */
#ifndef IM_STORAGE_BLOCK_DEVICE_H
#define IM_STORAGE_BLOCK_DEVICE_H

#include <stdbool.h>
#include <stdint.h>

#include "common/im_error.h"

typedef struct im_storage_block_device im_storage_block_device_t;

/**
 * @brief Publisher-owned registry entry supplied by a storage provider.
 *
 * The publisher owns the object and name storage until successful unregister.
 * Registry mutation is thread-context lifecycle work and must be serialized by
 * the publisher. I/O operations may run concurrently when the backend permits;
 * unregister first makes the device unavailable, after which new I/O returns
 * IM_ERR_NO_DEVICE. A parent cannot unregister while a child is registered.
 */

typedef struct {
    uint32_t logical_block_size;
    uint64_t block_count;
    /** Alignment required by the effective erase backend, in logical blocks. */
    uint32_t erase_granularity_blocks;
    uint32_t flags;
} im_storage_block_geometry_t;

typedef struct {
    error_code_t (*read)(im_storage_block_device_t *device, uint64_t offset,
                         void *buffer, uint32_t length,
                         uint32_t *transferred_out);
    error_code_t (*write)(im_storage_block_device_t *device, uint64_t offset,
                          const void *buffer, uint32_t length,
                          uint32_t *transferred_out);
    error_code_t (*erase)(im_storage_block_device_t *device, uint64_t offset,
                          uint32_t length);
} im_storage_block_device_ops_t;

struct im_storage_block_device {
    const char *name;
    im_storage_block_geometry_t geometry;
    const im_storage_block_device_ops_t *ops;
    im_storage_block_device_t *parent;
    uint64_t parent_offset;
    void *context;
    bool available;
};

error_code_t im_storage_block_device_register(im_storage_block_device_t *device);
error_code_t im_storage_block_device_unregister(im_storage_block_device_t *device);
error_code_t im_storage_block_device_find(const char *name,
                                   im_storage_block_device_t **device_out);
error_code_t im_storage_block_read(im_storage_block_device_t *device, uint64_t offset,
                            void *buffer, uint32_t length,
                            uint32_t *transferred_out);
error_code_t im_storage_block_write(im_storage_block_device_t *device, uint64_t offset,
                             const void *buffer, uint32_t length,
                             uint32_t *transferred_out);
error_code_t im_storage_block_erase(im_storage_block_device_t *device, uint64_t offset,
                             uint32_t length);

#endif /* IM_STORAGE_BLOCK_DEVICE_H */
