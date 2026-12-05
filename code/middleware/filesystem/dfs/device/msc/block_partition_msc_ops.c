#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <dfs_device.h>
#include <dfs_fs.h>
#include <filesystem_init.h>
#include <im_storage_partition_map.h>
#include <im_storage_block_device.h>
#include <im_dfs_msc.h>
#include <im_log.h>
#include <im_msc.h>

#define IM_DFS_MSC_PARTITIONS  IM_STORAGE_PARTITION_MAP_CAPACITY

struct im_dfs_msc_device {
    struct device device;
    im_storage_block_device_t *block;
    im_msc_device_t *msc_device;
    char name[24];
    uint32_t controller;
    bool mount_point_owned;
    struct im_dfs_msc_device *next;
};

static struct im_dfs_msc_device *im_dfs_msc_devices;
static struct im_dfs_msc_device *im_dfs_msc_retired;
static DEFINE_MUTEX(im_dfs_msc_registry_lock);
static im_msc_consumer_guard_registration_t *im_dfs_msc_guard_registration;
static bool im_dfs_msc_event_registered;
static error_code_t im_dfs_msc_mount_auto(
    const im_dfs_msc_mount_cfg_t *cfg);

static error_code_t im_dfs_msc_mount_path_normalize(const char *path,
                                                    char *normalized_out,
                                                    size_t normalized_size)
{
    size_t length;

    if (path == NULL || normalized_out == NULL || normalized_size == 0U)
        return IM_ERR_INVALID_PARAM;
    length = strlen(path);
    if (length == 0U || length >= normalized_size)
        return IM_ERR_INVALID_PARAM;

    memcpy(normalized_out, path, length + 1U);
    while (length > 1U && normalized_out[length - 1U] == '/') {
        normalized_out[length - 1U] = '\0';
        length--;
    }

    return IM_OK;
}

struct im_dfs_msc_guard_hold {
    uint32_t controller;
};

static error_code_t im_dfs_msc_guard_acquire(void *context,
                                             uint32_t controller,
                                             void **hold_out)
{
    struct im_dfs_msc_guard_hold *hold;
    struct im_dfs_msc_device *adapter;

    (void)context;
    if (hold_out == NULL)
        return IM_ERR_INVALID_PARAM;
    *hold_out = NULL;
    hold = malloc(sizeof(*hold));
    if (hold == NULL)
        return IM_ERR_NO_MEMORY;
    hold->controller = controller;

    os_mutex_lock(&im_dfs_msc_registry_lock);
    adapter = im_dfs_msc_devices;
    while (adapter != NULL) {
        char mount_path[DFS_PATH_MAX];
        uint32_t refs = 0U;
        error_code_t mount_status;

        if (adapter->controller != controller) {
            adapter = adapter->next;
            continue;
        }
        mount_status = dfs_filesystem_mounted_path_copy(
            &adapter->device, mount_path, sizeof(mount_path));
        (void)device_ref_count_get(&adapter->device, &refs);
        if (mount_status == IM_OK || refs != 0U) {
            printf("msc dfs guard: ctrl=%lu device=%s mount=%s refs=%lu\n",
                   (unsigned long)controller, adapter->name,
                   mount_status == IM_OK ? mount_path : "<none>",
                   (unsigned long)refs);
            os_mutex_unlock(&im_dfs_msc_registry_lock);
            free(hold);
            return IM_ERR_BUSY;
        }
        if (mount_status != IM_ERR_NOT_FOUND) {
            os_mutex_unlock(&im_dfs_msc_registry_lock);
            free(hold);
            return mount_status;
        }
        adapter = adapter->next;
    }
    adapter = im_dfs_msc_retired;
    while (adapter != NULL) {
        char mount_path[DFS_PATH_MAX];
        uint32_t refs = 0U;
        error_code_t mount_status;

        if (adapter->controller != controller) {
            adapter = adapter->next;
            continue;
        }
        mount_status = dfs_filesystem_mounted_path_copy(
            &adapter->device, mount_path, sizeof(mount_path));
        (void)device_ref_count_get(&adapter->device, &refs);
        if (mount_status == IM_OK || refs != 0U) {
            printf("msc dfs guard: ctrl=%lu retired=%s mount=%s refs=%lu\n",
                   (unsigned long)controller, adapter->name,
                   mount_status == IM_OK ? mount_path : "<none>",
                   (unsigned long)refs);
            os_mutex_unlock(&im_dfs_msc_registry_lock);
            free(hold);
            return IM_ERR_BUSY;
        }
        if (mount_status != IM_ERR_NOT_FOUND) {
            os_mutex_unlock(&im_dfs_msc_registry_lock);
            free(hold);
            return mount_status;
        }
        adapter = adapter->next;
    }
    os_mutex_unlock(&im_dfs_msc_registry_lock);
    *hold_out = hold;
    return IM_OK;
}

