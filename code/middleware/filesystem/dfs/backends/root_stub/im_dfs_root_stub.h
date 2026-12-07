#ifndef IM_DFS_ROOT_STUB_H
#define IM_DFS_ROOT_STUB_H

#include <stdbool.h>
#include <common/im_error.h>

int im_dfs_root_stub_init(void);
error_code_t im_dfs_root_stub_mount_point_create(const char *path);
error_code_t im_dfs_root_stub_mount_point_remove(const char *path);
bool im_dfs_root_stub_is_mounted(void);

#endif /* IM_DFS_ROOT_STUB_H */
