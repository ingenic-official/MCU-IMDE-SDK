#include <stdbool.h>

#include <dfs_device.h>
#include "im_check.h"
#include "im_log.h"
#include <ramdisk_device_driver.h>

//#define RAMDISK_DEBUG

#ifdef RAMDISK_DEBUG
#define RAMDISK_DBG(...)      IM_LOGD(__VA_ARGS__)
#else
#define RAMDISK_DBG(...)
#endif

/* Device interface */
static int ramdisk_block_device_blk_init(device_t dev)
{
    (void)dev;

    return 0;
}

static int ramdisk_block_device_blk_open(device_t dev, uint16_t oflag)
{
    (void)dev;
    (void)oflag;

    return 0;
}

static int ramdisk_block_device_blk_close(device_t dev)
{
    (void)dev;

    return 0;
}

static int ramdisk_block_device_blk_control(device_t dev, uint8_t cmd, void *args)
{
    ramdisk_block_partition_t *device_part;

    if (dev == NULL) {
        return IM_ERR_INVALID_PARAM;
    }

    device_part = (ramdisk_block_partition_t *)dev;

    switch (cmd) {
    case IM_DEVICE_CTRL_BLK_GETGEOME: {
        struct device_blk_geometry *geometry;

        geometry = (struct device_blk_geometry *)args;
        if (geometry == NULL) {
            return IM_ERR_INVALID_PARAM;
        }
        if (device_part->sector_size == 0U) {
            return IM_ERR_INVALID_PARAM;
        }

        geometry->bytes_per_sector  = device_part->sector_size;
        geometry->sector_count      = device_part->size / device_part->sector_size;
        geometry->block_size        = device_part->sector_size;
        RAMDISK_DBG("geometry->sector_count=%lu block_size=%lu device->size=%lu\n",
                    (unsigned long)geometry->sector_count,
                    (unsigned long)geometry->block_size,
                    (unsigned long)(geometry->sector_count *
                                    geometry->block_size));
        break;
    }

    default:
        break;
    }

    return 0;
}

static bool ramdisk_block_partition_check_sector_range(
    const ramdisk_block_partition_t *device_part,
    uint64_t sector,
    uint32_t sector_count)
{
    uint64_t byte_offset;
    uint64_t byte_count;

    if ((device_part == NULL) ||
        (device_part->sector_size == 0U) ||
        (sector_count == 0U)) {
        return false;
    }

    byte_offset = sector * device_part->sector_size;
    byte_count = (uint64_t)sector_count * device_part->sector_size;

    return (byte_offset <= device_part->size) &&
           (byte_count <= ((uint64_t)device_part->size - byte_offset));
}

static bool ramdisk_block_partition_check_byte_range(
    const ramdisk_block_partition_t *device_part,
    uint32_t offset,
    uint32_t length)
{
    if (device_part == NULL) {
        return false;
    }

    return (offset <= device_part->size) &&
           (length <= (device_part->size - offset));
}

static bool ramdisk_block_device_has_ops(const ramdisk_block_device_t *blk_device)
{
    return (blk_device != NULL) &&
           (blk_device->ops != NULL) &&
           (blk_device->ops->read != NULL) &&
           (blk_device->ops->write != NULL) &&
           (blk_device->ops->erase_block != NULL);
}

static error_code_t ramdisk_block_device_blk_read(device_t dev, uint64_t pos,
                                                  void *buffer, uint32_t size,
                                                  uint32_t *read_count_out)
{
    ramdisk_block_partition_t *device_part;
    ramdisk_block_device_t *blk_device;
    uint32_t read_count = 0;
    uint8_t *ptr = (uint8_t *)buffer;
    uint32_t block_size;

    if ((dev == NULL) || (read_count_out == NULL) ||
        ((buffer == NULL) && (size != 0U))) {
        return IM_ERR_INVALID_PARAM;
    }
    *read_count_out = 0U;
    if (size == 0U) {
        return IM_ERR_INVALID_PARAM;
    }

    device_part = (ramdisk_block_partition_t *)dev;
    blk_device = (ramdisk_block_device_t *)device_part->user_data;
    block_size = device_part->sector_size;

    RAMDISK_DBG("%s name=%s position=%08llx size=%08lx\n",
                __func__, device_part->name,
                (unsigned long long)pos, (unsigned long)size);

    if (!(device_part->mask_flags & PART_FLAG_RDONLY)) {
        RAMDISK_DBG("ERROR: this device is unreadable,mask_flags = %04x\n",
                    device_part->mask_flags);
        return IM_ERR_PERMISSION_DENIED;
    }

    if (!ramdisk_block_partition_check_sector_range(device_part, pos, size)) {
        RAMDISK_DBG("ERROR: read overrun!\n");
        return IM_ERR_INVALID_PARAM;
    }

    while (read_count < size) {
        uint32_t bytes_read;

        /* It'a BLOCK device */
        if (block_device_read(blk_device, pos * block_size + device_part->offset,
                              ptr, block_size, &bytes_read) != IM_OK) {
            return IM_ERR_IO;
        }
        if (bytes_read != block_size) {
            *read_count_out = read_count;
            return IM_ERR_IO;
        }

        pos++;
        ptr += block_size;
        read_count++;
    }

    *read_count_out = read_count;
    return IM_OK;
}

