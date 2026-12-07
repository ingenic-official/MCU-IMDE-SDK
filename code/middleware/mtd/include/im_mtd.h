/**
 * @file im_mtd.h
 * @brief MTD layer: unified flash object, partitions and shared geometry.
 *
 * One MTD object wraps one flash device and owns its partition view:
 * the block surface (im_mtd_block.h) serves NOR to FAT-style file systems;
 * the raw surface (im_mtd_raw.h) serves NAND to flash-native file systems.
 * The caller initializes im_sfc_nor_t / im_sfc_nand_t first and attaches it
 * with im_mtd_block_attach() (NOR) or im_mtd_raw_attach() (NAND); MTD does not
 * depend on the DFS framework.
 */
#ifndef IM_MTD_H
#define IM_MTD_H

#include <stdint.h>

#include "im_error.h"
#include "os/mutex.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct im_sfc_nor im_sfc_nor_t;
typedef struct im_sfc_nand im_sfc_nand_t;

/** @brief Maximum partitions per MTD object; matches the NOR burner
 *         parameter block capacity. */
#define IM_MTD_PARTITION_MAX (10U)

/** @brief Flash technology managed by one MTD object. */
typedef enum {
    IM_MTD_TYPE_NOR = 0U,
    IM_MTD_TYPE_NAND = 1U,
} im_mtd_type_t;

/** @brief MTD object lifecycle. */
typedef enum {
    IM_MTD_STATE_UNINITIALIZED = 0U,
    IM_MTD_STATE_READY = 1U,
} im_mtd_state_t;

typedef struct im_mtd im_mtd_t;

/**
 * @brief Normalize one burner partition entry and append it to the table.
 * @param mtd MTD object whose partition table is being built; the caller
 *        must hold the object lock.
 * @param chip_bytes Total chip capacity in bytes.
 * @param erase_size Erase block size in bytes; offset and size must both be
 *        aligned to it.
 * @param name Partition name, NUL terminated.
 * @param offset Partition offset in bytes.
 * @param size Partition size in bytes; 0xFFFFFFFF extends to the chip end.
 * @return IM_OK, IM_ERR_INVALID_PARAM for invalid arguments, or
 *         IM_ERR_ALREADY_EXISTS when the table is already attached.
 * @note Rejected entries (empty, out-of-chip, misaligned, overlapping) are
 *       skipped; a full table makes the call a no-op. The attach paths
 *       im_mtd_block_attach() and im_mtd_raw_attach() drive this function;
 *       application code should not call it directly.
 */
error_code_t im_mtd_partition_add(im_mtd_t *mtd,
                                  uint32_t chip_bytes,
                                  uint32_t erase_size,
                                  const char *name,
                                  uint32_t offset,
                                  uint32_t size);

/** @brief Block geometry of one MTD partition. */
typedef struct {
    uint32_t bytes_per_sector; /**< Sector size in bytes. */
    uint64_t sector_count;     /**< Number of sectors in the partition. */
    uint32_t block_size;       /**< Erase/trim granularity in bytes. */
} im_mtd_geometry_t;

/** @brief One MTD partition; immutable after the block or raw init. */
typedef struct im_mtd_partition {
    im_mtd_t *mtd;         /**< Owning MTD object. */
    char name[32];         /**< Partition name from the parameter block. */
    uint32_t offset;       /**< Flash byte offset of the partition. */
    uint32_t size;         /**< Partition size in bytes. */
    uint32_t sector_size;  /**< Sector size in bytes; NOR/NAND: erase block size. */
    uint32_t sector_count; /**< Partition size in sectors; NAND: erase blocks. */
} im_mtd_partition_t;

/**
 * @brief MTD object; one zero-initialized instance per flash device.
 * @warning Allocate one object per flash device and do not modify its fields
 *          directly; use the public accessors for runtime state.
 */
struct im_mtd {
    /* User-visible snapshots. Read-only after the block or raw init. */
    im_mtd_type_t type;          /**< Attached flash technology. */
    union {
        im_sfc_nor_t *nor;       /**< Attached NOR device. */
        im_sfc_nand_t *nand;     /**< Attached NAND device. */
    } device;
    im_mtd_partition_t partition[IM_MTD_PARTITION_MAX]; /**< Partition table. */
    uint32_t partition_count;    /**< Number of valid partitions. */

    /* Internal serialization. */
    struct mutex lock;           /**< Serializes object lifecycle changes. */

    /* Internal state exposed through im_mtd_get_state(). */
    volatile im_mtd_state_t state; /**< MTD object lifecycle state. */
};

/*
 * Conventions:
 * - The attached device must stay initialized and outlive the MTD object;
 *   im_mtd_detach() only detaches and must not run concurrently with data
 *   operations.
 * - The partition table is built once by im_mtd_block_attach() or
 *   im_mtd_raw_attach() and immutable afterwards; data operations rely on the
 *   attached NOR/NAND middleware for serialization.
 * - The erase-then-program pair inside im_mtd_block_write() is not atomic
 *   across writers; a single file-system volume has one writer.
 * - Raw-surface operations address pages and blocks partition-relative;
 *   partial page programs are the caller's responsibility and bad-block
 *   marks are written back through raw writes.
 * - Error mapping: IM_ERR_INVALID_PARAM for bad arguments,
 *   IM_ERR_ALREADY_EXISTS for double init, IM_ERR_NOT_READY for operations
 *   on an uninitialized object, IM_ERR_NOT_FOUND for unknown partition
 *   index or name; data operations forward NOR/NAND error codes.
 */

/**
 * @brief Detach the flash device and mark the object uninitialized.
 * @param mtd Initialized MTD object.
 * @return IM_OK on success, or an error per the conventions above.
 * @note The attached device is left running; only the MTD object is reset.
 */
error_code_t im_mtd_detach(im_mtd_t *mtd);

/**
 * @brief Read the current MTD object runtime state.
 * @param mtd MTD object.
 * @return Current runtime state; a NULL object returns IM_MTD_STATE_UNINITIALIZED.
 */
im_mtd_state_t im_mtd_get_state(const im_mtd_t *mtd);

/**
 * @brief Get the number of valid partitions.
 * @param mtd MTD object in the READY state.
 * @param count_out Receives the partition count.
 * @return IM_OK on success, or an error per the conventions above.
 */
error_code_t im_mtd_partition_count(im_mtd_t *mtd, uint32_t *count_out);

/**
 * @brief Get a partition by table index.
 * @param mtd MTD object in the READY state.
 * @param index Partition index, below im_mtd_partition_count().
 * @param part_out Receives the immutable partition pointer.
 * @return IM_OK on success; IM_ERR_NOT_FOUND for an invalid index.
 */
error_code_t im_mtd_partition_get(im_mtd_t *mtd,
                                  uint32_t index,
                                  const im_mtd_partition_t **part_out);

/**
 * @brief Find a partition by name.
 * @param mtd MTD object in the READY state.
 * @param name Null-terminated partition name.
 * @param part_out Receives the immutable partition pointer.
 * @return IM_OK on success; IM_ERR_NOT_FOUND when no partition matches.
 */
error_code_t im_mtd_partition_find(im_mtd_t *mtd,
                                   const char *name,
                                   const im_mtd_partition_t **part_out);

#ifdef __cplusplus
}
#endif

#endif /* IM_MTD_H */
