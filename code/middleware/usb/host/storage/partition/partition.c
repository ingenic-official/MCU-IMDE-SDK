/*
 * USB mass-storage to SDK storage/DFS bridge.
 *
 * The usb-storage driver (host/storage) drives the bulk-only/CBI/CB
 * transports and exports raw sectors through usb_host_mass_storage_read() and
 * usb_host_mass_storage_write(). This file plugs that device into the new SDK
 * storage stack:
 *
 *   usb_host_mass_storage_link_bind()
 *       im_storage_block_device_register()   one block device per LUN (udiskN)
 *       im_storage_partition_publish()       MBR/GPT -> udiskNpX children
 *       device_register()                    Device_Class_Block per partition
 *       dfs_mount()                          mounted at /udiskNpX
 *
 *   usb_host_mass_storage_unlink()
 *       reverse order, then usb_host_mass_storage_unbind()
 *
 * Both hooks run in thread context: bind on the driver's scan thread, unlink on
 * the disconnect path. Data buffers handed to usb_host_mass_storage_read()/
 * write() are cache-maintained by the USB core, so plain malloc() buffers are
 * fine.
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <common.h>
#include <os.h>

#include <usb/host_mass_storage.h>

#include <dfs_device.h>
#include <dfs_fs.h>
#include <filesystem_init.h>
#include <im_storage_block_device.h>
#include <im_storage_partition_map.h>

#include "partition.h"

/* Keep in sync with the driver's USB_STORAGE_MAX_LUNS (storage.h). */
#define USB_MSD_MAX_LUN         8
#define USB_MSD_NAME_LEN        24
/* Split large requests so one SCSI command stays bounded. */
#define USB_MSD_CHUNK_SECTORS       256
/*
 * Card readers and cheap flash media report sporadic transfer errors. Retry a
 * failing chunk a few times before reporting the error upwards (the same idea
 * as the SCSI error handler retry in Linux usb-storage).
 */
#define USB_MSD_XFER_RETRY      3
#define USB_MSD_XFER_RETRY_DELAY_MS 10
#define USB_MSD_FSTYPE          "elm"

struct usb_msd_lun;

struct usb_msd_partition {
    struct device device;       /* must stay first: cast from device_t */
    im_storage_block_device_t *block;
    char name[IM_STORAGE_PARTITION_NAME_CAPACITY + USB_MSD_NAME_LEN];
    char mount_path[DFS_PATH_MAX];
    bool mounted;
    struct usb_msd_partition *next;
};

struct usb_msd_lun {
    struct usb_storage_device *usb_dev;
    im_storage_block_device_t block;
    char name[USB_MSD_NAME_LEN];
    struct usb_msd_partition *parts;
};

static struct usb_msd_lun *s_luns[USB_MSD_MAX_LUN];
/* Partitions whose DFS device could not be released yet, see reap_retired(). */
static struct usb_msd_partition *s_retired;

/***********************************************************************
 * Raw LUN block device (udiskN)
 ***********************************************************************/

static error_code_t usb_msd_usb_to_im_error(int ret)
{
    if (ret == 0)
        return IM_OK;
    if (ret == -ENODEV)
        return IM_ERR_NO_DEVICE;
    return IM_ERR_IO;
}

static error_code_t usb_msd_transfer(struct usb_msd_lun *lun, void *buffer,
                     uint64_t offset, uint32_t length,
                     uint32_t *transferred_out, bool write)
{
    u8 *data = buffer;
    u32 block_size;
    uint64_t sector;
    u32 done = 0U;

    if ((lun == NULL) || (transferred_out == NULL) ||
        ((buffer == NULL) && (length != 0U)))
        return IM_ERR_INVALID_PARAM;

    block_size = lun->block.geometry.logical_block_size;
    if ((block_size == 0U) || ((offset % block_size) != 0U) ||
        ((length % block_size) != 0U))
        return IM_ERR_INVALID_PARAM;

    *transferred_out = 0U;
    sector = offset / block_size;

    while (done < length) {
        u32 sectors = (length - done) / block_size;
        u16 chunk;
        int attempt;
        int ret = -EIO;

        if (sectors > USB_MSD_CHUNK_SECTORS)
            sectors = USB_MSD_CHUNK_SECTORS;
        if (sector > UINT32_MAX)
            return IM_ERR_INVALID_PARAM;
        chunk = (u16)sectors;

        for (attempt = 0; attempt < USB_MSD_XFER_RETRY; attempt++) {
            ret = write ?
                usb_host_mass_storage_write(lun->usb_dev,
                                &data[done],
                                (u32)sector, chunk) :
                usb_host_mass_storage_read(lun->usb_dev,
                               &data[done],
                               (u32)sector, chunk);
            /* -ENODEV: the LUN is unbound, retrying cannot help. */
            if ((ret == 0) || (ret == -ENODEV))
                break;
            os_msleep(USB_MSD_XFER_RETRY_DELAY_MS);
        }
        if (ret != 0) {
            *transferred_out = done;
            return usb_msd_usb_to_im_error(ret);
        }

        done += (u32)chunk * block_size;
        sector += chunk;
    }

    *transferred_out = done;
    return IM_OK;
}

