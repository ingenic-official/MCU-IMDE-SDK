#include <inttypes.h>
#include <usb/gadget_mass_storage.h>
#include "../im_usb_example.h"

/* 目前只有nor flash支持模拟u盘，nor支持fat文件系统，windows可以识别。
 * nand flash不支持模拟u盘，nand使用yaffs2等文件系统，windows无法识别
 */
#ifdef CONFIG_MIDDLEWARE_SFC_NOR

#include "mtd/include/im_mtd.h"
#include "mtd/include/im_mtd_block.h"
#include "im_sfc_device.h"

/* The second NOR partition is exposed as the USB disk.  Keep the first
 * partition reserved for the boot image, matching the legacy example. */
#define USB_NOR_PARTITION_INDEX 1U

/* SCSI and FAT hosts expect power-of-two logical blocks that are no larger
 * than a host page.  The NOR erase sector is only the MTD transport
 * granularity, so it must not be reported as the disk block size. */
#define USB_LOGICAL_BLOCK_SIZE 0x1000U

static const im_mtd_partition_t *s_usb_partition;
static uint32_t s_logical_block_size;
static uint8_t *s_sector_cache;
static uint32_t s_cached_sector;
static bool s_cache_valid;

static const struct gadget_id s_usb_id = {
    .vendor_id     = 0x0525,
    .product_id    = 0xa4a5
};

static void fsg_sector_cache_release(void)
{
    if (s_sector_cache != NULL) {
        sys_cache_free(s_sector_cache);
        s_sector_cache = NULL;
    }
    s_cache_valid = false;
}

static bool fsg_range_is_valid(const void *buf, int count, u64 pos)
{
    return (buf != NULL) && (count > 0) &&
           (pos <= UINT32_MAX) &&
           (((uint64_t)pos + (uint32_t)count) <= s_usb_partition->size) &&
           (((uint32_t)pos % s_logical_block_size) == 0U) &&
           (((uint32_t)count % s_logical_block_size) == 0U);
}

/* Keep one whole NOR erase sector in RAM: the host works in logical blocks
 * that are much smaller than the erase sector. */
static error_code_t fsg_sector_load(uint32_t sector)
{
    uint32_t loaded = 0U;
    error_code_t ret;

    if (s_cache_valid && (s_cached_sector == sector)) {
        return IM_OK;
    }

    ret = im_mtd_block_read(s_usb_partition, sector, s_sector_cache, 1U, &loaded);
    if ((ret != IM_OK) || (loaded != 1U)) {
        s_cache_valid = false;
        return (ret != IM_OK) ? ret : IM_ERR_IO;
    }

    s_cached_sector = sector;
    s_cache_valid = true;
    return IM_OK;
}

static int fsg_read_callback(void *buf, int count, u64 pos)
{
    uint8_t *dst = (uint8_t *)buf;
    uint32_t total;
    uint32_t done = 0U;

    if (!fsg_range_is_valid(buf, count, pos)) {
        return -IM_ERR_INVALID_PARAM;
    }

    total = (uint32_t)count;

    while (done < total) {
        uint32_t offset = (uint32_t)pos + done;
        uint32_t sector = offset / s_usb_partition->sector_size;
        uint32_t in_sector = offset % s_usb_partition->sector_size;
        uint32_t chunk = s_usb_partition->sector_size - in_sector;
        error_code_t ret;

        if (chunk > (total - done)) {
            chunk = total - done;
        }

        ret = fsg_sector_load(sector);
        if (ret != IM_OK) {
            return (done == 0U) ? -((int)ret) : (int)done;
        }

        memcpy(dst + done, s_sector_cache + in_sector, chunk);
        done += chunk;
    }

    return (int)done;
}

