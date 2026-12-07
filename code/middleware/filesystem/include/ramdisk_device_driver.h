#ifndef IM_RAMDISK_BLOCK_DRIVER_H
#define IM_RAMDISK_BLOCK_DRIVER_H

#include <dfs_device.h>

#define IM_RAMDISK_BLOCK_NAME_MAX_LEN   64U

typedef struct ramdisk_block_device_t ramdisk_block_device_t;
typedef struct ramdisk_block_driver_ops_t ramdisk_block_driver_ops_t;
typedef struct ramdisk_block_partition_t ramdisk_block_partition_t;

struct ramdisk_block_device_t {
    struct device parent;
    /* Max device name length, including the terminating null byte. */
    char name[IM_RAMDISK_BLOCK_NAME_MAX_LEN];

    uint32_t block_size;     /* The Block size in the ramdisk uint:Byte */
    uint32_t block_start;    /* The start of available address */
    uint32_t block_end;      /* The end of available address */

    /* Operations interface. It must be non-NULL before registration. */
    const ramdisk_block_driver_ops_t *ops;
    ramdisk_block_partition_t *device_parts;
};

struct ramdisk_block_driver_ops_t {
    error_code_t (*read)(ramdisk_block_device_t *device, uint32_t offset,
                         uint8_t *data, uint32_t length,
                         uint32_t *read_count_out);
    error_code_t (*write)(ramdisk_block_device_t *device, uint32_t offset,
                          const uint8_t *data, uint32_t length,
                          uint32_t *write_count_out);

    int (*erase_block)(ramdisk_block_device_t *device, uint32_t offset,
                       uint32_t length);
};

/*
 * Partition
 */
#define PART_FLAG_RDONLY                0x0001
#define PART_FLAG_WRONLY                0x0002
#define PART_FLAG_RDWR                  0x0003

#define PART_TYPE_BLK                   0x0010
#define PART_TYPE_MTD                   0x0020


struct ramdisk_block_partition_t {
    union {
        ramdisk_block_device_t device;
        struct device blk;
    };

    char *name;
    uint32_t offset;            /* offset within the master RAM space */
    uint32_t size;              /* partition size */
    uint32_t sector_size;       /* sector size: unit Byte. 同一个存储介质不同分区烧录不同镜像sector size可以不相同 */
    uint32_t mask_flags;        /* master MTD flags to mask out for this partition */
    void *user_data;            /* hold parent device */
};

long ramdisk_block_register_device(const char *name,
                                   ramdisk_block_device_t *device);
long ramdisk_block_unregister_device(ramdisk_block_device_t *device);

long ramdisk_block_device_init_partition_ops(const char *device_name,
                                             ramdisk_block_partition_t *parts);
long ramdisk_block_device_deinit_partition_ops(
    ramdisk_block_device_t *blk_device);

static inline error_code_t block_device_read(ramdisk_block_device_t *device,
                                             uint32_t offset,
                                             uint8_t *data,
                                             uint32_t length,
                                             uint32_t *read_count_out)
{
    if ((device == NULL) || (device->ops == NULL) ||
        (device->ops->read == NULL)) {
        return IM_ERR_INVALID_PARAM;
    }

    return device->ops->read(device, offset, data, length, read_count_out);
}

static inline error_code_t block_device_write(ramdisk_block_device_t *device,
                                              uint32_t offset,
                                              const uint8_t *data,
                                              uint32_t length,
                                              uint32_t *write_count_out)
{
    if ((device == NULL) || (device->ops == NULL) ||
        (device->ops->write == NULL)) {
        return IM_ERR_INVALID_PARAM;
    }

    return device->ops->write(device, offset, data, length, write_count_out);
}

static inline long block_device_erase(ramdisk_block_device_t *device,
                                      uint32_t offset,
                                      uint32_t length)
{
    if ((device == NULL) || (device->ops == NULL) ||
        (device->ops->erase_block == NULL)) {
        return -IM_ERR_INVALID_PARAM;
    }

    return device->ops->erase_block(device, offset, length);
}

#endif /* IM_RAMDISK_BLOCK_DRIVER_H */
