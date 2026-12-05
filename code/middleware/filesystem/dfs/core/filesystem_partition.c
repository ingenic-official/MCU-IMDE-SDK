#include "filesystem_partition.h"

#include "im_config.h"

#include <string.h>

static const filesystem_auto_mount_partition_t s_parts_elm[] = {
    /* Partition0 */
#ifdef CONFIG_DFS_ELMFAT_MOUNT_PARTITION0
    {
        CONFIG_DFS_ELMFAT_MOUNT_PARTITION0_NAME,
    },
#endif

    /* Partition1 */
#ifdef CONFIG_DFS_ELMFAT_MOUNT_PARTITION1
    {
        CONFIG_DFS_ELMFAT_MOUNT_PARTITION1_NAME,
    },
#endif

    /* Partition2 */
#ifdef CONFIG_DFS_ELMFAT_MOUNT_PARTITION2
    {
        CONFIG_DFS_ELMFAT_MOUNT_PARTITION2_NAME,
    },
#endif

    /* Partition3 */
#ifdef CONFIG_DFS_ELMFAT_MOUNT_PARTITION3
    {
        CONFIG_DFS_ELMFAT_MOUNT_PARTITION3_NAME,
    },
#endif

    /* Partition4 */
#ifdef CONFIG_DFS_ELMFAT_MOUNT_PARTITION4
    {
        CONFIG_DFS_ELMFAT_MOUNT_PARTITION4_NAME,
    },
#endif

    /* Partition5 */
#ifdef CONFIG_DFS_ELMFAT_MOUNT_PARTITION5
    {
        CONFIG_DFS_ELMFAT_MOUNT_PARTITION5_NAME,
    },
#endif

    /* Partition6 */
#ifdef CONFIG_DFS_ELMFAT_MOUNT_PARTITION6
    {
        CONFIG_DFS_ELMFAT_MOUNT_PARTITION6_NAME,
    },
#endif

    /* Partition7 */
#ifdef CONFIG_DFS_ELMFAT_MOUNT_PARTITION7
    {
        CONFIG_DFS_ELMFAT_MOUNT_PARTITION7_NAME,
    },
#endif
    { NULL },
};

static const filesystem_auto_mount_partition_t s_parts_yaffs[] = {
    /* Partition0 */
#ifdef CONFIG_DFS_YAFFS_MOUNT_PARTITION0
    {
        CONFIG_DFS_YAFFS_MOUNT_PARTITION0_NAME,
    },
#endif

    /* Partition1 */
#ifdef CONFIG_DFS_YAFFS_MOUNT_PARTITION1
    {
        CONFIG_DFS_YAFFS_MOUNT_PARTITION1_NAME,
    },
#endif

    /* Partition2 */
#ifdef CONFIG_DFS_YAFFS_MOUNT_PARTITION2
    {
        CONFIG_DFS_YAFFS_MOUNT_PARTITION2_NAME,
    },
#endif

    /* Partition3 */
#ifdef CONFIG_DFS_YAFFS_MOUNT_PARTITION3
    {
        CONFIG_DFS_YAFFS_MOUNT_PARTITION3_NAME,
    },
#endif

    /* Partition4 */
#ifdef CONFIG_DFS_YAFFS_MOUNT_PARTITION4
    {
        CONFIG_DFS_YAFFS_MOUNT_PARTITION4_NAME,
    },
#endif

    /* Partition5 */
#ifdef CONFIG_DFS_YAFFS_MOUNT_PARTITION5
    {
        CONFIG_DFS_YAFFS_MOUNT_PARTITION5_NAME,
    },
#endif

    /* Partition6 */
#ifdef CONFIG_DFS_YAFFS_MOUNT_PARTITION6
    {
        CONFIG_DFS_YAFFS_MOUNT_PARTITION6_NAME,
    },
#endif

    /* Partition7 */
#ifdef CONFIG_DFS_YAFFS_MOUNT_PARTITION7
    {
        CONFIG_DFS_YAFFS_MOUNT_PARTITION7_NAME,
    },
#endif
    { NULL },
};

error_code_t filesystem_partition_get(
    const char *fs_type,
    const filesystem_auto_mount_partition_t **parts,
    size_t *part_count)
{
    if (parts != NULL) {
        *parts = NULL;
    }
    if (part_count != NULL) {
        *part_count = 0U;
    }

    if ((fs_type == NULL) || (parts == NULL) || (part_count == NULL)) {
        return IM_ERR_INVALID_PARAM;
    }

    if (strcmp(fs_type, "elm") == 0) {
        *parts = s_parts_elm;
        *part_count = sizeof(s_parts_elm) / sizeof(s_parts_elm[0]);
        return IM_OK;
    }

    if (strcmp(fs_type, "yaffs") == 0) {
        *parts = s_parts_yaffs;
        *part_count = sizeof(s_parts_yaffs) / sizeof(s_parts_yaffs[0]);
        return IM_OK;
    }

    return IM_ERR_NOT_FOUND;
}
