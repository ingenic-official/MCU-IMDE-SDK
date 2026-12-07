/**
 * @file dfs_yaffs.h
 * @brief DFS backend for YAFFS2 on SPI NAND.
 */
#ifndef IM_DFS_YAFFS_H
#define IM_DFS_YAFFS_H

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief Register the YAFFS2 backend with the DFS core.
 * @return 0 on success, otherwise a negative IM_ERR_* value.
 * @note Called by dfs_init() when CONFIG_DFS_YAFFS is enabled.
 */
int dfs_yaffs_init(void);

#ifdef __cplusplus
}
#endif

#endif /* IM_DFS_YAFFS_H */