static void im_dfs_msc_guard_release(void *context, void *hold)
{
    (void)context;
    free(hold);
}

static const im_msc_consumer_guard_ops_t im_dfs_msc_guard_ops = {
    .name = "dfs",
    .acquire = im_dfs_msc_guard_acquire,
    .release = im_dfs_msc_guard_release,
};

static bool im_dfs_msc_reap_retired_locked(void)
{
    struct im_dfs_msc_device **link = &im_dfs_msc_retired;
    bool remaining = false;

    while (*link != NULL) {
        struct im_dfs_msc_device *adapter = *link;
        char mounted_path[DFS_PATH_MAX];
        uint32_t refs = 0U;
        error_code_t mount_status = dfs_filesystem_mounted_path_copy(
            &adapter->device, mounted_path, sizeof(mounted_path));

        if (mount_status == IM_OK) {
            if (dfs_unmount(mounted_path) != 0) {
                remaining = true;
                link = &adapter->next;
                continue;
            }
            if (adapter->mount_point_owned) {
                (void)im_dfs_mount_point_remove(mounted_path);
                adapter->mount_point_owned = false;
            }
        } else if (mount_status == IM_ERR_NOT_FOUND &&
                   adapter->mount_point_owned) {
            char mount_path[DFS_PATH_MAX];

            (void)snprintf(mount_path, sizeof(mount_path), "/%s",
                           adapter->name);
            (void)im_dfs_mount_point_remove(mount_path);
            adapter->mount_point_owned = false;
        }
        (void)device_ref_count_get(&adapter->device, &refs);
        if (refs != 0U) {
            remaining = true;
            link = &adapter->next;
            continue;
        }
        *link = adapter->next;
        free(adapter);
    }
    return remaining;
}

int im_dfs_msc_devices_reap_retired(void)
{
    bool remaining;

    os_mutex_lock(&im_dfs_msc_registry_lock);
    remaining = im_dfs_msc_reap_retired_locked();
    os_mutex_unlock(&im_dfs_msc_registry_lock);
    return remaining ? -IM_ERR_BUSY : 0;
}

