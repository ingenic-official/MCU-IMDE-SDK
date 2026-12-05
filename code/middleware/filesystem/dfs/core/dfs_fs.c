#include <stdio.h>
#include <dfs_fs.h>
#include <dfs_file.h>
#include "im_check.h"
#include "im_log.h"
#include "dfs_private.h"

#define DFS_FS_STATE_EMPTY      0U
#define DFS_FS_STATE_MOUNTING   1U
#define DFS_FS_STATE_MOUNTED    2U

static const struct dfs_filesystem_ops
    *s_filesystem_operation_table[DFS_FILESYSTEM_TYPES_MAX];
static struct dfs_filesystem s_filesystem_table[DFS_FILESYSTEMS_MAX];

void dfs_filesystem_table_init(void)
{
    memset((void *)s_filesystem_operation_table, 0,
           sizeof(s_filesystem_operation_table));
    memset(s_filesystem_table, 0, sizeof(s_filesystem_table));
}

/*
 * this function will register a file system instance to device file system.
 *
 * @param ops the file system instance to be registered.
 *
 * @return IM_OK on success or a negative IM_ERR_* value on failure.
 */
int dfs_register(const struct dfs_filesystem_ops *ops)
{
    int ret = IM_OK;
    const struct dfs_filesystem_ops **empty = NULL;
    const struct dfs_filesystem_ops **iter;

    if ((ops == NULL) || (ops->name == NULL)) {
        im_dfs_set_errno(-IM_ERR_INVALID_PARAM);
        return -IM_ERR_INVALID_PARAM;
    }

    /* lock filesystem */
    dfs_lock();
    /* check if this filesystem was already registered */
    for (iter = &s_filesystem_operation_table[0];
         iter < &s_filesystem_operation_table[DFS_FILESYSTEM_TYPES_MAX];
         iter++) {
        /* find out an empty filesystem type entry */
        if (*iter == NULL) {
            (empty == NULL) ? (empty = iter) : 0;
        } else if (strcmp((*iter)->name, ops->name) == 0) {
            im_dfs_set_errno(-IM_ERR_ALREADY_EXISTS);
            ret = -IM_ERR_ALREADY_EXISTS;
            break;
        }
    }

    /* save the filesystem's operations */
    if (empty == NULL) {
        im_dfs_set_errno(-IM_ERR_NO_SPACE);
        IM_LOGE("there is no space to register file system(%s)", ops->name);
        ret = -IM_ERR_NO_SPACE;
    } else if (ret == IM_OK) {
        *empty = ops;
    }

    dfs_unlock();
    return ret;
}

/*
 * this function will return the file system mounted on specified path.
 *
 * @param path the specified path string.
 *
 * @return the found file system or NULL if no file system mounted on
 * specified path
 */
struct dfs_filesystem *dfs_filesystem_lookup(const char *path)
{
    struct dfs_filesystem *iter;
    struct dfs_filesystem *fs = NULL;
    uint32_t fspath, prefixlen;

    prefixlen = 0;

    IM_INTERNAL_CHECK_RETURN(IM_CHECK_SCOPE_INTERNAL, path != NULL, NULL);

    /* lock filesystem */
    dfs_lock();

    /* lookup it in the filesystem table */
    for (iter = &s_filesystem_table[0];
         iter < &s_filesystem_table[DFS_FILESYSTEMS_MAX]; iter++) {
        if ((iter->mount_state != DFS_FS_STATE_MOUNTED) ||
            (iter->path == NULL) || (iter->ops == NULL)) {
            continue;
        }

        fspath = strlen(iter->path);
        if ((fspath < prefixlen) ||
            (strncmp(iter->path, path, fspath) != 0)) {
            continue;
        }

        /* check next path separator */
        if ((fspath > 1) && (strlen(path) > fspath) && (path[fspath] != '/')) {
            continue;
        }

        fs = iter;
        prefixlen = fspath;
    }

    dfs_unlock();

    return fs;
}

/*
 * this function will return the mounted path for specified device.
 *
 * @param device the device object which is mounted.
 *
 * @return IM_OK, IM_ERR_NOT_FOUND when unmounted, or a parameter/size error.
 */
