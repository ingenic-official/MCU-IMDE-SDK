/*
 * Copyright (c) 2021, Ingenic Semiconductor
 *
 */
#include <stdint.h>
#include <stdio.h>

#include <lds_symbol.h>

#include "im_error.h"
#include "im_heap.h"
#include "im_log.h"
#include "lib/im_ramdisk.h"
#include "ramdisk_device.h"
#include "ramdisk_partition.h"

#define RAMDISK_DEVICE_NAME "ramdisk_dev"

static struct ramdisk_block *ramdisk_device_alloc(uint32_t size);
static error_code_t ramdisk_device_free(struct ramdisk_block *rdev);
static int ramdisk_device_address_to_offset(struct ramdisk_block *rdev,
                                            uint32_t address,
                                            uint32_t length,
                                            uint32_t *offset_out);

static struct ramdisk_block *ramdisk_dev;

int ramdisk_devices_init(void)
{
#ifdef CONFIG_DFS_ROOT_DEVICE_RAMDISK
    int ret;

    if (ramdisk_dev != NULL) {
        return 0;
    }

    ramdisk_dev = ramdisk_device_alloc(RAMDISK_DEVICE_SIZE);
    if (ramdisk_dev == NULL) {
        return -IM_ERR_NO_MEMORY;
    }

#ifdef CONFIG_DFS_ELMFAT
    ret = ramdisk_device_partitions_init(ramdisk_dev);
    if (ret < 0) {
        error_code_t destroy_ret;

        destroy_ret = ramdisk_device_free(ramdisk_dev);
        if (destroy_ret != IM_OK) {
            IM_LOGE("ramdisk device free failed ret=%d", (int)destroy_ret);
        }
        ramdisk_dev = NULL;
        return ret;
    }
#endif
#endif

    return 0;
}

/*
 * 相关deinit 函数未测试
 */
int ramdisk_devices_deinit(void)
{
#ifdef CONFIG_DFS_ROOT_DEVICE_RAMDISK
    int ret;

    if (ramdisk_dev == NULL) {
        return 0;
    }

#ifdef CONFIG_DFS_ELMFAT
    ret = ramdisk_device_partitions_deinit(ramdisk_dev);
    if (ret < 0) {
        IM_LOGE("ramdisk device partitions deinit failed ret=%d", ret);
        return ret;
    }
#endif
    ret = ramdisk_device_free(ramdisk_dev);
    if (ret != IM_OK) {
        IM_LOGE("ramdisk device free failed ret=%d", (int)ret);
        return -ret;
    }
    ramdisk_dev = NULL;
#endif

    return 0;
}

/*
 * 获取loader程序传递的ramdisk容量大小
 * 返回值: ramdisk的容量大小 单位:字节
 */
static uint32_t ramdisk_device_get_mapped_fs_size(void)
{
#ifdef CONFIG_RAMDISK_DEVICE_MAPPED_PRE_LOAD
    uint32_t usable_size;

    usable_size = (uint32_t)im_heap_get_end() -
                  (uint32_t)im_heap_get_start();
    if (usable_size < _mapped_rtosdata_size) {
        IM_LOGW("mapped filesystem size(0x%lx) is bigger than heap usable size(0x%lx)",
                (unsigned long)_mapped_rtosdata_size,
                (unsigned long)usable_size);
        IM_LOGW("ramdisk use malloc default size");
        return 0;
    }

    return _mapped_rtosdata_size;
#else
    return 0;
#endif
}

static struct ramdisk_block *ramdisk_device_alloc(uint32_t size)
{
    struct ramdisk_block *rdev;
    void *ramdisk_device_addr_base;
    uint32_t ramdisk_device_size;
    uint32_t mapped_size;
    error_code_t ret;

