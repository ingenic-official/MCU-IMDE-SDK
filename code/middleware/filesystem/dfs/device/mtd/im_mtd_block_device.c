/**
 * @file im_mtd_block_device.c
 * @brief DFS block devices backed by MTD NOR partitions.
 */
#include <im_mtd_block_device.h>

#include <dfs_device.h>
#include <im_check.h>
#include <im_mtd_block.h>

#include <stdlib.h>

/** @brief DFS device wrapper; the embedded device must stay the first member. */
typedef struct {
    struct device blk;
    const im_mtd_partition_t *part;
} im_mtd_block_device_t;

static int im_mtd_block_device_init(device_t dev)
{
    (void)dev;

    return 0;
}

static int im_mtd_block_device_open(device_t dev, uint16_t oflag)
{
    (void)dev;
    (void)oflag;

    return 0;
}

static int im_mtd_block_device_close(device_t dev)
{
    (void)dev;

    return 0;
}

static error_code_t im_mtd_block_device_read(device_t dev,
                                          uint64_t pos,
                                          void *buffer,
                                          uint32_t size,
                                          uint32_t *read_count_out)
{
    im_mtd_block_device_t *mtd_dev = (im_mtd_block_device_t *)dev;

    if (pos > UINT32_MAX) {
        return IM_ERR_INVALID_PARAM;
    }

    return im_mtd_block_read(mtd_dev->part,
                             (uint32_t)pos,
                             buffer,
                             size,
                             read_count_out);
}

static error_code_t im_mtd_block_device_write(device_t dev,
                                           uint64_t pos,
                                           const void *buffer,
                                           uint32_t size,
                                           uint32_t *write_count_out)
{
    im_mtd_block_device_t *mtd_dev = (im_mtd_block_device_t *)dev;

    if (pos > UINT32_MAX) {
        return IM_ERR_INVALID_PARAM;
    }

    return im_mtd_block_write(mtd_dev->part,
                              (uint32_t)pos,
                              buffer,
                              size,
                              write_count_out);
}

static int im_mtd_block_device_control(device_t dev, uint8_t cmd, void *args)
{
    im_mtd_block_device_t *mtd_dev = (im_mtd_block_device_t *)dev;
    const im_mtd_partition_t *part = mtd_dev->part;
    error_code_t ret;

    switch (cmd) {
    case IM_DEVICE_CTRL_BLK_GETGEOME: {
        struct device_blk_geometry *geometry = (struct device_blk_geometry *)args;
        im_mtd_geometry_t mtd_geometry;

        if (geometry == NULL) {
            return -IM_ERR_INVALID_PARAM;
        }

        ret = im_mtd_block_get_geometry(part, &mtd_geometry);
        if (ret != IM_OK) {
            return -ret;
        }

        geometry->bytes_per_sector = mtd_geometry.bytes_per_sector;
        geometry->sector_count = (uint32_t)mtd_geometry.sector_count;
        geometry->block_size = mtd_geometry.block_size;

        return 0;
    }

    case IM_DEVICE_CTRL_BLK_SYNC:
        ret = im_mtd_block_sync(part);

        return (ret == IM_OK) ? 0 : -ret;

    case IM_DEVICE_CTRL_BLK_ERASE: {
        struct device_blk_sectors *sectors = (struct device_blk_sectors *)args;

        if ((sectors == NULL) ||
            (sectors->sector_end < sectors->sector_begin) ||
            ((sectors->sector_end - sectors->sector_begin) == UINT32_MAX)) {
            return -IM_ERR_INVALID_PARAM;
        }

        ret = im_mtd_block_erase(part,
                                 sectors->sector_begin,
                                 sectors->sector_end - sectors->sector_begin + 1U);

        return (ret == IM_OK) ? 0 : -ret;
    }

    default:
        return 0;
    }
}

/* The rollback set is a bit per partition index, so a device that another
 * caller registered before this one is never mistaken for ours. */
_Static_assert(IM_MTD_PARTITION_MAX <= 16U,
               "rollback bitmap must hold one bit per partition");

static void im_mtd_block_devices_rollback(im_mtd_t *mtd, uint16_t created)
{
    uint32_t index;

    for (index = 0U; index < mtd->partition_count; index++) {
        device_t dev;

        if ((created & (uint16_t)(1U << index)) == 0U) {
            continue;
        }

        dev = device_find(mtd->partition[index].name);
        if (dev != NULL) {
            (void)device_unregister(dev);
            free(dev);
        }
    }
}

error_code_t im_mtd_block_devices_register(im_mtd_t *mtd)
{
    error_code_t ret = IM_OK;
    uint16_t created = 0U;
    uint32_t index;

    IM_PARAM_CHECK(mtd != NULL);

    if (mtd->state != IM_MTD_STATE_READY) {
        return IM_ERR_NOT_READY;
    }

    for (index = 0U; index < mtd->partition_count; index++) {
        im_mtd_block_device_t *mtd_dev;

        if (device_find(mtd->partition[index].name) != NULL) {
            continue;
        }
        mtd_dev = (im_mtd_block_device_t *)malloc(sizeof(*mtd_dev));
        if (mtd_dev == NULL) {
            ret = IM_ERR_NO_MEMORY;
            break;
        }

        mtd_dev->part = &mtd->partition[index];
        mtd_dev->blk.name = mtd_dev->part->name;
        mtd_dev->blk.type = Device_Class_Block;
        mtd_dev->blk.init = im_mtd_block_device_init;
        mtd_dev->blk.open = im_mtd_block_device_open;
        mtd_dev->blk.read = im_mtd_block_device_read;
        mtd_dev->blk.write = im_mtd_block_device_write;
        mtd_dev->blk.close = im_mtd_block_device_close;
        mtd_dev->blk.control = im_mtd_block_device_control;
        mtd_dev->blk.flag = IM_DEVICE_FLAG_RDWR | IM_DEVICE_FLAG_STANDALONE;
        mtd_dev->blk.user_data = NULL;

        ret = (error_code_t)device_register(&mtd_dev->blk);
        if (ret != IM_OK) {
            free(mtd_dev);
            break;
        }
        created |= (uint16_t)(1U << index);
    }

    if (ret != IM_OK) {
        im_mtd_block_devices_rollback(mtd, created);
    }

    return ret;
}

error_code_t im_mtd_block_devices_unregister(im_mtd_t *mtd)
{
    error_code_t first_ret = IM_OK;
    uint32_t index;

    IM_PARAM_CHECK(mtd != NULL);

    for (index = 0U; index < mtd->partition_count; index++) {
        device_t dev = device_find(mtd->partition[index].name);

        if (dev == NULL) {
            continue;
        }

        if ((device_unregister(dev) != IM_OK) && (first_ret == IM_OK)) {
            first_ret = (error_code_t)IM_ERR_IO;
        }
        free(dev);
    }

    return first_ret;
}