static int fsg_write_callback(const void *buf, int count, u64 pos)
{
    const uint8_t *src = (const uint8_t *)buf;
    uint32_t total;
    uint32_t done = 0U;

    if (!fsg_range_is_valid(buf, count, pos)) {
        return -IM_ERR_INVALID_PARAM;
    }

    total = (uint32_t)count;

    while (done < total) {
        uint32_t offset = (uint32_t)pos + done;
        uint32_t sector = offset / s_usb_partition->sector_size;
        uint32_t in_sector = offset % s_usb_partition->sector_size;
        uint32_t chunk = s_usb_partition->sector_size - in_sector;
        uint32_t written = 0U;
        error_code_t ret;

        if (chunk > (total - done)) {
            chunk = total - done;
        }

        /* NOR must be erased per whole sector, so read the sector back,
         * overlay the incoming bytes and rewrite it. */
        ret = fsg_sector_load(sector);
        if (ret != IM_OK) {
            return (done == 0U) ? -((int)ret) : (int)done;
        }

        memcpy(s_sector_cache + in_sector, src + done, chunk);

        ret = im_mtd_block_write(s_usb_partition, sector,
                                 s_sector_cache, 1U, &written);
        if ((ret != IM_OK) || (written != 1U)) {
            s_cache_valid = false;
            ret = (ret != IM_OK) ? ret : IM_ERR_IO;
            return (done == 0U) ? -((int)ret) : (int)done;
        }

        done += chunk;
    }

    return (int)done;
}

static struct fsg_lun_config s_mass_storage_lun_config = {
    .read_callback = fsg_read_callback,
    .write_callback = fsg_write_callback,

    .ro = 0,
    .removable = 1,
    .cdrom = 0,

    .num_sectors = 0,
    .block_size = 0,
};

static void mass_storage_connect_callback(int connect)
{
    printf("mass_storage_connect_callback %d\n", connect);
}

static struct fsg_config s_mass_storage_config = {
    .nluns = 1,
    .luns = &s_mass_storage_lun_config,
    .connect_cb = mass_storage_connect_callback,
};

error_code_t im_usb_example_gadget_mass_storage_nor_run(void)
{
    im_mtd_t *mtd;
    uint32_t partition_count;
    error_code_t ret;

    /* core_v1_early_init() registers the board SFC device before this example
     * runs. start() is idempotent when the file system already started it. */
    ret = im_sfc_device_start(IM_SFC_DEVICE_ID_DEFAULT);
    if (ret != IM_OK) {
        return ret;
    }

    mtd = im_sfc_device_mtd_get(IM_SFC_DEVICE_ID_DEFAULT);
    if (mtd == NULL) {
        printf("NOR board MTD is unavailable\n");
        return IM_ERR_NOT_READY;
    }

    ret = im_mtd_partition_count(mtd, &partition_count);
    if ((ret != IM_OK) || (partition_count <= USB_NOR_PARTITION_INDEX)) {
        printf("NOR USB partition is unavailable\n");
        return (ret != IM_OK) ? ret : IM_ERR_NOT_FOUND;
    }

    ret = im_mtd_partition_get(mtd, USB_NOR_PARTITION_INDEX, &s_usb_partition);
    if (ret != IM_OK) {
        return ret;
    }

    if ((s_usb_partition->sector_size == 0U) ||
        ((s_usb_partition->size % USB_LOGICAL_BLOCK_SIZE) != 0U)) {
        return IM_ERR_INVALID_PARAM;
    }

    /* Release the cache of a previous invocation before re-allocating it. */
    fsg_sector_cache_release();

    /* The flash read path may use DMA, so keep the bounce buffer cache-line
     * aligned. */
    s_sector_cache = cache_align_malloc(s_usb_partition->sector_size);
    if (s_sector_cache == NULL) {
        return IM_ERR_NO_MEMORY;
    }
    s_cache_valid = false;

    s_logical_block_size = USB_LOGICAL_BLOCK_SIZE;
    s_mass_storage_lun_config.block_size = s_logical_block_size;
    s_mass_storage_lun_config.num_sectors =
        s_usb_partition->size / s_logical_block_size;
    printf("NOR USB partition: %s offset=0x%" PRIx32 " size=0x%" PRIx32
           " block=0x%" PRIx32 " sectors=%llu\n",
           s_usb_partition->name, s_usb_partition->offset,
           s_usb_partition->size, s_logical_block_size,
           s_mass_storage_lun_config.num_sectors);

    if (usb_core_init() != 0) {
        fsg_sector_cache_release();
        return IM_ERR_NOT_READY;
    }

    if (gadget_mass_storage_init(&s_usb_id, &s_mass_storage_config) != 0) {
        usb_core_exit();
        fsg_sector_cache_release();
        return IM_ERR_NOT_READY;
    }

    return IM_OK;
}

#endif /* CONFIG_MIDDLEWARE_SFC_NOR */