static error_code_t ramdisk_block_device_blk_write(device_t dev, uint64_t pos,
                                                   const void *buffer,
                                                   uint32_t size,
                                                   uint32_t *write_count_out)
{
    ramdisk_block_partition_t *device_part;
    ramdisk_block_device_t *blk_device;
    uint32_t write_count = 0;
    uint8_t *ptr = (uint8_t *)buffer;
    uint32_t block_size;

    if ((dev == NULL) || (write_count_out == NULL) ||
        ((buffer == NULL) && (size != 0U))) {
        return IM_ERR_INVALID_PARAM;
    }
    *write_count_out = 0U;
    if (size == 0U) {
        return IM_ERR_INVALID_PARAM;
    }

    device_part = (ramdisk_block_partition_t *)dev;
    blk_device = (ramdisk_block_device_t *)device_part->user_data;
    block_size = device_part->sector_size;

    RAMDISK_DBG("%s name=%s position=%08llx size=%08lx\n",
                __func__, device_part->name,
                (unsigned long long)pos, (unsigned long)size);
    if (!(device_part->mask_flags & PART_FLAG_WRONLY)) {
        RAMDISK_DBG("ERROR: this device is unwritable,mask_flags = %04x\n",
                    device_part->mask_flags);
        return IM_ERR_READ_ONLY;
    }

    if (!ramdisk_block_partition_check_sector_range(device_part, pos, size)) {
        RAMDISK_DBG("ERROR: write overrun!\n");
        return IM_ERR_INVALID_PARAM;
    }

    while (write_count < size) {
        uint32_t bytes_written;

        /* It'a BLOCK device */
        //block_device_erase(blk_device, (pos * block_size + device_part->offset), block_size);
        if (block_device_write(blk_device, (pos * block_size + device_part->offset),
                               ptr, block_size, &bytes_written) != IM_OK) {
            return IM_ERR_IO;
        }
        if (bytes_written != block_size) {
            *write_count_out = write_count;
            return IM_ERR_IO;
        }

        pos++;
        ptr += block_size;
        write_count++;
    }

    *write_count_out = write_count;
    return IM_OK;
}


/******************************************************************************
 *
 * ramdisk_block_driver_ops
 *
 ******************************************************************************/

static error_code_t ramdisk_block_partition_blk_read(ramdisk_block_device_t *dev,
                                                     uint32_t offset,
                                                     uint8_t *buffer,
                                                     uint32_t length,
                                                     uint32_t *read_count_out)
{
    ramdisk_block_partition_t *device_part;
    ramdisk_block_device_t *blk_device;

    if ((dev == NULL) || (read_count_out == NULL) ||
        ((buffer == NULL) && (length != 0U))) {
        return IM_ERR_INVALID_PARAM;
    }
    *read_count_out = 0U;

    device_part = (ramdisk_block_partition_t *)dev;
    blk_device = (ramdisk_block_device_t *)device_part->user_data;

    RAMDISK_DBG("%s offset=%08lx size=%08lx\n", __func__,
                (unsigned long)offset, (unsigned long)length);
    if (!(device_part->mask_flags & PART_FLAG_RDONLY)) {
        RAMDISK_DBG("ERROR: this device is unreadable,mask_flags = %04x\n",
                    device_part->mask_flags);
        return IM_ERR_PERMISSION_DENIED;
    }

    if (device_part->mask_flags & PART_TYPE_MTD) {
        /* It'a MTD device */
        if (!ramdisk_block_partition_check_byte_range(device_part,
                                                      offset, length)) {
            RAMDISK_DBG("ERROR: read size > partition size, "
                        "pos=%lu, size=%lu, partition_size=%lu\n",
                        (unsigned long)offset, (unsigned long)length,
                        (unsigned long)device_part->size);
            return IM_ERR_INVALID_PARAM;
        }

        if (block_device_read(blk_device, (device_part->offset + offset), buffer,
                              length, read_count_out) != IM_OK) {
            return IM_ERR_IO;
        }

        return (*read_count_out == length) ? IM_OK : IM_ERR_IO;
    }

    RAMDISK_DBG("ERROR: unknown device type..\n");
    return IM_ERR_INVALID_PARAM;
}

