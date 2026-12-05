#ifndef IM_DFS_FS_H
#define IM_DFS_FS_H

#include <dfs.h>

#ifdef __cplusplus
extern "C" {
#endif

enum format_filesystem_type {
    FORMAT_FILESYSTEM_TYPE_NO_FORMAT = 0,
    FORMAT_FILESYSTEM_TYPE_FAT,   /* any FAT */
    FORMAT_FILESYSTEM_TYPE_GENERIC, /* any non-FAT backend */
};

/* Pre-declaration */
struct dfs_filesystem;
struct dfs_fd;

/* File system operations */
struct dfs_filesystem_ops {
    char *name;
    uint32_t flags;      /* flags for file system operations */

    /* operations for file */
    const struct dfs_file_ops *fops;

    /* mount and unmount file system */
    int (*mount)    (struct dfs_filesystem *fs, unsigned long rwflag, const void *data);
    int (*unmount)  (struct dfs_filesystem *fs);

    /* make a file system */
    int (*mkfs)     (device_t devid);
    int (*statfs)   (struct dfs_filesystem *fs, struct statfs *buf);

    int (*unlink)   (struct dfs_filesystem *fs, const char *pathname);
    int (*stat)     (struct dfs_filesystem *fs, const char *filename, struct stat *buf);
    int (*rename)   (struct dfs_filesystem *fs, const char *oldpath, const char *newpath);
};

/* Mounted file system */
struct dfs_filesystem {
    device_t dev_id;     /* Attached device */

    char *path;             /* File system mount point */
    const struct dfs_filesystem_ops *ops; /* Operations for file system type */
    uint8_t mount_state;    /* Internal mount state */

    void *data;             /* Specific file system data */
};

/* file system partition table */
struct dfs_partition {
    uint8_t type;        /* file system type */
    off_t  offset;       /* partition start offset */
    size_t size;         /* partition size */
    mutex_t lock;
};

/* mount table */
struct dfs_mount_tbl {
    const char   *device_name;
    const char   *path;
    const char   *filesystemtype;
    unsigned long rwflag;
    const void   *data;
};

int dfs_register(const struct dfs_filesystem_ops *ops);
struct dfs_filesystem *dfs_filesystem_lookup(const char *path);
error_code_t dfs_filesystem_mounted_path_copy(struct device *device,
                                              char *path_out,
                                              size_t path_out_size);

int dfs_filesystem_get_partition(struct dfs_partition *part,
                                 uint8_t         *buf,
                                 uint32_t        pindex);

int dfs_mount(const char *device_name,
              const char *path,
              const char *filesystemtype,
              unsigned long rwflag,
              const void *data);

/**
 * @brief Mount a filesystem and verify that its root directory is usable.
 * @param dir_name Mount point.
 * @param device_name Registered DFS device name.
 * @param fs_type Filesystem backend name, such as "elm" or "yaffs".
 * @param rwflag Backend mount flags.
 * @param data Backend-private mount data.
 * @param format Formatting policy used when the filesystem is not found.
 * @return 0 on success, otherwise a negative error code.
 * @note With FORMAT_FILESYSTEM_TYPE_NO_FORMAT this is a checked bare mount:
 *       it never formats the device.
 */
int mount_fs(const char *dir_name,
             const char *device_name,
             const char *fs_type,
             unsigned long rwflag,
             const void *data,
             enum format_filesystem_type format);

int dfs_unmount(const char *specialfile);

int dfs_mkfs(const char *fs_name, const char *device_name);
int dfs_statfs(const char *path, struct statfs *buffer);

#ifdef __cplusplus
}
#endif

#endif /* IM_DFS_FS_H */