error_code_t dfs_filesystem_mounted_path_copy(struct device *device,
                                               char *path_out,
                                               size_t path_out_size)
{
    struct dfs_filesystem *iter;
    error_code_t status = IM_ERR_NOT_FOUND;

    if (device == NULL || path_out == NULL || path_out_size == 0U)
        return IM_ERR_INVALID_PARAM;
    path_out[0] = '\0';

    dfs_lock();
    for (iter = &s_filesystem_table[0];
         iter < &s_filesystem_table[DFS_FILESYSTEMS_MAX]; iter++) {
        /* fint the mounted device */
        if ((iter->mount_state != DFS_FS_STATE_MOUNTED) ||
            (iter->ops == NULL)) {
            continue;
        } else if (iter->dev_id == device) {
            size_t length = strlen(iter->path);

            if (length >= path_out_size)
                status = IM_ERR_NO_SPACE;
            else {
                memcpy(path_out, iter->path, length + 1U);
                status = IM_OK;
            }
            break;
        }
    }

    /* release filesystem_table lock */
    dfs_unlock();

    return status;
}

/*
 * this function will fetch the partition table on specified buffer.
 *
 * @param part the returned partition structure.
 * @param buf the buffer contains partition table.
 * @param pindex the index of partition table to fetch.
 *
 * @return IM_OK on successful or negative IM_ERR_* on failed.
 */
int dfs_filesystem_get_partition(struct dfs_partition *part,
                                 uint8_t         *buf,
                                 uint32_t        pindex)
{
#define DPT_ADDRESS     0x1be       /* device partition offset in Boot Sector */
#define DPT_ITEM_SIZE   16          /* partition item size */

    uint8_t *dpt;
    uint8_t type;

    IM_INTERNAL_CHECK_RETURN(IM_CHECK_SCOPE_INTERNAL, part != NULL,
                             -IM_ERR_INVALID_PARAM);
    IM_INTERNAL_CHECK_RETURN(IM_CHECK_SCOPE_INTERNAL, buf != NULL,
                             -IM_ERR_INVALID_PARAM);

    dpt = buf + DPT_ADDRESS + pindex * DPT_ITEM_SIZE;

    /* check if it is a valid partition table */
    if ((*dpt != 0x80) && (*dpt != 0x00)) {
        return -IM_ERR_IO;
    }

    /* get partition type */
    type = *(dpt + 4);
    if (type == 0) {
        return -IM_ERR_IO;
    }

    /* set partition information
     *    size is the number of 512-Byte */
    part->type = type;
    part->offset = *(dpt + 8) | *(dpt + 9) << 8 | *(dpt + 10) << 16 | *(dpt + 11) << 24;
    part->size = *(dpt + 12) | *(dpt + 13) << 8 | *(dpt + 14) << 16 | *(dpt + 15) << 24;

#if defined(CONFIG_DFS_DUMP) && defined(CONFIG_SDK_ENABLE_DEBUG_HELPERS)
    {
        const char *size_unit;
        unsigned int size_integer;
        unsigned int size_fraction;

        if ((part->size >> 11) == 0) {
            size_integer = (unsigned int)(part->size >> 1); /* KB */
            size_fraction = 0U;
            size_unit = "KB";
        } else {
            size_integer = (unsigned int)(part->size >> 11); /* MB */
            if ((size_integer >> 10) == 0) {
                size_fraction = (unsigned int)((part->size >> 1) & 0x3FF);
                size_unit = "MB";
            } else {
                size_fraction = size_integer & 0x3FFU;
                size_integer >>= 10;
                size_unit = "GB";
            }
        }

        IM_LOGI("found part[%lu], begin: %ld, size: %u.%u%s",
                (unsigned long)pindex,
                (long)(part->offset * 512),
                size_integer,
                size_fraction,
                size_unit);
    }
#endif

    return IM_OK;
}

/*
 * this function will mount a file system on a specified path.
 *
 * @param device_name the name of device which includes a file system.
 * @param path the path to mount a file system
 * @param filesystemtype the file system type
 * @param rwflag the read/write etc. flag.
 * @param data the private data(parameter) for this file system.
 *
 * @return 0 on successful or -1 on failed.
 */