static error_code_t ramdisk_block_partition_blk_write(ramdisk_block_device_t *dev,
                                                      uint32_t offset,
                                                      const uint8_t *buffer,
                                                      uint32_t length,
                                                      uint32_t *write_count_out)
{
    ramdisk_block_partition_t *device_part;
    ramdisk_block_device_t *blk_device;

    if ((dev == NULL) || (write_count_out == NULL) ||
        ((buffer == NULL) && (length != 0U))) {
        return IM_ERR_INVALID_PARAM;
    }
    *write_count_out = 0U;

    device_part = (ramdisk_block_partition_t *)dev;
    blk_device = (ramdisk_block_device_t *)device_part->user_data;

    RAMDISK_DBG("%s offset=%08lx size=%08lx\n", __func__,
                (unsigned long)offset, (unsigned long)length);

    if (!(device_part->mask_flags & PART_FLAG_WRONLY)) {
        RAMDISK_DBG("ERROR: this device is unwritable,mask_flags = %04x\n",
                    device_part->mask_flags);
        return IM_ERR_READ_ONLY;
    }

    if (device_part->mask_flags & PART_TYPE_MTD) {
        /* It'a MTD device */
        if (!ramdisk_block_partition_check_byte_range(device_part,
                                                      offset, length)) {
            RAMDISK_DBG("ERROR: write size > partition size, "
                        "pos=%lu, size=%lu, partition_size=%lu\n",
                        (unsigned long)offset, (unsigned long)length,
                        (unsigned long)device_part->size);
            return IM_ERR_INVALID_PARAM;
        }

        /* MTD device skip erase,user do it by himself */
        if (block_device_write(blk_device, (device_part->offset + offset), buffer,
                               length, write_count_out) != IM_OK) {
            return IM_ERR_IO;
        }

        return (*write_count_out == length) ? IM_OK : IM_ERR_IO;
    }

    RAMDISK_DBG("ERROR: unknown device type..\n");
    return IM_ERR_INVALID_PARAM;
}

static int ramdisk_block_partition_blk_erase(ramdisk_block_device_t *dev,
                                             uint32_t offset,
                                             uint32_t length)
{
    ramdisk_block_partition_t *device_part;
    ramdisk_block_device_t *blk_device;
    uint32_t block_size;

    if (dev == NULL) {
        return -IM_ERR_INVALID_PARAM;
    }

    device_part = (ramdisk_block_partition_t *)dev;
    blk_device = (ramdisk_block_device_t *)device_part->user_data;
    block_size = device_part->sector_size;

    RAMDISK_DBG("%s offset=%08lx size=%08lx\n", __func__,
                (unsigned long)offset, (unsigned long)length);

    if (device_part->mask_flags & PART_TYPE_MTD) {
        /* It'a MTD device */
        if (!ramdisk_block_partition_check_byte_range(device_part,
                                                      offset, length)) {
            RAMDISK_DBG("ERROR: erase size > partition size, "
                        "pos=%lu, size=%lu, partition_size=%lu\n",
                        (unsigned long)offset, (unsigned long)length,
                        (unsigned long)device_part->size);
            return 0;
        }

        if ((block_size == 0U) || ((length % block_size) != 0U)) {
            RAMDISK_DBG("ERROR: erase size must align to BLOCK SIZE\n");
            return 0;
        }

        block_device_erase(blk_device, (device_part->offset + offset), length);

        return length;
    }

    RAMDISK_DBG("ERROR: unknown device type..\n");
    return 0;
}


static const ramdisk_block_driver_ops_t block_part_blk_ops =
{
    .read                   = ramdisk_block_partition_blk_read,
    .write                  = ramdisk_block_partition_blk_write,
    .erase_block            = ramdisk_block_partition_blk_erase,
};

static long ramdisk_block_partition_ret_to_error(long ret)
{
    if (ret == IM_OK) {
        return IM_OK;
    }

    return (ret < 0) ? ret : -ret;
}

