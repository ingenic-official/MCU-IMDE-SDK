#ifndef IM_FILESYSTEM_INIT_H
#define IM_FILESYSTEM_INIT_H

#include "im_config.h"
#include "im_error.h"


#ifndef CONFIG_RAM_DEVICE_NAME
#define CONFIG_RAM_DEVICE_NAME          "ram0"
#endif

#ifndef CONFIG_RAM_DEVICE_DIR
#define CONFIG_RAM_DEVICE_DIR           "/sys"
#endif

#ifndef CONFIG_RAM_DEVICE_SIZE
#define CONFIG_RAM_DEVICE_SIZE          (128*1024)
#endif

#ifndef CONFIG_DATA_RES_DEVICE_DIR
#define CONFIG_DATA_RES_DEVICE_DIR      "/data"
#endif

#ifdef CONFIG_DFS
error_code_t file_system_init(void);

/**
 * @brief Create the directory used as a device mount point.
 * @param path Absolute mount-point path, e.g. "/data".
 * @return IM_OK when the mount point exists or was created, or an IM_ERR_*
 *         value on failure.
 */
error_code_t im_dfs_mount_point_create(const char *path);

/**
 * @brief Remove a device mount-point directory after unmounting.
 * @param path Absolute mount-point path previously created by im_dfs_mount_point_create().
 * @return IM_OK on success, or another IM_ERR_* value on failure.
 */
error_code_t im_dfs_mount_point_remove(const char *path);
#endif

#endif /* IM_FILESYSTEM_INIT_H */