static void im_dfs_msc_device_event(im_msc_device_t *inst,
                                    im_msc_event_t event,
                                    im_msc_blk_t *blk, void *context)
{
    uint32_t controller;
    (void)blk;
    (void)context;
    if (im_msc_device_ctrl_id_get(inst, &controller) != IM_OK)
        return;
    if (event == IM_MSC_EVENT_AVAILABLE) {
        uint32_t partition;
        error_code_t access_status;
        int register_status;
        bool mounted = false;

        register_status = im_dfs_msc_devices_register((int)controller);
        if (register_status != 0 && register_status != -IM_ERR_ALREADY_REGISTERED) {
            printf("msc dfs: ctrl=%lu publication failed (%d)\n",
                   (unsigned long)controller, register_status);
            return;
        }
        access_status = im_msc_device_consumer_access_check(inst);
        if (access_status == IM_ERR_BUSY)
            return;
        if (access_status != IM_OK) {
            printf("msc dfs: ctrl=%lu mount admission failed (%d)\n",
                   (unsigned long)controller, (int)access_status);
            return;
        }
        for (partition = 0U; partition < IM_DFS_MSC_PARTITIONS; ++partition) {
            char name[24];
            char mount_path[DFS_PATH_MAX];
            im_storage_block_device_t *block;
            im_dfs_msc_mount_cfg_t cfg = {
                .device_name = name,
                .mount_path = mount_path,
                .fs_type = "elm",
                .flags = 0U,
                .data = NULL,
            };
            error_code_t mount_status;

            (void)snprintf(name, sizeof(name), "mscblk%lup%lu",
                           (unsigned long)controller,
                           (unsigned long)partition);
            if (im_storage_block_device_find(name, &block) != IM_OK)
                break;
            (void)snprintf(mount_path, sizeof(mount_path), "/%s", name);
            mount_status = im_dfs_msc_mount_auto(&cfg);
            if (mount_status != IM_OK) {
                printf("msc dfs: %s auto-mount failed (%d)\n",
                       name, (int)mount_status);
            } else {
                mounted = true;
            }
        }
        if (mounted)
            im_log_notify_backend_ready();
    } else if (event == IM_MSC_EVENT_REMOVING)
        (void)im_dfs_msc_devices_unregister((int)controller);
}

error_code_t im_dfs_msc_adapter_init(void)
{
    error_code_t status;

    if (im_dfs_msc_event_registered)
        return IM_OK;
    if (im_dfs_msc_guard_registration == NULL) {
        status = im_msc_consumer_guard_register(
            &im_dfs_msc_guard_ops, NULL,
            &im_dfs_msc_guard_registration);
        if (status != IM_OK)
            return status;
    }
    status = im_msc_event_register(im_dfs_msc_device_event, NULL);
    if (status != IM_OK) {
        error_code_t unregister_status = im_msc_consumer_guard_unregister(
            im_dfs_msc_guard_registration);

        if (unregister_status == IM_OK)
            im_dfs_msc_guard_registration = NULL;
        return status;
    }
    im_dfs_msc_event_registered = true;
    return IM_OK;
}

static int im_dfs_msc_init(device_t device)
{
    (void)device;
    return 0;
}

static int im_dfs_msc_open(device_t device, uint16_t flags)
{
    struct im_dfs_msc_device *adapter =
        (struct im_dfs_msc_device *)device;

    (void)flags;
    if (adapter == NULL || adapter->msc_device == NULL)
        return IM_ERR_NO_DEVICE;
    return (int)im_msc_device_consumer_access_check(adapter->msc_device);
}

static int im_dfs_msc_close(device_t device)
{
    (void)device;
    return 0;
}

static error_code_t im_dfs_msc_read(device_t device, uint64_t sector,
                                 void *buffer, uint32_t count,
                                 uint32_t *read_count_out)
{
    struct im_dfs_msc_device *adapter = (struct im_dfs_msc_device *)device;
    uint32_t block_size;
    uint32_t transferred = 0U;
    error_code_t status;

    if (adapter == NULL || adapter->block == NULL)
        return IM_ERR_NO_DEVICE;
    block_size = adapter->block->geometry.logical_block_size;
    if (block_size == 0U || (read_count_out == NULL) ||
        ((buffer == NULL) && (count != 0U)) ||
        (sector > UINT64_MAX / block_size) ||
        (count > UINT32_MAX / block_size))
        return IM_ERR_INVALID_PARAM;
    status = im_storage_block_read(adapter->block, sector * block_size, buffer,
                            count * block_size, &transferred);
    *read_count_out = transferred / block_size;
    return status;
}

