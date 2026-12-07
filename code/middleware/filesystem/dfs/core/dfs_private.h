#ifndef IM_DFS_PRIVATE_H
#define IM_DFS_PRIVATE_H

#include <dfs.h>

#define NO_WORKING_DIR  "system does not support working directory\n"

extern const struct dfs_mount_tbl mount_table[];

void dfs_filesystem_table_init(void);

#ifdef DFS_USING_WORKDIR
const char *dfs_working_directory_get(void);
void dfs_working_directory_reset(void);
void dfs_working_directory_set(const char *path, size_t path_len);
#endif

#endif /* IM_DFS_PRIVATE_H */
