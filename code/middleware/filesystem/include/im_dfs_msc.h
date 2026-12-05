#ifndef IM_DFS_MSC_ADAPTER_H
#define IM_DFS_MSC_ADAPTER_H

#include <common/im_error.h>

typedef struct {
    const char *device_name;
    const char *mount_path;
    const char *fs_type;
    unsigned long flags;
    const void *data;
} im_dfs_msc_mount_cfg_t;

/** Thread-context lifecycle hooks; the adapter borrows SDK block devices. */
int im_dfs_msc_devices_register(int controller);
/** Unmount and unregister all DFS devices for a removing controller. */
int im_dfs_msc_devices_unregister(int controller);
/** Reclaim retired MSC DFS adapters after their deferred references drain. */
int im_dfs_msc_devices_reap_retired(void);
/** Subscribe once to MSC device lifecycle events, replaying available media. */
error_code_t im_dfs_msc_adapter_init(void);
error_code_t im_dfs_msc_mount(const im_dfs_msc_mount_cfg_t *cfg);
error_code_t im_dfs_msc_unmount(const char *mount_path);

#endif