int dfs_mount(const char   *device_name,
              const char   *path,
              const char   *filesystemtype,
              unsigned long rwflag,
              const void   *data)
{
    const struct dfs_filesystem_ops **ops;
    const struct dfs_filesystem_ops *fs_ops;
    struct dfs_filesystem *iter;
    struct dfs_filesystem *fs = NULL;
    char *fullpath = NULL;
    device_t dev_id;
    int ret;

    /* open specific device */
    if (device_name == NULL) {
        /* which is a non-device filesystem mount */
        dev_id = NULL;
    } else if ((dev_id = device_find(device_name)) == NULL) {
        /* no this device */
        im_dfs_set_errno(-IM_ERR_NO_DEVICE);
        return -1;
    }

    /* find out the specific filesystem */
    dfs_lock();

    for (ops = &s_filesystem_operation_table[0];
         ops < &s_filesystem_operation_table[DFS_FILESYSTEM_TYPES_MAX]; ops++) {
        if ((*ops != NULL) && (strcmp((*ops)->name, filesystemtype) == 0)) {
            break;
        }
    }

    fs_ops = (ops < &s_filesystem_operation_table[DFS_FILESYSTEM_TYPES_MAX]) ?
             *ops : NULL;
    dfs_unlock();

    if (fs_ops == NULL) {
        /* can't find filesystem */
        im_dfs_set_errno(-IM_ERR_NO_DEVICE);
        return -1;
    }

    /* check if there is mount implementation */
    if (fs_ops->mount == NULL) {
        im_dfs_set_errno(-IM_ERR_UNSUPPORTED);
        return -1;
    }

    /* make full path for special file */
    fullpath = dfs_normalize_path(NULL, path);
    if (fullpath == NULL) /* not an abstract path */ {
        im_dfs_set_errno(-IM_ERR_NOT_DIRECTORY);
        return -1;
    }

    /* Check if the path exists or not, raw APIs call, fixme */
    if ((strcmp(fullpath, "/") != 0) && (strcmp(fullpath, "/dev") != 0)) {
        struct dfs_fd fd;

        if (dfs_file_open(&fd, fullpath, O_RDONLY | O_DIRECTORY) < 0) {
            free(fullpath);
            im_dfs_set_errno(-IM_ERR_NOT_DIRECTORY);

            return -1;
        }
        dfs_file_close(&fd);
    }

    /* check whether the file system mounted or not  in the filesystem table
     * if it is unmounted yet, find out an empty entry */
    dfs_lock();

    for (iter = &s_filesystem_table[0];
         iter < &s_filesystem_table[DFS_FILESYSTEMS_MAX]; iter++) {
        /* check if it is an empty filesystem table entry? if it is, save fs */
        if (iter->mount_state == DFS_FS_STATE_EMPTY) {
            (fs == NULL) ? (fs = iter) : 0;
        /* check if the PATH is mounted */
        } else if ((iter->path != NULL) &&
                   (strcmp(iter->path, fullpath) == 0)) {
            im_dfs_set_errno(-IM_ERR_BUSY);
            goto err1;
        }
    }

    if ((fs == NULL) && (iter == &s_filesystem_table[DFS_FILESYSTEMS_MAX])) {
        im_dfs_set_errno(-IM_ERR_NO_SPACE);
        IM_LOGE("there is no space to mount file system(%s)", filesystemtype);
        goto err1;
    }

    /* register file system */
    fs->path   = fullpath;
    fs->ops    = fs_ops;
    fs->dev_id = dev_id;
    fs->mount_state = DFS_FS_STATE_MOUNTING;
    /* release filesystem_table lock */
    dfs_unlock();

    /* open device, but do not check the status of device */
    if (dev_id != NULL) {
        ret = device_open(fs->dev_id, IM_DEVICE_OFLAG_RDWR);
        if (ret != IM_OK) {
            /* The underlaying device has error, clear the entry. */
            dfs_lock();
            memset(fs, 0, sizeof(struct dfs_filesystem));
            im_dfs_set_errno((ret > 0) ? -ret : ret);

            goto err1;
        }
    }

    /* call mount of this filesystem */
    ret = fs_ops->mount(fs, rwflag, data);
    if (ret < 0) {
        /* close device */
        if (dev_id != NULL) {
            device_close(fs->dev_id);
        }

        /* mount failed */
        dfs_lock();
        /* clear filesystem table entry */
        memset(fs, 0, sizeof(struct dfs_filesystem));
        im_dfs_set_errno(ret);

        goto err1;
    }

    dfs_lock();
    fs->mount_state = DFS_FS_STATE_MOUNTED;
    dfs_unlock();

    return 0;

err1:
    dfs_unlock();
    free(fullpath);

    return -1;
}

/*
 * this function will unmount a file system on specified path.
 *
 * @param specialfile the specified path which mounted a file system.
 *
 * @return 0 on successful or -1 on failed.
 */
