#include <stdio.h>
#include <string.h>

#include "im_config.h"
#include "im_error.h"
#include "micropython_app.h"
#include "modimvf.h"
#include "app_board.h"
#include "board_camera.h"
#include "im_dfs_msc.h"
#include <dfs_device.h>
#include <dfs_fs.h>

#define MICROPYTHON_SD_DEVICE_NAME "mscblk1p0"
#define MICROPYTHON_SD_MOUNT_PATH  "/mmcblk0p0"
#define MICROPYTHON_SD_FS_TYPE     "elm"

static int micropython_platform_camera_prepare(im_vf_graph_cfg_t *cfg)
{
    if (BOARD_CAMERA_COUNT > IM_VF_CFG_MAX_CAMERAS ||
        BOARD_CAMERA_COUNT > IM_VF_CFG_MAX_STREAMS) {
        return IM_VF_ERR_INVALID_ARG;
    }
    cfg->stream_count = BOARD_CAMERA_COUNT;
    for (unsigned int i = 0; i < cfg->stream_count; i++) {
        int ret;

        /* Keep board wiring and sensor registration in the shared board layer. */
        ret = app_board_camera_register(i);
        if (ret != IM_OK) {
            return IM_VF_ERR_DRIVER;
        }
        cfg->streams[i].stream_id = i;
        cfg->streams[i].camera.camera_id = i;
        cfg->streams[i].camera.enable = true;
    }
    return IM_VF_OK;
}

static int micropython_platform_storage_init(void)
{
    const im_dfs_msc_mount_cfg_t cfg = {
        .device_name = MICROPYTHON_SD_DEVICE_NAME,
        .mount_path = MICROPYTHON_SD_MOUNT_PATH,
        .fs_type = MICROPYTHON_SD_FS_TYPE,
    };
    char mounted_path[DFS_PATH_MAX];
    device_t device;
    int ret;

    /* Storage is registered and started by app_board_init(). */
    device = device_find(cfg.device_name);
    if (device == NULL) {
        return IM_ERR_NO_DEVICE;
    }
    ret = dfs_filesystem_mounted_path_copy(device, mounted_path, sizeof(mounted_path));
    if (ret == IM_OK) {
        if (strcmp(mounted_path, cfg.mount_path) == 0) {
            return IM_OK;
        }
        if (mounted_path[0] != '/' || strcmp(mounted_path + 1, cfg.device_name) != 0) {
            return IM_ERR_BUSY;
        }
        /* Keep the script path when the adapter auto-mounted this device. */
        ret = im_dfs_msc_unmount(mounted_path);
        if (ret != IM_OK) {
            return ret;
        }
    } else if (ret != IM_ERR_NOT_FOUND) {
        return ret;
    }
    return im_dfs_msc_mount(&cfg);
}

int micropython_platform_init(void)
{
    int ret = micropython_imvf_set_prepare(micropython_platform_camera_prepare);
    if (ret != IM_VF_OK) {
        return ret;
    }
    int storage_ret = micropython_platform_storage_init();
    if (storage_ret != IM_OK) {
        /* Storage is optional for GPIO, I2C and camera-only applications. */
        printf("micropython: SD storage unavailable, ret=%d\n", storage_ret);
    }
    return IM_OK;
}