static error_code_t im_dfs_msc_write(device_t device, uint64_t sector,
                                  const void *buffer, uint32_t count,
                                  uint32_t *write_count_out)
{
    struct im_dfs_msc_device *adapter = (struct im_dfs_msc_device *)device;
    uint32_t block_size;
    uint32_t transferred = 0U;
    error_code_t status;

    if (adapter == NULL || adapter->block == NULL)
        return IM_ERR_NO_DEVICE;
    block_size = adapter->block->geometry.logical_block_size;
    if (block_size == 0U || (write_count_out == NULL) ||
        ((buffer == NULL) && (count != 0U)) ||
        (sector > UINT64_MAX / block_size) ||
        (count > UINT32_MAX / block_size))
        return IM_ERR_INVALID_PARAM;
    status = im_storage_block_write(adapter->block, sector * block_size, buffer,
                             count * block_size, &transferred);
    *write_count_out = transferred / block_size;
    return status;
}

static int im_dfs_msc_control(device_t device, uint8_t command, void *args)
{
    struct im_dfs_msc_device *adapter = (struct im_dfs_msc_device *)device;

    if (adapter == NULL || adapter->block == NULL)
        return IM_ERR_NO_DEVICE;
    if (command == IM_DEVICE_CTRL_BLK_GETGEOME) {
        struct device_blk_geometry *geometry = args;

        if (geometry == NULL)
            return IM_ERR_INVALID_PARAM;
        geometry->bytes_per_sector =
            adapter->block->geometry.logical_block_size;
        geometry->sector_count = adapter->block->geometry.block_count;
        geometry->block_size = adapter->block->geometry.logical_block_size;
    }
    return 0;
}

static int im_dfs_msc_register_one(uint32_t controller,
                                   im_storage_block_device_t *block,
                                   struct im_dfs_msc_device **adapter_out)
{
    struct im_dfs_msc_device *adapter;
    int status;

    if (block == NULL || adapter_out == NULL)
        return -IM_ERR_INVALID_PARAM;
    adapter = calloc(1U, sizeof(*adapter));
    if (adapter == NULL)
        return -IM_ERR_NO_MEMORY;
    adapter->block = block;
    adapter->msc_device = im_msc_device_get(controller);
    if (adapter->msc_device == NULL) {
        free(adapter);
        return -IM_ERR_NO_DEVICE;
    }
    adapter->controller = controller;
    (void)snprintf(adapter->name, sizeof(adapter->name), "%s", block->name);
    adapter->device.name = adapter->name;
    adapter->device.type = Device_Class_Block;
    adapter->device.init = im_dfs_msc_init;
    adapter->device.open = im_dfs_msc_open;
    adapter->device.close = im_dfs_msc_close;
    adapter->device.read = im_dfs_msc_read;
    adapter->device.write = im_dfs_msc_write;
    adapter->device.control = im_dfs_msc_control;
    adapter->device.flag = IM_DEVICE_FLAG_RDWR | IM_DEVICE_FLAG_STANDALONE;
    status = device_register(&adapter->device);
    if (status != 0) {
        free(adapter);
        return status;
    }
    *adapter_out = adapter;
    return 0;
}

static bool im_dfs_msc_controller_registered(uint32_t controller)
{
    struct im_dfs_msc_device *adapter;

    for (adapter = im_dfs_msc_devices; adapter != NULL;
         adapter = adapter->next) {
        if (adapter->controller == controller)
            return true;
    }
    return false;
}

static void im_dfs_msc_append(struct im_dfs_msc_device *adapter)
{
    struct im_dfs_msc_device **tail = &im_dfs_msc_devices;

    while (*tail != NULL)
        tail = &(*tail)->next;
    *tail = adapter;
}

static void im_dfs_msc_free_chain(struct im_dfs_msc_device *adapter)
{
    while (adapter != NULL) {
        struct im_dfs_msc_device *next = adapter->next;

        adapter->next = NULL;
        free(adapter);
        adapter = next;
    }
}

