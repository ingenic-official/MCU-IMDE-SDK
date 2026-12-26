#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "im_check.h"
#include "im_log.h"
#include "ramdisk_partition.h"
#include "ramdisk_device.h"

#ifdef CONFIG_DFS_ELMFAT

/*
 * FAT12 范围: 64K ~ 128M
 * FAT16 范围: 2M  ~ 2G
 * FAT32 范围: 32M ~ 2T
 * exFAT 范围: 2M ～ 128PB(2^57)
 *
 * dfs_elm FAT12/FAT16支持扇区最大字节数 (8192)
 * 扇区字节 512     最小块大小 > 64K
 * 扇区字节 1024    最小块大小 > 128K
 * 扇区字节 2048    最小块大小 > 256K
 * 扇区字节 4096    最小块大小 > 512K
 * 扇区字节 8192    最小块大小 > 1M
 *
 * dfs_elm FAT32
 * 扇区字节 512     最小块大小 > 32M + 272K
 *
 * dfs_elm exFAT
 * 扇区字节 512     最小块大小 > 2M + 31.5K
 * 扇区字节 1024    最小块大小 > 4M + 63K
 * 扇区字节 2048    最小块大小 > 8M + 126K
 * 扇区字节 4096    最小块大小 > 16M +252K
 * 扇区字节 8192    最小块大小 > 32M +504K
 */
#define RAMDISK_BLOCK_DEVICE_NAME           "ramdisk_ram0"

_Static_assert((CONFIG_DFS_ELM_RAMDISK_BLOCK_SIZE &
                (CONFIG_DFS_ELM_RAMDISK_BLOCK_SIZE - 1)) == 0,
               "CONFIG_DFS_ELM_RAMDISK_BLOCK_SIZE must be a power of two");

static int ramdisk_device_free_partition_information(ramdisk_block_partition_t *parts);

#if defined(CONFIG_DFS_DUMP) && defined(CONFIG_SDK_ENABLE_DEBUG_HELPERS)
static void dump_partition_params(ramdisk_block_partition_t *parts)
{
    ramdisk_block_partition_t *p_parts = NULL;

    if (parts == NULL) {
        IM_LOGW("no valid partition info");
        return;
    }

    IM_LOGI("mount partition param:");
    IM_LOGI("name            offset             size               sector_size mask");

    for (p_parts = parts; p_parts->name != NULL; p_parts++) {
        IM_LOGI("%-15s 0x%-16lx 0x%-16lx 0x%08lx 0x%08lx",
                p_parts->name,
                (unsigned long)p_parts->offset,
                (unsigned long)p_parts->size,
                (unsigned long)p_parts->sector_size,
                (unsigned long)p_parts->mask_flags);
    }
}
#endif


static int ramdisk_device_get_default_sector_size(void)
{
    return CONFIG_DFS_ELM_RAMDISK_BLOCK_SIZE;
}

/*
 * 检查文件系统类型是否为有效的FAT/exFAT, 并返回FAT sector size(单位:字节)
 *
 * 参数: buf 分区第一块内容, 大小:>=512
 * 返回值: -1   : 非FAT类型/未格式化
 *        other: sector size
 *
 * 实现和其他的存储介质check_fs_sector_size函数实现一样. 加ramdisk前缀方便阅读代码/跳转
 */
static inline int ramdisk_device_check_fs_sector_size(uint8_t *buf, uint32_t size)
{
#define BPB_BytsPerSec                  11 /* Sector size [byte] (WORD) */
#define BPB_SecPerClus                  13 /* Cluster size [sector] (BYTE) */
#define BPB_RsvdSecCnt                  14 /* Size of reserved area [sector] (WORD) */
#define BPB_NumFATs                     16 /* Number of FATs (BYTE) */
#define BPB_RootEntCnt                  17 /* Size of root directory area for FAT [entry] (WORD) */
#define BPB_FATSz16                     22 /* FAT size (16-bit) [sector] (WORD) */
#define BS_55AA                         510 /* Signature word (WORD) */

    uint32_t tmp;
    uint32_t value;
    uint8_t b;
    uint16_t ssize;
    uint8_t fat_num;
    uint16_t reserved_sec_cnt;
    uint16_t root_entry_cnt;
    uint16_t fat_size;

    /* FAT buf大小 检查 */
    if (size < 512) {
        return -1;
    }

    /* FAT 结束标志 检查 */
    value = 0xAA     << 8 | 0x55;
    tmp   = buf[BS_55AA + 1] << 8 | buf[BS_55AA];
    if (value != tmp) {
        return -1;
    }

    /* exFAT */
    if (!memcmp(buf, "\xEB\x76\x90" "EXFAT   ", 11)) {      /* It is an exFAT VBR */
        goto found_fat_type;
    }

    /* FAT Type */
    b = buf[0];
    if ((b == 0xEB) || (b == 0xE9) || (b == 0xE8)) {
        /* FAT32 */
        if (!memcmp(buf + 82, "FAT32   ", 8)) {
            goto found_fat_type;
        }

        /* FAT12/FAT16 格式判断 */
        ssize = (buf[BPB_BytsPerSec + 1] << 8) | buf[BPB_BytsPerSec];
        fat_num = buf[BPB_NumFATs];
        reserved_sec_cnt =
            (buf[BPB_RsvdSecCnt + 1] << 8) | buf[BPB_RsvdSecCnt];
        root_entry_cnt =
            (buf[BPB_RootEntCnt + 1] << 8) | buf[BPB_RootEntCnt];
        fat_size = buf[BPB_FATSz16];
        if (((ssize & (ssize - 1)) == 0) &&
            (reserved_sec_cnt != 0) &&
            ((fat_num - 1) <= 1) &&
            (root_entry_cnt != 0) &&
            (fat_size != 0)) {
            goto found_fat_type;
        }
    }

    return -1;

found_fat_type:
    return (buf[BPB_BytsPerSec + 1] << 8) | buf[BPB_BytsPerSec];
}



