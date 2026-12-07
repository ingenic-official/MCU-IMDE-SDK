/**
 * @file im_mtd_block.h
 * @brief NOR block-device surface of the MTD layer.
 *
 * Sector addressing follows FAT semantics: positions and counts are in
 * sectors, and one sector equals the NOR erase block, so writes erase-then-
 * program whole sectors and partial-sector requests are rejected. All
 * operations run through the CPU FIFO data path; DMA is not exposed yet.
 */
#ifndef IM_MTD_BLOCK_H
#define IM_MTD_BLOCK_H

#include <stdint.h>

#include "im_error.h"
#include "im_mtd.h"

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief Attach an initialized NOR device and build the partition table.
 * @param mtd Zero-initialized MTD object.
 * @param nor Initialized NOR device whose partition snapshot (read from the
 *        Burner parameter block) becomes the MTD partition table.
 * @return IM_OK on success; IM_ERR_ALREADY_EXISTS when already READY.
 * @note Empty, out-of-chip, erase-misaligned or mutually overlapping
 *       entries are skipped; size == 0xFFFFFFFF is treated as extending
 *       to the chip end (legacy burner format). On success the object is
 *       READY; the partition table is immutable.
 * @note Attach NAND devices with im_mtd_raw_attach().
 */
error_code_t im_mtd_block_attach(im_mtd_t *mtd, im_sfc_nor_t *nor);

/**
 * @brief Read whole sectors from a NOR partition.
 * @param part Partition from an initialized MTD object.
 * @param sector First sector; the range must stay inside the partition.
 * @param buffer Destination buffer holding sector_count * sector_size bytes.
 * @param sector_count Number of sectors to read, nonzero.
 * @param count_out Receives the sectors actually transferred.
 * @return IM_OK on success, or an error per the MTD conventions.
 */
error_code_t im_mtd_block_read(const im_mtd_partition_t *part,
                               uint32_t sector,
                               void *buffer,
                               uint32_t sector_count,
                               uint32_t *count_out);

/**
 * @brief Erase-then-program whole sectors of a NOR partition.
 * @param part Partition from an initialized MTD object.
 * @param sector First sector; the range must stay inside the partition.
 * @param buffer Source buffer holding sector_count * sector_size bytes.
 * @param sector_count Number of sectors to write, nonzero.
 * @param count_out Receives the sectors actually written.
 * @return IM_OK on success, or an error per the MTD conventions.
 * @note Each sector is erased before programming. On a mid-range failure
 *       count_out reports the completed sectors; the caller re-issues the
 *       remainder.
 */
error_code_t im_mtd_block_write(const im_mtd_partition_t *part,
                                uint32_t sector,
                                const void *buffer,
                                uint32_t sector_count,
                                uint32_t *count_out);

/**
 * @brief Erase whole sectors of a NOR partition (trim semantics).
 * @param part Partition from an initialized MTD object.
 * @param sector First sector; the range must stay inside the partition.
 * @param sector_count Number of sectors to erase, nonzero.
 * @return IM_OK on success, or an error per the MTD conventions.
 */
error_code_t im_mtd_block_erase(const im_mtd_partition_t *part,
                                uint32_t sector,
                                uint32_t sector_count);

/**
 * @brief Flush buffered data of a NOR partition.
 * @param part Partition from an initialized MTD object.
 * @return IM_OK; NOR has no write-back cache, the call exists for DFS
 *         CTRL_SYNC symmetry.
 */
error_code_t im_mtd_block_sync(const im_mtd_partition_t *part);

/**
 * @brief Get the block geometry of a NOR partition.
 * @param part Partition from an initialized MTD object.
 * @param geometry_out Receives bytes_per_sector == sector_size, the sector
 *        count and block_size == sector_size.
 * @return IM_OK on success, or an error per the MTD conventions.
 */
error_code_t im_mtd_block_get_geometry(const im_mtd_partition_t *part,
                                        im_mtd_geometry_t *geometry_out);

#ifdef __cplusplus
}
#endif

#endif /* IM_MTD_BLOCK_H */