int im_dfs_msc_devices_register(int controller)
{
    char name[16];
    uint32_t count = 0U;
    uint32_t partition;
    struct im_dfs_msc_device *pending = NULL;
    struct im_dfs_msc_device **tail = &pending;

    if (controller < 0 || im_msc_device_get((uint32_t)controller) == NULL)
        return -IM_ERR_INVALID_PARAM;
    os_mutex_lock(&im_dfs_msc_registry_lock);
    (void)im_dfs_msc_reap_retired_locked();
    if (im_dfs_msc_controller_registered((uint32_t)controller)) {
        os_mutex_unlock(&im_dfs_msc_registry_lock);
        return -IM_ERR_ALREADY_REGISTERED;
    }
    for (partition = 0U; partition < IM_DFS_MSC_PARTITIONS; ++partition) {
        im_storage_block_device_t *block;
        struct im_dfs_msc_device *adapter;

        snprintf(name, sizeof(name), "mscblk%dp%lu", controller,
                 (unsigned long)partition);
        if (im_storage_block_device_find(name, &block) != IM_OK)
            break;
        if (im_dfs_msc_register_one((uint32_t)controller, block,
                                    &adapter) != 0)
            continue;
        *tail = adapter;
        tail = &adapter->next;
        ++count;
    }
    if (count == 0U) {
        im_dfs_msc_free_chain(pending);
        os_mutex_unlock(&im_dfs_msc_registry_lock);
        return -IM_ERR_NO_DEVICE;
    }
    while (pending != NULL) {
        struct im_dfs_msc_device *next = pending->next;
        pending->next = NULL;
        im_dfs_msc_append(pending);
        pending = next;
    }
    os_mutex_unlock(&im_dfs_msc_registry_lock);
    return 0;
}

int im_dfs_msc_devices_unregister(int controller)
{
    struct im_dfs_msc_device **link;
    bool found = false;

    if (controller < 0)
        return -IM_ERR_INVALID_PARAM;
    os_mutex_lock(&im_dfs_msc_registry_lock);
    link = &im_dfs_msc_devices;
    while (*link != NULL) {
        struct im_dfs_msc_device *adapter = *link;

        if (adapter->controller != (uint32_t)controller) {
            link = &adapter->next;
            continue;
        }
        char mounted_path[DFS_PATH_MAX];
        uint32_t refs = 0U;
        error_code_t mount_status = dfs_filesystem_mounted_path_copy(
            &adapter->device, mounted_path, sizeof(mounted_path));
        int unmount_status = 0;
        *link = adapter->next;
        if (mount_status == IM_OK) {
            unmount_status = dfs_unmount(mounted_path);
            if (unmount_status == 0 && adapter->mount_point_owned) {
                (void)im_dfs_mount_point_remove(mounted_path);
                adapter->mount_point_owned = false;
            }
        } else if (mount_status == IM_ERR_NOT_FOUND &&
                   adapter->mount_point_owned) {
            (void)snprintf(mounted_path, sizeof(mounted_path), "/%s",
                           adapter->name);
            (void)im_dfs_mount_point_remove(mounted_path);
            adapter->mount_point_owned = false;
        }
        (void)device_unregister(&adapter->device);
        adapter->block = NULL;
        (void)device_ref_count_get(&adapter->device, &refs);
        if (unmount_status != 0 || refs != 0U) {
            adapter->next = im_dfs_msc_retired;
            im_dfs_msc_retired = adapter;
        } else {
            free(adapter);
        }
        found = true;
    }
    os_mutex_unlock(&im_dfs_msc_registry_lock);
    return found ? 0 : -IM_ERR_NOT_FOUND;
}

static error_code_t im_dfs_msc_mount_common(
    const im_dfs_msc_mount_cfg_t *cfg, bool check_admission,
    enum format_filesystem_type format)
{
    struct im_dfs_msc_device *adapter;
    im_msc_device_t *msc_device = NULL;
    error_code_t mount_point_status;
    int status;
    int fs_errno;