int dfs_unmount(const char *specialfile)
{
    char *fullpath;
    struct dfs_filesystem *iter;
    struct dfs_filesystem *fs = NULL;
    int ret;

    fullpath = dfs_normalize_path(NULL, specialfile);
    if (fullpath == NULL) {
        im_dfs_set_errno(-IM_ERR_NOT_DIRECTORY);

        return -1;
    }

    /* lock filesystem */
    dfs_lock();

    for (iter = &s_filesystem_table[0];
         iter < &s_filesystem_table[DFS_FILESYSTEMS_MAX]; iter++) {
        /* check if the PATH is mounted */
        if ((iter->mount_state == DFS_FS_STATE_MOUNTED) &&
            (iter->path != NULL) && (strcmp(iter->path, fullpath) == 0)) {
            fs = iter;
            break;
        }
    }

    if (fs == NULL) {
        im_dfs_set_errno(-IM_ERR_NOT_FOUND);
        goto err1;
    }
    if (fs->ops->unmount == NULL) {
        im_dfs_set_errno(-IM_ERR_UNSUPPORTED);
        goto err1;
    }
    fs->mount_state = DFS_FS_STATE_MOUNTING;
    dfs_unlock();

    ret = fs->ops->unmount(fs);
    if (ret < 0) {
        dfs_lock();
        fs->mount_state = DFS_FS_STATE_MOUNTED;
        im_dfs_set_errno(ret);
        goto err1;
    }

    dfs_lock();

    /* close device, but do not check the status of device */
    if (fs->dev_id != NULL) {
        device_close(fs->dev_id);
    }

    if (fs->path != NULL) {
        free(fs->path);
    }

    /* clear this filesystem table entry */
    memset(fs, 0, sizeof(struct dfs_filesystem));

    dfs_unlock();
    free(fullpath);

    return 0;

err1:
    dfs_unlock();
    free(fullpath);

    return -1;
}

/*
 * make a file system on the special device
 *
 * @param fs_name the file system name
 * @param device_name the special device name
 *
 * @return 0 on successful, otherwise failed.
 */
int dfs_mkfs(const char *fs_name, const char *device_name)
{
    int index;
    device_t dev_id = NULL;

    /* check device name, and it should not be NULL */
    if (device_name != NULL) {
        dev_id = device_find(device_name);
    }

    if (dev_id == NULL) {
        im_dfs_set_errno(-IM_ERR_NO_DEVICE);
        IM_LOGE("device(%s) was not found", device_name);
        return -1;
    }

    /* lock file system */
    dfs_lock();
    /* find the file system operations */
    for (index = 0; index < DFS_FILESYSTEM_TYPES_MAX; index++) {
        if ((s_filesystem_operation_table[index] != NULL) &&
            (strcmp(s_filesystem_operation_table[index]->name, fs_name) == 0)) {
            break;
        }
    }
    dfs_unlock();

    if (index < DFS_FILESYSTEM_TYPES_MAX) {
        /* find file system operation */
        const struct dfs_filesystem_ops *ops = s_filesystem_operation_table[index];
        if (ops->mkfs == NULL) {
            IM_LOGE("file system(%s) mkfs function was not implemented",
                    fs_name);
            im_dfs_set_errno(-IM_ERR_UNSUPPORTED);
            return -1;
        }

        return ops->mkfs(dev_id);
    }

    IM_LOGE("file system(%s) was not found", fs_name);

    return -1;
}

/*
 * this function will return the information about a mounted file system.
 *
 * @param path the path which mounted file system.
 * @param buffer the buffer to save the returned information.
 *
 * @return 0 on successful, others on failed.
 */
int dfs_statfs(const char *path, struct statfs *buffer)
{
    struct dfs_filesystem *fs;
    const char *target_path;
    char *fullpath;
    int ret;

    target_path = (path != NULL) ? path : ".";
    fullpath = dfs_normalize_path(NULL, target_path);
    if (fullpath == NULL) {
        im_dfs_set_errno(-IM_ERR_NOT_FOUND);
        return -1;
    }

    ret = -1;
    fs = dfs_filesystem_lookup(fullpath);
    if (fs != NULL) {
        if (fs->ops->statfs != NULL) {
            ret = fs->ops->statfs(fs, buffer);
        } else {
            im_dfs_set_errno(-IM_ERR_UNSUPPORTED);
        }
    } else {
        im_dfs_set_errno(-IM_ERR_NOT_FOUND);
    }

    free(fullpath);
    return ret;
}

#ifdef _USING_DFS_MNTTABLE
int dfs_mount_table(void)
{
    int index = 0;

    for (;;) {
        if (mount_table[index].path == NULL) {
            break;
        }

        if (dfs_mount(mount_table[index].device_name,
                      mount_table[index].path,
                      mount_table[index].filesystemtype,
                      mount_table[index].rwflag,
                      mount_table[index].data) != 0)
        {
            IM_LOGE("mount fs[%s] on %s failed",
                    mount_table[index].filesystemtype,
                    mount_table[index].path);
            return -IM_ERR_IO;
        }

        index++;
    }
    return 0;
}

#endif
