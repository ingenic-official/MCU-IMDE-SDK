#include "im_config.h"
#include "../im_usb_example.h"

#if defined(CONFIG_BOARD_G32S107_FULL) && \
    defined(CONFIG_BOARD_G32S107_FULL_MSC1_EMMC)
#include <dfs_file.h>
#include <filesystem_init.h>
#include <im_dfs_msc.h>
#include <im_msc.h>
#include <im_storage_partition_map.h>
#include "board_msc.h"
#include "board_pins.h"

static DEFINE_MUTEX(s_mode_lock);
static bool s_ready;
static bool s_usb_mode;
static bool s_need_rescan;

static error_code_t emmc_files_closed(void)
{
    struct dfs_fdtable *table;
    char prefix[24];
    error_code_t ret = IM_OK;

    snprintf(prefix, sizeof(prefix), "mscblk%up", BOARD_MSC_CONTROLLER);
    dfs_lock();
    table = dfs_fdtable_get();
    for (uint32_t i = 0; i < table->maxfd; ++i) {
        struct dfs_fd *fd = table->fds[i];

        if (fd && fd->ref_count > 0 && fd->fs && fd->fs->dev_id &&
            strncmp(fd->fs->dev_id->name, prefix, strlen(prefix)) == 0) {
            ret = IM_ERR_BUSY;
            break;
        }
    }
    dfs_unlock();
    return ret;
}

static error_code_t emmc_partitions(bool mount)
{
    unsigned int mounted = 0;
    error_code_t result = IM_OK;

    for (uint32_t i = 0; i < IM_STORAGE_PARTITION_MAP_CAPACITY; ++i) {
        char name[24];
        char path[DFS_PATH_MAX];
        device_t device;
        error_code_t ret;

        snprintf(name, sizeof(name), "mscblk%up%u", BOARD_MSC_CONTROLLER, (unsigned int)i);
        device = device_find(name);
        if (device == NULL) {
            continue;
        }
        ret = dfs_filesystem_mounted_path_copy(device, path, sizeof(path));
        if (mount && ret == IM_ERR_NOT_FOUND) {
            im_dfs_msc_mount_cfg_t cfg = {
                .device_name = name,
                .mount_path = path,
                .fs_type = "elm",
            };

            snprintf(path, sizeof(path), "/%s", name);
            ret = im_dfs_msc_mount(&cfg);
        } else if (!mount && ret == IM_OK) {
            ret = im_dfs_msc_unmount(path);
        } else if (!mount && ret == IM_ERR_NOT_FOUND) {
            continue;
        }
        if (ret != IM_OK) {
            result = ret;
        } else if (mount) {
            ++mounted;
            IM_LOGI("eMMC DFS: %s", path);
        }
    }
    if (result != IM_OK) {
        return result;
    }
    return mount && mounted == 0 ? IM_ERR_NOT_FOUND : IM_OK;
}

static error_code_t emmc_set_mode(bool usb)
{
    error_code_t ret;

    if (usb) {
        if (s_usb_mode) {
            return IM_OK;
        }
        ret = emmc_files_closed();
        if (ret != IM_OK) {
            return ret;
        }
        ret = emmc_partitions(false);
        if (ret == IM_OK) {
            ret = im_usb_example_gadget_mass_storage_emmc_run();
        }
        if (ret != IM_OK) {
            error_code_t mount_ret = emmc_partitions(true);
            if (mount_ret != IM_OK) {
                IM_LOGW("eMMC DFS restore failed ret=%d", mount_ret);
            }
            return ret;
        }
        s_usb_mode = true;
        return IM_OK;
    }

    if (s_usb_mode) {
        ret = im_usb_example_gadget_mass_storage_emmc_stop();
        if (ret != IM_OK) {
            return ret;
        }
        s_usb_mode = false;
        s_need_rescan = true;
    }
    if (s_need_rescan) {
        im_msc_card_info_t info;

        /* Re-read the partition table after Windows may have changed it. */
        ret = im_msc_card_info_get(im_msc_device_get(BOARD_MSC_CONTROLLER), &info);
        if (ret == IM_OK) {
            ret = im_msc_device_stop(BOARD_MSC_CONTROLLER);
        } else if (ret == IM_ERR_NOT_READY) {
            ret = IM_OK;
        }
        if (ret == IM_OK) {
            ret = im_msc_device_start(BOARD_MSC_CONTROLLER);
        }
        if (ret != IM_OK) {
            return ret;
        }
        s_need_rescan = false;
    }
    return emmc_partitions(true);
}

/* Optional shell hook; callers must stop local file access before switching. */
error_code_t im_usb_example_emmc_mode(bool usb)
{
    error_code_t ret;

    os_mutex_lock(&s_mode_lock);
    ret = s_ready ? emmc_set_mode(usb) : IM_ERR_NOT_READY;
    os_mutex_unlock(&s_mode_lock);
    return ret;
}

error_code_t im_usb_example_gadget_mass_storage_emmc_dfs_run(void)
{
    im_msc_card_info_t info;
    error_code_t ret;

    os_mutex_lock(&s_mode_lock);
    if (s_ready) {
        ret = IM_ERR_BUSY;
        goto out;
    }
    ret = file_system_init();
    if (ret != IM_OK) {
        goto out;
    }
    ret = board_msc_register_devices();
    if (ret != IM_OK) {
        goto out;
    }
    ret = im_msc_card_info_get(im_msc_device_get(BOARD_MSC_CONTROLLER), &info);
    if (ret == IM_ERR_NOT_READY) {
        ret = im_msc_device_start(BOARD_MSC_CONTROLLER);
    }
    if (ret != IM_OK) {
        goto out;
    }
    s_ready = true;
    ret = emmc_partitions(true);
    if (ret != IM_OK) {
        IM_LOGW("eMMC DFS mount failed ret=%d; export to USB", ret);
    }
    ret = emmc_set_mode(true);
    if (ret != IM_OK) {
        IM_LOGW("eMMC USB mode failed ret=%d; retry 'emmc_mode usb' or try 'emmc_mode dfs'", ret);
    }
out:
    os_mutex_unlock(&s_mode_lock);
    return ret;
}
#else
error_code_t im_usb_example_gadget_mass_storage_emmc_dfs_run(void)
{
    return IM_ERR_UNSUPPORTED;
}
#endif