    if (cfg == NULL || cfg->device_name == NULL ||
        cfg->mount_path == NULL || cfg->fs_type == NULL)
        return IM_ERR_INVALID_PARAM;
    os_mutex_lock(&im_dfs_msc_registry_lock);
    for (adapter = im_dfs_msc_devices; adapter != NULL;
         adapter = adapter->next) {
        if (strcmp(adapter->name, cfg->device_name) == 0) {
            msc_device = adapter->msc_device;
            break;
        }
    }
    os_mutex_unlock(&im_dfs_msc_registry_lock);
    if (msc_device == NULL) {
        return IM_ERR_NO_DEVICE;
    }
    if (check_admission) {
        error_code_t access_status =
            im_msc_device_consumer_access_check(msc_device);

        if (access_status != IM_OK)
            return access_status;
    }
    mount_point_status = im_dfs_mount_point_create(cfg->mount_path);
    if (mount_point_status != IM_OK &&
        mount_point_status != IM_ERR_ALREADY_EXISTS)
        return mount_point_status;
    status = mount_fs(cfg->mount_path, cfg->device_name, cfg->fs_type,
                      cfg->flags, cfg->data, format);
    if (status >= 0) {
        os_mutex_lock(&im_dfs_msc_registry_lock);
        for (adapter = im_dfs_msc_devices; adapter != NULL;
             adapter = adapter->next) {
            if (strcmp(adapter->name, cfg->device_name) == 0) {
                adapter->mount_point_owned =
                    mount_point_status == IM_OK;
                break;
            }
        }
        os_mutex_unlock(&im_dfs_msc_registry_lock);
        return IM_OK;
    }
    if (mount_point_status == IM_OK)
        (void)im_dfs_mount_point_remove(cfg->mount_path);
    fs_errno = im_dfs_get_errno();
    return fs_errno < 0 ? (error_code_t)-fs_errno : IM_ERR_UNKNOWN;
}

static error_code_t im_dfs_msc_mount_auto(
    const im_dfs_msc_mount_cfg_t *cfg)
{
    return im_dfs_msc_mount_common(cfg, false, FORMAT_FILESYSTEM_TYPE_FAT);
}

error_code_t im_dfs_msc_mount(const im_dfs_msc_mount_cfg_t *cfg)
{
    return im_dfs_msc_mount_common(cfg, true,
                                   FORMAT_FILESYSTEM_TYPE_NO_FORMAT);
}

error_code_t im_dfs_msc_unmount(const char *mount_path)
{
    int status;
    int fs_errno;
    struct im_dfs_msc_device *target = NULL;
    bool mount_point_owned = false;
    char normalized_path[DFS_PATH_MAX];
    error_code_t normalize_status;

    normalize_status = im_dfs_msc_mount_path_normalize(
        mount_path, normalized_path, sizeof(normalized_path));
    if (normalize_status != IM_OK)
        return normalize_status;
    os_mutex_lock(&im_dfs_msc_registry_lock);
    for (target = im_dfs_msc_devices; target != NULL; target = target->next) {
        char mounted_path[DFS_PATH_MAX];

        if (dfs_filesystem_mounted_path_copy(&target->device, mounted_path,
                                             sizeof(mounted_path)) == IM_OK &&
            strcmp(mounted_path, normalized_path) == 0) {
            mount_point_owned = target->mount_point_owned;
            break;
        }
    }
    if (target == NULL) {
        os_mutex_unlock(&im_dfs_msc_registry_lock);
        return IM_ERR_NOT_FOUND;
    }
    status = dfs_unmount(normalized_path);
    if (status >= 0 && mount_point_owned) {
        error_code_t remove_status =
            im_dfs_mount_point_remove(normalized_path);

        target->mount_point_owned = false;
        os_mutex_unlock(&im_dfs_msc_registry_lock);
        return remove_status;
    }
    os_mutex_unlock(&im_dfs_msc_registry_lock);
    if (status >= 0)
        return IM_OK;
    fs_errno = im_dfs_get_errno();
    return fs_errno < 0 ? (error_code_t)-fs_errno : IM_ERR_UNKNOWN;
}