    mapped_size = ramdisk_device_get_mapped_fs_size();
    if (mapped_size != 0U) {
        ramdisk_device_size = mapped_size;
        ramdisk_device_addr_base = (void *)((uint32_t)im_heap_get_end() -
                                            ramdisk_device_size);
        ret = im_ramdisk_create_mapped(&rdev, RAMDISK_DEVICE_NAME,
                                       ramdisk_device_addr_base,
                                       ramdisk_device_size);
        if (ret != IM_OK) {
            IM_LOGE("ramdisk device map workspace size(%lu) failed ret=%d",
                    (unsigned long)ramdisk_device_size, (int)ret);
            return NULL;
        }

        IM_LOGI("use loader(SPL) prepared filesystem. ramdisk start address=%p size=%lu",
                ramdisk_device_addr_base, (unsigned long)ramdisk_device_size);
        return rdev;
    }

    ramdisk_device_size = size;
    ret = im_ramdisk_create_heap(&rdev, RAMDISK_DEVICE_NAME,
                                 ramdisk_device_size);
    if (ret != IM_OK) {
        IM_LOGE("ramdisk device alloc workspace size(%lu) failed ret=%d",
                (unsigned long)ramdisk_device_size, (int)ret);
        return NULL;
    }

    return rdev;
}

static error_code_t ramdisk_device_free(struct ramdisk_block *rdev)
{
    return im_ramdisk_destroy(rdev);
}

struct ramdisk_block *ramdisk_devices_info(void)
{
    return ramdisk_dev;
}

static int ramdisk_device_address_to_offset(struct ramdisk_block *rdev,
                                            uint32_t address,
                                            uint32_t length,
                                            uint32_t *offset_out)
{
    uintptr_t start;
    uintptr_t end;
    uintptr_t current;

    if ((rdev == NULL) || (offset_out == NULL)) {
        return -IM_ERR_INVALID_PARAM;
    }

    start = (uintptr_t)rdev->start_addr;
    end = (uintptr_t)rdev->end_addr;
    current = (uintptr_t)address;

    if ((current < start) || (current > end) ||
        ((uintptr_t)length > (end - current))) {
        IM_LOGE("ramdisk address=0x%lx length=0x%lx out of range(0x%lx ~ 0x%lx)",
                (unsigned long)current, (unsigned long)length,
                (unsigned long)start, (unsigned long)end);
        return -IM_ERR_INVALID_PARAM;
    }

    *offset_out = (uint32_t)(current - start);
    return IM_OK;
}

int ramdisk_device_block_read(uint32_t address, uint32_t length, void *buffer)
{
    struct ramdisk_block *rdev;
    uint32_t offset;
    int result;
    error_code_t ret;

    rdev = ramdisk_devices_info();
    if (rdev == NULL) {
        return -IM_ERR_NO_DEVICE;
    }

    result = ramdisk_device_address_to_offset(rdev, address, length, &offset);
    if (result != IM_OK) {
        return result;
    }

    ret = im_ramdisk_read(rdev, offset, buffer, length);
    return (ret == IM_OK) ? 0 : -(int)ret;
}

int ramdisk_device_block_write(uint32_t address, uint32_t length,
                               const void *buffer)
{
    struct ramdisk_block *rdev;
    uint32_t offset;
    int result;
    error_code_t ret;

    rdev = ramdisk_devices_info();
    if (rdev == NULL) {
        return -IM_ERR_NO_DEVICE;
    }

    result = ramdisk_device_address_to_offset(rdev, address, length, &offset);
    if (result != IM_OK) {
        return result;
    }

    ret = im_ramdisk_write(rdev, offset, buffer, length);
    return (ret == IM_OK) ? 0 : -(int)ret;
}

int ramdisk_device_block_erase(uint32_t address, uint32_t length)
{
    struct ramdisk_block *rdev;
    uint32_t offset;
    int result;
    error_code_t ret;

    rdev = ramdisk_devices_info();
    if (rdev == NULL) {
        return -IM_ERR_NO_DEVICE;
    }

    result = ramdisk_device_address_to_offset(rdev, address, length, &offset);
    if (result != IM_OK) {
        return result;
    }

    ret = im_ramdisk_erase(rdev, offset, length);
    return (ret == IM_OK) ? 0 : -(int)ret;
}
