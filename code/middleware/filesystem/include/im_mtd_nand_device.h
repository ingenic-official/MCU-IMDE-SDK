/**
 * @file im_mtd_nand_device.h
 * @brief DFS MTD-class device exposing one SPI NAND partition.
 *
 * YAFFS mounts on a named device: the mount callback receives the DFS
 * device and needs the MTD NAND object plus one partition. This wrapper
 * carries that data. It does not implement block read/write; raw page
 * access happens through the MTD raw surface from the file system
 * backend.
 */
#ifndef IM_MTD_NAND_DEVICE_H
#define IM_MTD_NAND_DEVICE_H

#include <stdint.h>

#include "im_error.h"
#include "im_mtd.h"

#include <dfs_device.h>

#ifdef __cplusplus
extern "C" {
#endif

/** @brief DFS device wrapper; the embedded device must stay the first member. */
typedef struct {
    struct device parent;  /**< DFS device object. */
    im_mtd_t *mtd;         /**< Attached MTD object with an NAND raw surface. */
    uint32_t partition_index; /**< Index into the MTD partition table. */
} im_mtd_nand_device_t;

/**
 * @brief Register one NAND partition as a DFS MTD-class device.
 * @param name DFS device name, e.g. "data".
 * @param mtd Initialized MTD object with an attached NAND device,
 *        outliving the device.
 * @param partition_index Index of the NAND partition inside the MTD
 *        partition table.
 * @return IM_OK on success; IM_ERR_INVALID_PARAM, IM_ERR_NOT_READY,
 *         IM_ERR_INVALID_STATE, IM_ERR_NO_MEMORY or IM_ERR_ALREADY_EXISTS
 *         on failure.
 * @note The registered device is a mount-only container for flash-native
 *       file systems: DFS read()/write() on it return IM_ERR_UNSUPPORTED
 *       and all data transfers go through the MTD raw surface.
 */
error_code_t im_mtd_nand_device_register(const char *name,
                                        im_mtd_t *mtd,
                                        uint32_t partition_index);

/**
 * @brief Register every partition of one MTD object as a DFS MTD device.
 * @param mtd MTD object in the READY state, outliving the devices.
 * @return IM_OK on success; IM_ERR_NOT_READY when the object is not READY;
 *         otherwise the error of the partition registration that failed, in
 *         which case the devices registered by this call are rolled back.
 * @note Device names equal the partition names from the parameter block;
 *       existing devices are left untouched.
 */
error_code_t im_mtd_nand_devices_register(im_mtd_t *mtd);

/**
 * @brief Unregister a NAND MTD device and release its memory.
 * @param name DFS device name used at registration.
 * @return IM_OK on success; IM_ERR_INVALID_PARAM or IM_ERR_NOT_FOUND
 *         on failure.
 */
error_code_t im_mtd_nand_device_unregister(const char *name);

#ifdef __cplusplus
}
#endif

#endif /* IM_MTD_NAND_DEVICE_H */