static int ramdisk_device_get_partition_sector_size(uint32_t pos, uint32_t size)
{
    int ret;
    int sector_size = ramdisk_device_get_default_sector_size();
    uint8_t *buffer;
    int ssize;

    buffer = (uint8_t *)malloc(size);
    if (buffer == NULL) {
        IM_LOGE("ramdisk device get partition malloc buffer failed. size=%lu",
                (unsigned long)size);
        goto default_sector_size;
    }

    ret = ramdisk_device_block_read(pos, size, buffer);
    if (ret < 0) {
        IM_LOGE("block device get partition read error");
        goto default_sector_size;
    }

    ssize = ramdisk_device_check_fs_sector_size(buffer, size);
    if (ssize > 0) {
        sector_size = ssize;
    }

default_sector_size:
    if (buffer != NULL) {
        free(buffer);
    }
    return sector_size;
}

static ramdisk_block_partition_t *get_ramdisk_device_default_partition_info(void)
{
    ramdisk_block_partition_t *parts;
    int index;
    int num_partition = 1 + 1;
    int sector_size;

    struct ramdisk_block *rdev = ramdisk_devices_info();
    if (rdev == NULL) {
        IM_LOGE("ramdisk device is invalid");
        return NULL;
    }

    parts = malloc(num_partition * sizeof(ramdisk_block_partition_t));
    if (parts == NULL) {
        IM_LOGE("ramdisk device malloc default partition info failed");
        return NULL;
    }

    uint32_t start_offset = (uint32_t)(rdev->start_addr); /* 0MByte */
    uint32_t part0_size = rdev->size;  /* Unit: Byte */

    sector_size = ramdisk_device_get_partition_sector_size(start_offset, 512);
    index = 0;
    parts[index].name        = RAMDISK_ROOT_PARTITION_NAME;
    parts[index].offset      = start_offset;    /* start address */
    parts[index].mask_flags  = PART_FLAG_RDWR | PART_TYPE_BLK;
    parts[index].size        = part0_size;
    parts[index].sector_size = sector_size;

    /* end of partition */
    index = 1;
    parts[index].name = NULL;

#if defined(CONFIG_DFS_DUMP) && defined(CONFIG_SDK_ENABLE_DEBUG_HELPERS)
    dump_partition_params(parts);
#endif

    return parts;
}

static ramdisk_block_partition_t *ramdisk_device_alloc_partition_information(void)
{
    ramdisk_block_partition_t *partition;

    partition = get_ramdisk_device_default_partition_info();

    return partition;
}

static int ramdisk_device_block_partition_init(const char *device_name)
{
    ramdisk_block_partition_t *flash_parts = ramdisk_device_alloc_partition_information();
    long ret;

    if (flash_parts == NULL) {
        return -IM_ERR_NO_MEMORY;
    }

    ret = ramdisk_block_device_init_partition_ops(device_name, flash_parts);
    if (ret < 0) {
        ramdisk_device_free_partition_information(flash_parts);
        return (int)ret;
    }

    return 0;
}

/*
 * 卸载分区
 */
static int ramdisk_device_free_partition_information(ramdisk_block_partition_t *parts)
{
    if (parts != NULL) {
        free(parts);
    }

    return 0;
}

static int ramdisk_device_block_partition_deinit(ramdisk_block_device_t *blk_device)
{
    long ret;

    ret = ramdisk_block_device_deinit_partition_ops(blk_device);
    if (ret < 0) {
        return (int)ret;
    }

    ramdisk_device_free_partition_information(blk_device->device_parts);

    blk_device->device_parts = NULL;

    return (int)ret;
}

/***********************************************************************
 *
 ***********************************************************************/
/*
 * ramdisk devices operation
 */