static error_code_t usb_msd_block_read(im_storage_block_device_t *device,
                       uint64_t offset, void *buffer,
                       uint32_t length,
                       uint32_t *transferred_out)
{
    if (device == NULL)
        return IM_ERR_INVALID_PARAM;
    return usb_msd_transfer(device->context, buffer, offset, length,
                transferred_out, false);
}

static error_code_t usb_msd_block_write(im_storage_block_device_t *device,
                    uint64_t offset, const void *buffer,
                    uint32_t length,
                    uint32_t *transferred_out)
{
    if (device == NULL)
        return IM_ERR_INVALID_PARAM;
    /* usb_msd_transfer() only touches the data for writes. */
    return usb_msd_transfer(device->context, (void *)buffer, offset, length,
                transferred_out, true);
}

static const im_storage_block_device_ops_t s_usb_msd_block_ops = {
    .read = usb_msd_block_read,
    .write = usb_msd_block_write,
    .erase = NULL,
};

/***********************************************************************
 * DFS block device for one published partition (udiskNpX)
 ***********************************************************************/

static int usb_msd_dfs_init(device_t device)
{
    (void)device;
    return 0;
}

static int usb_msd_dfs_open(device_t device, uint16_t oflag)
{
    struct usb_msd_partition *part = (struct usb_msd_partition *)device;

    (void)oflag;
    if ((part == NULL) || (part->block == NULL))
        return -IM_ERR_NO_DEVICE;

    return 0;
}

static int usb_msd_dfs_close(device_t device)
{
    (void)device;
    return 0;
}

static error_code_t usb_msd_dfs_read(device_t device, uint64_t sector,
                     void *buffer, uint32_t count,
                     uint32_t *read_count_out)
{
    struct usb_msd_partition *part = (struct usb_msd_partition *)device;
    uint32_t block_size;
    uint32_t transferred = 0U;
    error_code_t status;

    if ((part == NULL) || (part->block == NULL))
        return IM_ERR_NO_DEVICE;

    block_size = part->block->geometry.logical_block_size;
    if ((block_size == 0U) || (read_count_out == NULL) ||
        ((buffer == NULL) && (count != 0U)) ||
        (sector > UINT64_MAX / block_size) ||
        (count > UINT32_MAX / block_size))
        return IM_ERR_INVALID_PARAM;

    status = im_storage_block_read(part->block, sector * block_size, buffer,
                       count * block_size, &transferred);
    *read_count_out = transferred / block_size;
    return status;
}

static error_code_t usb_msd_dfs_write(device_t device, uint64_t sector,
                      const void *buffer, uint32_t count,
                      uint32_t *write_count_out)
{
    struct usb_msd_partition *part = (struct usb_msd_partition *)device;
    uint32_t block_size;
    uint32_t transferred = 0U;
    error_code_t status;

    if ((part == NULL) || (part->block == NULL))
        return IM_ERR_NO_DEVICE;

    block_size = part->block->geometry.logical_block_size;
    if ((block_size == 0U) || (write_count_out == NULL) ||
        ((buffer == NULL) && (count != 0U)) ||
        (sector > UINT64_MAX / block_size) ||
        (count > UINT32_MAX / block_size))
        return IM_ERR_INVALID_PARAM;

    status = im_storage_block_write(part->block, sector * block_size, buffer,
                    count * block_size, &transferred);
    *write_count_out = transferred / block_size;
    return status;
}

