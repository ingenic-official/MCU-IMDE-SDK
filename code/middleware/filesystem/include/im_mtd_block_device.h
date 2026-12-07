/**
 * @file im_mtd_block_device.h
 * @brief DFS block devices backed by MTD NOR partitions.
 *
 * Registers every partition of one MTD object as a DFS block device whose
 * device name equals the partition name. The DFS framework then mounts the
 * devices selected by the fixed-partition mount table.
 *
 * Registration must run after dfs_device_init() and before the mount step
 * inside file_system_init(); in practice the caller wires this into the
 * board's file-system device init hook.
 */
#ifndef IM_MTD_BLOCK_DEVICE_H
#define IM_MTD_BLOCK_DEVICE_H

#include "im_error.h"
#include "im_mtd.h"

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief Register all partitions of one MTD object as DFS block devices.
 * @param mtd MTD object in the READY state.
 * @return IM_OK on success; IM_ERR_NOT_READY when the object is not READY,
 *         IM_ERR_NO_MEMORY on allocation failure, or another error from
 *         device_register(). On failure only the devices registered by this
 *         call are rolled back.
 * @note Partition names that already have a DFS device are skipped, so
 *       repeated registration is idempotent.
 * @note Device names equal the partition names from the parameter block.
 */
error_code_t im_mtd_block_devices_register(im_mtd_t *mtd);

/**
 * @brief Unregister the block devices created by im_mtd_block_devices_register().
 * @param mtd MTD object previously passed to im_mtd_block_devices_register().
 * @return IM_OK on success, or the first error encountered while
 *         unregistering; missing devices are skipped.
 */
error_code_t im_mtd_block_devices_unregister(im_mtd_t *mtd);

#ifdef __cplusplus
}
#endif

#endif /* IM_MTD_BLOCK_DEVICE_H */
