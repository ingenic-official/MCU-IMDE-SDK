/*
 * Copyright (C) 2019, Ingenic Semiconductor
 *
 * Author : YangHuanHuan huanhuan.yang@ingenic.com
 *
 */


#ifndef IM_RAMDISK_PARTITION_H
#define IM_RAMDISK_PARTITION_H

#ifdef __cplusplus
extern "C" {
#endif

#include "im_config.h"

#define RAMDISK_ROOT_PARTITION_NAME     "ramdisk_root0"

#ifdef CONFIG_DFS_ELMFAT
#include <ramdisk_device_driver.h>
#include "ramdisk_device.h"
/**
 * @brief Register the default DFS block partition for a RAM disk.
 *
 * @param rdev RAM disk descriptor returned by ramdisk_devices_info().
 *
 * @return 0 on success, otherwise a negative IM_ERR_* value.
 *
 * @note Call during RAM disk device initialization after @p rdev has been
 *       created. The function allocates partition metadata and is not intended
 *       for interrupt context.
 */
int ramdisk_device_partitions_init(struct ramdisk_block *rdev);

/**
 * @brief Unregister the default DFS block partition for a RAM disk.
 *
 * @param rdev RAM disk descriptor used during partition registration.
 *
 * @return 0 on success, otherwise a negative IM_ERR_* value.
 *
 * @note Call during RAM disk device deinitialization after users have stopped
 *       accessing the mounted partition. The function is not intended for
 *       interrupt context.
 */
int ramdisk_device_partitions_deinit(struct ramdisk_block *rdev);

#endif


#ifdef __cplusplus
}
#endif

#endif /* IM_RAMDISK_PARTITION_H */
