/**
 * @file im_storage_partition_map.h
 * @brief Partition-table discovery over an arbitrary block device.
 *
 * The caller owns the source and output map. The read callback is invoked
 * synchronously from thread context and must read complete logical blocks.
 */
#ifndef IM_STORAGE_PARTITION_MAP_H
#define IM_STORAGE_PARTITION_MAP_H

#include <stdint.h>
#include <im_storage_block_device.h>

#ifdef __cplusplus
extern "C" {
#endif

#define IM_STORAGE_PARTITION_MAP_CAPACITY 16U
#define IM_STORAGE_PARTITION_NAME_CAPACITY 37U

enum im_storage_partition_status {
    IM_STORAGE_PARTITION_OK = 0,
    IM_STORAGE_PARTITION_ERR_PARAM = -1,
    IM_STORAGE_PARTITION_ERR_IO = -2,
    IM_STORAGE_PARTITION_ERR_FORMAT = -3,
    IM_STORAGE_PARTITION_ERR_RANGE = -4,
    IM_STORAGE_PARTITION_ERR_OVERLAP = -5,
    IM_STORAGE_PARTITION_ERR_CAPACITY = -6,
};

enum im_storage_partition_scheme {
    IM_STORAGE_PARTITION_SCHEME_NONE = 0,
    IM_STORAGE_PARTITION_SCHEME_MBR,
    IM_STORAGE_PARTITION_SCHEME_GPT,
    IM_STORAGE_PARTITION_SCHEME_WHOLE_DEVICE,
    IM_STORAGE_PARTITION_SCHEME_CONFIGURED,
};

typedef int (*im_storage_partition_read_fn)(void *context, uint64_t first_lba,
                                     uint32_t block_count, void *buffer);

struct im_storage_partition_source {
    im_storage_partition_read_fn read;
    void *context;
    uint32_t block_size;
    uint64_t block_count;
};

struct im_storage_partition_entry {
    uint64_t first_lba;
    uint64_t block_count;
    uint64_t attributes;
    uint8_t type;
    char name[IM_STORAGE_PARTITION_NAME_CAPACITY];
};

struct im_storage_partition_map {
    enum im_storage_partition_scheme scheme;
    uint32_t count;
    struct im_storage_partition_entry entries[IM_STORAGE_PARTITION_MAP_CAPACITY];
};

/** Parses MBR, extended MBR, or GPT metadata from source into map. */
int im_storage_partition_map_parse(const struct im_storage_partition_source *source,
                            struct im_storage_partition_map *map);

/** Creates one partition spanning the complete source device. */
int im_storage_partition_map_whole_device(
    const struct im_storage_partition_source *source, struct im_storage_partition_map *map);

/** Validates board-provided partition metadata and copies it into map. */
int im_storage_partition_map_configure(
    const struct im_storage_partition_source *source,
    const struct im_storage_partition_entry *entries, uint32_t count,
    struct im_storage_partition_map *map);

/** Parse a registered, available block device synchronously in thread context. */
int im_storage_partition_map_read(im_storage_block_device_t *device,
                           struct im_storage_partition_map *map_out);
/**
 * Publish bounded children synchronously in thread context. The parent remains
 * publisher-owned and registered until im_storage_partition_unpublish returns.
 * Duplicate publication is rejected; failed publication rolls back children.
 */
error_code_t im_storage_partition_publish(im_storage_block_device_t *parent);
/**
 * Mark children unavailable and unregister them. The caller must first reject
 * and drain parent I/O. Child pointers become invalid when this returns.
 */
error_code_t im_storage_partition_unpublish(im_storage_block_device_t *parent);

#ifdef __cplusplus
}
#endif

#endif /* IM_STORAGE_PARTITION_MAP_H */
