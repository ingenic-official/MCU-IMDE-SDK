#ifndef IM_FILESYSTEM_PARTITION_H
#define IM_FILESYSTEM_PARTITION_H

#include <stddef.h>

#include "im_error.h"

typedef struct {
    const char *part_name;
} filesystem_auto_mount_partition_t;

/**
 * @brief Get fixed auto-mount partitions for a DFS backend type.
 *
 * @param fs_type DFS backend type string, such as "elm" or "yaffs".
 * @param parts Output partition table pointer. The returned table is static
 *              and must not be modified or freed by the caller.
 * @param part_count Output number of entries in @p parts.
 *
 * @return IM_OK on success.
 * @return IM_ERR_INVALID_PARAM if any input/output parameter is NULL.
 * @return IM_ERR_NOT_FOUND if @p fs_type is not a supported backend type.
 *
 * @note This API only resolves the configured fixed partition table. It does
 *       not check whether the corresponding devices have been registered.
 */
error_code_t filesystem_partition_get(
    const char *fs_type,
    const filesystem_auto_mount_partition_t **parts,
    size_t *part_count);

#endif /* IM_FILESYSTEM_PARTITION_H */