static int usb_msd_dfs_control(device_t device, uint8_t command, void *args)
{
    struct usb_msd_partition *part = (struct usb_msd_partition *)device;

    if ((part == NULL) || (part->block == NULL))
        return -IM_ERR_NO_DEVICE;

    if (command == IM_DEVICE_CTRL_BLK_GETGEOME) {
        struct device_blk_geometry *geometry = args;

        if (geometry == NULL)
            return -IM_ERR_INVALID_PARAM;
        geometry->bytes_per_sector =
            part->block->geometry.logical_block_size;
        geometry->sector_count = part->block->geometry.block_count;
        geometry->block_size =
            part->block->geometry.logical_block_size;
    }

    return 0;
}

static void usb_msd_partition_unmount(struct usb_msd_partition *part)
{
    int ret;

    if (!part->mounted)
        return;

    ret = dfs_unmount(part->mount_path);
    if (ret != 0) {
        /*
         * -IM_ERR_NOT_FOUND means there is no mounted filesystem at that
         * path: the user already unmounted it from the DFS shell
         * ('umount /udisk0p0'). Treat that as unmounted so the partition
         * can be released instead of being kept in the retired list.
         */
        if (im_dfs_get_errno() != -IM_ERR_NOT_FOUND) {
            printf("usb-storage: %s unmount failed, errno %d\n",
                   part->mount_path, im_dfs_get_errno());
            return;
        }
    }

    part->mounted = false;
    (void)im_dfs_mount_point_remove(part->mount_path);
}

static void usb_msd_partition_mount(struct usb_msd_partition *part)
{
    error_code_t status;
    bool created = false;

    status = im_dfs_mount_point_create(part->mount_path);
    if (status == IM_OK) {
        created = true;
    } else if (status != IM_ERR_ALREADY_EXISTS) {
        printf("usb-storage: create %s failed (%d)\n",
               part->mount_path, (int)status);
        return;
    }

    if (dfs_mount(part->name, part->mount_path, USB_MSD_FSTYPE, 0U,
              NULL) != 0) {
        printf("usb-storage: no %s filesystem on %s, errno %d\n",
               USB_MSD_FSTYPE, part->name, im_dfs_get_errno());
        /*
         * Same as the SDK MSC DFS adapter: do not leave an empty mount
         * point behind. The block device itself stays registered, so the
         * application can still mount it manually.
         */
        if (created)
            (void)im_dfs_mount_point_remove(part->mount_path);
        return;
    }

    part->mounted = true;
    printf("usb-storage: %s mounted at %s\n", part->name, part->mount_path);
}

static error_code_t usb_msd_partition_add(struct usb_msd_lun *lun,
                      im_storage_block_device_t *block)
{
    struct usb_msd_partition *part;
    int ret;

    part = calloc(1U, sizeof(*part));
    if (part == NULL)
        return IM_ERR_NO_MEMORY;

    part->block = block;
    (void)snprintf(part->name, sizeof(part->name), "%s", block->name);
    (void)snprintf(part->mount_path, sizeof(part->mount_path), "/%s",
               block->name);
    part->device.name = part->name;
    part->device.type = Device_Class_Block;
    part->device.init = usb_msd_dfs_init;
    part->device.open = usb_msd_dfs_open;
    part->device.close = usb_msd_dfs_close;
    part->device.read = usb_msd_dfs_read;
    part->device.write = usb_msd_dfs_write;
    part->device.control = usb_msd_dfs_control;
    part->device.flag = IM_DEVICE_FLAG_RDWR | IM_DEVICE_FLAG_STANDALONE;

    ret = device_register(&part->device);
    if (ret != 0) {
        free(part);
        return (error_code_t)ret;
    }

    usb_msd_partition_mount(part);

    part->next = lun->parts;
    lun->parts = part;
    return IM_OK;
}

static void usb_msd_lun_release_parts(struct usb_msd_lun *lun)
{
    struct usb_msd_partition *part = lun->parts;

    lun->parts = NULL;
    while (part != NULL) {
        struct usb_msd_partition *next = part->next;
        uint32_t refs = 0U;

        part->next = NULL;
        usb_msd_partition_unmount(part);
        (void)device_unregister(&part->device);
        (void)device_ref_count_get(&part->device, &refs);

        /*
         * The filesystem may still reference the device (for example the
         * unmount failed while the disk was already unplugged). Keep the
         * memory alive instead of leaving a dangling mount entry behind.
         */
        if (part->mounted || (refs != 0U)) {
            part->next = s_retired;
            s_retired = part;
        } else {
            free(part);
        }

        part = next;
    }
}

