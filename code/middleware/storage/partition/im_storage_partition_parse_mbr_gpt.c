#include <im_storage_partition_map.h>
#include <im_storage_block_device.h>
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>

struct im_storage_partition_reader {
    im_storage_block_device_t *device;
    uint32_t block_size;
};

static int im_storage_partition_read(void *context, uint64_t first_lba,
                              uint32_t block_count, void *buffer)
{
    const struct im_storage_partition_reader *reader = context;
    uint64_t offset = first_lba * reader->block_size;
    uint64_t length = (uint64_t)block_count * reader->block_size;

    if ((offset / reader->block_size != first_lba) ||
        (length > UINT32_MAX))
        return -1;
    uint32_t transferred = 0U;
    return im_storage_block_read(reader->device, offset, buffer, (uint32_t)length,
                          &transferred) == IM_OK && transferred == length ? 0 : -1;
}

int im_storage_partition_map_read(im_storage_block_device_t *device,
                           struct im_storage_partition_map *map_out)
{
    struct im_storage_partition_reader reader;
    struct im_storage_partition_source source;
    struct im_storage_partition_map *map;
    int status;

    if (device == NULL || map_out == NULL ||
        device->geometry.logical_block_size == 0U)
        return IM_STORAGE_PARTITION_ERR_PARAM;
    map = malloc(sizeof(*map));
    if (map == NULL)
        return IM_STORAGE_PARTITION_ERR_IO;
    reader.device = device;
    reader.block_size = device->geometry.logical_block_size;
    source.read = im_storage_partition_read;
    source.context = &reader;
    source.block_size = device->geometry.logical_block_size;
    source.block_count = device->geometry.block_count;

    status = im_storage_partition_map_parse(&source, map);
    if (status == IM_STORAGE_PARTITION_OK)
        *map_out = *map;
    free(map);
    return status;
}