static long ramdisk_block_partition_register(
    ramdisk_block_device_t *blk_device,
    ramdisk_block_partition_t *device_part)
{
    long ret;

    if ((blk_device == NULL) || (device_part == NULL) ||
        (device_part->name == NULL)) {
        return -IM_ERR_INVALID_PARAM;
    }

    RAMDISK_DBG("part name: %s\n", device_part->name);

    if (device_part->mask_flags & PART_TYPE_BLK) {
        if (device_part->sector_size == 0U) {
            return -IM_ERR_INVALID_PARAM;
        }

        /* set device interface */
        device_part->blk.type       = Device_Class_Block;
        device_part->blk.name       = device_part->name;
        device_part->blk.init       = ramdisk_block_device_blk_init;
        device_part->blk.open       = ramdisk_block_device_blk_open;
        device_part->blk.read       = ramdisk_block_device_blk_read;
        device_part->blk.write      = ramdisk_block_device_blk_write;
        device_part->blk.close      = ramdisk_block_device_blk_close;
        device_part->blk.control    = ramdisk_block_device_blk_control;
        device_part->blk.flag       = IM_DEVICE_FLAG_RDWR | IM_DEVICE_FLAG_STANDALONE;

        device_part->user_data = blk_device;

        ret = device_register(&device_part->blk);
        ret = ramdisk_block_partition_ret_to_error(ret);
        if (ret < 0) {
            IM_LOGE("register block partition %s failed ret=%ld",
                    device_part->name, ret);
        }

        return ret;
    }

    if (device_part->mask_flags & PART_TYPE_MTD) {
        if (device_part->sector_size == 0U) {
            return -IM_ERR_INVALID_PARAM;
        }

        device_part->user_data = blk_device;

        device_part->device.block_size = device_part->sector_size;
        device_part->device.block_start = 0;
        device_part->device.block_end =
            device_part->size / device_part->sector_size;
        device_part->device.ops = &block_part_blk_ops;

        ret = ramdisk_block_register_device(device_part->name,
                                            &device_part->device);
        ret = ramdisk_block_partition_ret_to_error(ret);
        if (ret < 0) {
            IM_LOGE("register mtd partition %s failed ret=%ld",
                    device_part->name, ret);
        }

        return ret;
    }

    IM_LOGE("unknown device type");
    IM_LOGE("Device(%s) type must be PART_TYPE_BLK / PART_TYPE_MTD",
            device_part->name);
    return -IM_ERR_INVALID_PARAM;
}

static long ramdisk_block_partition_unregister(
    ramdisk_block_partition_t *device_part)
{
    long ret;

    if ((device_part == NULL) || (device_part->name == NULL)) {
        return -IM_ERR_INVALID_PARAM;
    }

    RAMDISK_DBG("part name: %s\n", device_part->name);

    if (device_part->mask_flags & PART_TYPE_BLK) {
        ret = device_unregister(&device_part->blk);
        ret = ramdisk_block_partition_ret_to_error(ret);
        if (ret < 0) {
            IM_LOGE("unregister block partition %s failed ret=%ld",
                    device_part->name, ret);
        }

        return ret;
    }

    if (device_part->mask_flags & PART_TYPE_MTD) {
        ret = ramdisk_block_unregister_device(&device_part->device);
        ret = ramdisk_block_partition_ret_to_error(ret);
        if (ret < 0) {
            IM_LOGE("unregister mtd partition %s failed ret=%ld",
                    device_part->name, ret);
        }

        return ret;
    }

    IM_LOGE("unknown device type");
    IM_LOGE("Device(%s) type must be PART_TYPE_BLK / PART_TYPE_MTD",
            device_part->name);
    return -IM_ERR_INVALID_PARAM;
}

static void ramdisk_block_partition_rollback(
    ramdisk_block_partition_t *parts,
    ramdisk_block_partition_t *stop_part)
{
    ramdisk_block_partition_t *device_part;

    for (device_part = parts; device_part < stop_part; device_part++) {
        (void)ramdisk_block_partition_unregister(device_part);
    }
}

long ramdisk_block_device_init_partition_ops(
    const char *device_name,
    ramdisk_block_partition_t *parts)
{
    ramdisk_block_partition_t *device_part;
    ramdisk_block_device_t *blk_device;
    long ret;

    if ((device_name == NULL) || (parts == NULL)) {
        return -IM_ERR_INVALID_PARAM;
    }

    blk_device = (ramdisk_block_device_t *)device_find(device_name);
    if (!ramdisk_block_device_has_ops(blk_device)) {
        return (blk_device == NULL) ? -IM_ERR_NO_DEVICE : -IM_ERR_INVALID_PARAM;
    }

    blk_device->device_parts = parts;
    for (device_part = parts; device_part->name != NULL; device_part++) {
        ret = ramdisk_block_partition_register(blk_device, device_part);
        if (ret < 0) {
            ramdisk_block_partition_rollback(parts, device_part);
            blk_device->device_parts = NULL;
            return ret;
        }
    }

    return 0;
}

long ramdisk_block_device_deinit_partition_ops(ramdisk_block_device_t *blk_device)
{
    ramdisk_block_partition_t *parts;
    ramdisk_block_partition_t *device_part;
    long ret;
    long first_ret = IM_OK;

    if (blk_device == NULL) {
        return -IM_ERR_INVALID_PARAM;
    }

    parts = blk_device->device_parts;
    if (parts == NULL) {
        return -IM_ERR_INVALID_PARAM;
    }

    for (device_part = parts; device_part->name != NULL; device_part++) {
        ret = ramdisk_block_partition_unregister(device_part);
        if ((ret < 0) && (first_ret == IM_OK)) {
            first_ret = ret;
        }
    }

    return first_ret;
}