/*
 * Reclaim partitions that could not be released on unplug. Called from the
 * bind/unlink hooks, which both run in thread context.
 */
static void usb_msd_reap_retired(void)
{
    struct usb_msd_partition **link = &s_retired;

    while (*link != NULL) {
        struct usb_msd_partition *part = *link;
        uint32_t refs = 0U;

        (void)usb_msd_partition_unmount(part);
        (void)device_ref_count_get(&part->device, &refs);
        if (!part->mounted && (refs == 0U)) {
            *link = part->next;
            free(part);
            continue;
        }

        link = &part->next;
    }
}

static void usb_msd_lun_publish(struct usb_msd_lun *lun)
{
    u32 index;

    for (index = 0U; index < IM_STORAGE_PARTITION_MAP_CAPACITY; index++) {
        char name[IM_STORAGE_PARTITION_NAME_CAPACITY + USB_MSD_NAME_LEN];
        im_storage_block_device_t *block = NULL;
        error_code_t status;

        (void)snprintf(name, sizeof(name), "%sp%lu", lun->name,
                   (unsigned long)index);
        status = im_storage_block_device_find(name, &block);
        if ((status != IM_OK) || (block == NULL))
            continue;

        status = usb_msd_partition_add(lun, block);
        if (status != IM_OK) {
            printf("usb-storage: register %s failed (%d)\n",
                   name, (int)status);
        }
    }
}

/***********************************************************************
 * Driver hooks
 ***********************************************************************/

static int usb_msd_status_to_errno(error_code_t status)
{
    switch (status) {
    case IM_ERR_INVALID_PARAM:
        return -EINVAL;
    case IM_ERR_NO_MEMORY:
        return -ENOMEM;
    case IM_ERR_ALREADY_REGISTERED:
        return -EEXIST;
    case IM_ERR_BUSY:
        return -EBUSY;
    case IM_ERR_NO_DEVICE:
        return -ENODEV;
    case IM_ERR_NOT_FOUND:
        return -ENOENT;
    case IM_ERR_IO:
        return -EIO;
    default:
        return -EIO;
    }
}

int usb_host_mass_storage_link_bind(struct usb_storage_device *dev)
{
    struct usb_msd_lun *lun;
    error_code_t status;

    if ((dev == NULL) || (dev->index >= USB_MSD_MAX_LUN))
        return -EINVAL;

    usb_msd_reap_retired();

    lun = calloc(1U, sizeof(*lun));
    if (lun == NULL)
        return -ENOMEM;

    lun->usb_dev = dev;
    (void)snprintf(lun->name, sizeof(lun->name), "udisk%u", dev->index);
    lun->block.name = lun->name;
    lun->block.context = lun;
    lun->block.ops = &s_usb_msd_block_ops;
    lun->block.geometry.logical_block_size = dev->block_size;
    lun->block.geometry.block_count = dev->block_count;
    lun->block.geometry.erase_granularity_blocks = 0U;

    printf("usb-storage: %s block size %u, block count %llu\n", lun->name,
           dev->block_size, dev->block_count);

    status = im_storage_block_device_register(&lun->block);
    if (status != IM_OK) {
        printf("usb-storage: register %s failed (%d)\n", lun->name,
               (int)status);
        free(lun);
        return usb_msd_status_to_errno(status);
    }

    status = im_storage_partition_publish(&lun->block);
    if (status != IM_OK) {
        printf("usb-storage: publish %s partitions failed (%d)\n",
               lun->name, (int)status);
        (void)im_storage_block_device_unregister(&lun->block);
        free(lun);
        return usb_msd_status_to_errno(status);
    }

    usb_msd_lun_publish(lun);

    s_luns[dev->index] = lun;
    dev->user_data = lun;
    return 0;
}

void usb_host_mass_storage_unlink(struct usb_storage_device *dev)
{
    struct usb_msd_lun *lun = NULL;

    if ((dev != NULL) && (dev->index < USB_MSD_MAX_LUN))
        lun = s_luns[dev->index];

    if (lun != NULL) {
        usb_msd_lun_release_parts(lun);
        (void)im_storage_partition_unpublish(&lun->block);
        lun->block.available = false;
        (void)im_storage_block_device_unregister(&lun->block);
        s_luns[dev->index] = NULL;
        dev->user_data = NULL;
        free(lun);
    }

    usb_msd_reap_retired();

    /* Always unbind: the driver waits for this before releasing the device. */
    usb_host_mass_storage_unbind(dev);
}