static error_code_t ramdisk_devices_blk_read(ramdisk_block_device_t *device,
                                             uint32_t offset,
                                             uint8_t *data,
                                             uint32_t length,
                                             uint32_t *read_count_out)
{
    int ret;

    (void)device;

    if ((read_count_out == NULL) || ((data == NULL) && (length != 0U))) {
        return IM_ERR_INVALID_PARAM;
    }

    *read_count_out = 0U;
    ret = ramdisk_device_block_read(offset, length, data);
    if (ret < 0) {
        return (error_code_t)(-ret);
    }

    *read_count_out = length;
    return IM_OK;
}

static error_code_t ramdisk_devices_blk_write(ramdisk_block_device_t *device,
                                              uint32_t offset,
                                              const uint8_t *data,
                                              uint32_t length,
                                              uint32_t *write_count_out)
{
    int ret;

    (void)device;

    if ((write_count_out == NULL) || ((data == NULL) && (length != 0U))) {
        return IM_ERR_INVALID_PARAM;
    }

    *write_count_out = 0U;
    ret = ramdisk_device_block_write(offset, length, data);
    if (ret < 0) {
        return (error_code_t)(-ret);
    }

    *write_count_out = length;
    return IM_OK;
}

static int ramdisk_devices_blk_erase(ramdisk_block_device_t *device,
                                     uint32_t offset,
                                     uint32_t length)
{
    (void)device;

    return (ramdisk_device_block_erase(offset, length) == IM_OK) ?
           (int)length : 0;
}

static const ramdisk_block_driver_ops_t ramdisk_blk_ops = {
    .read           = ramdisk_devices_blk_read,
    .write          = ramdisk_devices_blk_write,
    .erase_block    = ramdisk_devices_blk_erase,
};


int ramdisk_device_partitions_init(struct ramdisk_block *rdev)
{
    ramdisk_block_device_t *rblk_device;
    int ret;

    if (rdev == NULL) {
        return -IM_ERR_INVALID_PARAM;
    }

    rblk_device = malloc(sizeof(ramdisk_block_device_t));
    if (rblk_device == NULL) {
        IM_LOGE("ramdisk block device malloc failed");
        return -IM_ERR_NO_MEMORY;
    }

    memset(rblk_device, 0x00, sizeof(ramdisk_block_device_t));
    ret = snprintf(rblk_device->name, sizeof(rblk_device->name),
                   "%s", RAMDISK_BLOCK_DEVICE_NAME);
    if ((ret < 0) || ((size_t)ret >= sizeof(rblk_device->name))) {
        IM_LOGE("ramdisk block device name is too long");
        free(rblk_device);
        return -IM_ERR_INVALID_PARAM;
    }

    rblk_device->ops         = &ramdisk_blk_ops;
    rblk_device->block_size  = ramdisk_device_get_default_sector_size(); /* Max:8KByte: 该值目前没用到: 读/写/擦除按照sector size对齐操作 */
    rblk_device->block_start = (uint32_t)(rdev->start_addr);        /*  该值目前没用到 */
    rblk_device->block_end   = (uint32_t)(rdev->end_addr);          /*  该值目前没用到 */

    ret = (int)ramdisk_block_register_device(rblk_device->name, rblk_device);
    if (ret != IM_OK) {
        IM_LOGE("ramdisk block device register failed ret=%d", ret);
        free(rblk_device);
        return (ret < 0) ? ret : -ret;
    }

    ret = ramdisk_device_block_partition_init(rblk_device->name);
    if (ret < 0) {
        (void)ramdisk_block_unregister_device(rblk_device);
        free(rblk_device);
        return ret;
    }

    return 0;
}


int ramdisk_device_partitions_deinit(struct ramdisk_block *rdev)
{
    ramdisk_block_device_t *blk_device;
    char blk_name[IM_RAMDISK_BLOCK_NAME_MAX_LEN];
    int ret;

    (void)rdev;

    memset(blk_name, 0x00, sizeof(blk_name));
    ret = snprintf(blk_name, sizeof(blk_name), "%s",
                   RAMDISK_BLOCK_DEVICE_NAME);
    if ((ret < 0) || ((size_t)ret >= sizeof(blk_name))) {
        IM_LOGE("ramdisk block device name is too long");
        return -IM_ERR_INVALID_PARAM;
    }

    blk_device = (ramdisk_block_device_t *)device_find(blk_name);
    IM_INTERNAL_CHECK_RETURN(IM_CHECK_SCOPE_INTERNAL, blk_device != NULL,
                             -IM_ERR_NO_DEVICE);

    ret = ramdisk_device_block_partition_deinit(blk_device);
    if (ret < 0) {
        IM_LOGE("ramdisk block device partition deinit failed ret=%d", ret);
        return ret;
    }

    ret = (int)ramdisk_block_unregister_device(blk_device);
    if (ret != IM_OK) {
        IM_LOGE("ramdisk block device unregister failed ret=%d", ret);
        return (ret < 0) ? ret : -ret;
    }

    free(blk_device);

    return 0;
}

#endif
