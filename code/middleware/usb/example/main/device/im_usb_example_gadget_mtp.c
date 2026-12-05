#include <stdio.h>
#include <stdbool.h>
#include <string.h>
#include <errno.h>
#include <fcntl.h>
#include <time.h>
#include <sys/stat.h>

#include <dfs_posix.h>
#include <dfs_device.h>
#include <dfs_fs.h>
#include <filesystem_init.h>
#include <systick.h>
#include <usb/gadget_mtp.h>

#include "../im_usb_example.h"

#define MTP_TEST_STORAGE_ID 0x00010001U
#define MTP_STORAGE_FILESYSTEM_GENERIC_HIERARCHICAL 0x0002
#ifndef MTP_FS_ROOT
#if defined(CONFIG_DFS_YAFFS_MOUNT_PARTITION0)
#define MTP_FS_ROOT "/" CONFIG_DFS_YAFFS_MOUNT_PARTITION0_NAME
#define MTP_FS_DEVICE CONFIG_DFS_YAFFS_MOUNT_PARTITION0_NAME
#else
#define MTP_FS_ROOT "/"
#define MTP_FS_DEVICE "rootfs"
#endif
#endif

static const struct gadget_id s_usb_id = {
    .vendor_id     = 0x0525,
    .product_id    = 0xa4a1,
};

struct mtp_fs_context {
    const char *root;
};

static struct mtp_fs_context s_mtp_fs = {
    .root = MTP_FS_ROOT,
};

static int s_mtp_fs_mounted = -1;

static int mtp_fs_is_mounted(void)
{
    struct statfs fs;
    DIR *dir;
    if (s_mtp_fs_mounted < 0)
        s_mtp_fs_mounted = 0;
    if (s_mtp_fs_mounted)
        return 1;
    if (statfs(s_mtp_fs.root, &fs) != 0)
        return 0;
    dir = opendir(s_mtp_fs.root);
    if (!dir)
        return 0;
    closedir(dir);
    s_mtp_fs_mounted = 1;
    return s_mtp_fs_mounted;
}

static int mtp_fs_try_mount(void)
{
    error_code_t status;
    int ret;

    if (mtp_fs_is_mounted())
        return 0;
    status = im_dfs_mount_point_create(s_mtp_fs.root);
    if (status != IM_OK) {
        printf("vendor init: create mount point %s failed ret=%d\n",
               s_mtp_fs.root, (int)status);
        return -1;
    }
    ret = dfs_mount(MTP_FS_DEVICE, s_mtp_fs.root, "yaffs", 0, 0);
    if (ret) {
        printf("vendor init: mount data on %s failed, errno=%d\n", s_mtp_fs.root,
               im_dfs_get_errno());
        return -1;
    }
    s_mtp_fs_mounted = 1;
    return 0;
}

static bool mtp_fs_errno_is_no_space(int err)
{
    return err == -ENOSPC || err == -IM_ERR_NO_SPACE;
}

static int mtp_fs_error_from_errno(int err)
{
    return mtp_fs_errno_is_no_space(err) ? -ENOSPC : -EIO;
}

static bool mtp_fs_space_get(bool free_space, u64 *space_out)
{
    struct statfs fs;

    if (space_out == NULL)
        return false;
    if (statfs(s_mtp_fs.root, &fs) != 0)
        return false;
    *space_out = (u64)(free_space ? fs.f_bfree : fs.f_blocks) *
                 (u64)fs.f_bsize;
    return true;
}

#define MTP_OBJECT_MAX 256
#define MTP_PATH_MAX 256
#define MTP_OBJECT_RESCAN_INTERVAL_MS 1000
#define MTP_OBJECT_SCAN_MAX_DEPTH 32
struct mtp_vendor_object {
    u32 handle;
    u32 parent;
    u8 used;
    u8 dir;
    u8 depth;
    u32 scan_generation;
    char path[MTP_PATH_MAX];
};

static struct mtp_vendor_object s_mtp_objects[MTP_OBJECT_MAX];
static u32 s_mtp_object_count;
static u32 s_mtp_scan_generation;
static int s_mtp_object_table_full;
static u64 s_mtp_object_last_scan_ms;
static int s_mtp_object_scan_complete;
static int s_mtp_upload_fd = -1;
static u32 s_mtp_upload_handle = MTP_OBJECT_INVALID_HANDLE;
static int s_mtp_download_fd = -1;
static u32 s_mtp_download_handle = MTP_OBJECT_INVALID_HANDLE;
static u64 s_mtp_download_offset;

static void mtp_object_rescan(void);

static void mtp_object_time_string(char *out, size_t max, time_t value)
{
    struct tm *tm;

    if (value <= (time_t)0)
        value = (time_t)946684800;

    tm = gmtime(&value);
    if (!tm || strftime(out, max, "%Y%m%dT%H%M%S", tm) != 15)
        strncpy(out, "19700101T000000", max - 1);
    out[max - 1] = 0;
}

static int mtp_object_upload_close(int sync)
{
    int ret = 0;

    if (s_mtp_upload_fd < 0)
        return 0;
    if (sync && fsync(s_mtp_upload_fd) < 0)
        ret = mtp_fs_error_from_errno(im_dfs_get_errno());
    close(s_mtp_upload_fd);
    s_mtp_upload_fd = -1;
    s_mtp_upload_handle = MTP_OBJECT_INVALID_HANDLE;
    return ret;
}

static void mtp_object_download_close(void)
{
    if (s_mtp_download_fd >= 0)
        close(s_mtp_download_fd);
    s_mtp_download_fd = -1;
    s_mtp_download_handle = MTP_OBJECT_INVALID_HANDLE;
    s_mtp_download_offset = 0;
}

static struct mtp_vendor_object *mtp_object_find(u32 handle)
{
    u32 i;
    for (i = 0; i < MTP_OBJECT_MAX; i++)
        if (s_mtp_objects[i].used && s_mtp_objects[i].handle == handle)
            return &s_mtp_objects[i];
    return NULL;
}

static struct mtp_vendor_object *mtp_object_add(const char *path, u32 parent,
                                                int dir, u32 depth)
{
    u32 i;
    struct stat st;
    for (i = 0; i < MTP_OBJECT_MAX; i++) {
        if (!s_mtp_objects[i].used) {
            s_mtp_objects[i].used = 1;
            s_mtp_objects[i].handle = ++s_mtp_object_count;
            s_mtp_objects[i].parent = parent;
            s_mtp_objects[i].dir = dir;
            s_mtp_objects[i].depth = (u8)depth;
            s_mtp_objects[i].scan_generation = s_mtp_scan_generation;
            strncpy(s_mtp_objects[i].path, path, sizeof(s_mtp_objects[i].path) - 1);
            s_mtp_objects[i].path[sizeof(s_mtp_objects[i].path) - 1] = 0;
            return &s_mtp_objects[i];
        }
    }
    for (i = 0; i < MTP_OBJECT_MAX; i++) {
        if (s_mtp_objects[i].used && s_mtp_objects[i].scan_generation != s_mtp_scan_generation &&
            stat(s_mtp_objects[i].path, &st) < 0) {
            memset(&s_mtp_objects[i], 0, sizeof(s_mtp_objects[i]));
            s_mtp_objects[i].used = 1;
            s_mtp_objects[i].handle = ++s_mtp_object_count;
            s_mtp_objects[i].parent = parent;
            s_mtp_objects[i].dir = dir;
            s_mtp_objects[i].depth = (u8)depth;
            s_mtp_objects[i].scan_generation = s_mtp_scan_generation;
            strncpy(s_mtp_objects[i].path, path, sizeof(s_mtp_objects[i].path) - 1);
            s_mtp_objects[i].path[sizeof(s_mtp_objects[i].path) - 1] = 0;
            return &s_mtp_objects[i];
        }
    }
    s_mtp_object_table_full = 1;
    return NULL;
}

static struct mtp_vendor_object *mtp_object_find_path(const char *path)
{
    u32 i;
    for (i = 0; i < MTP_OBJECT_MAX; i++)
        if (s_mtp_objects[i].used && !strcmp(s_mtp_objects[i].path, path))
            return &s_mtp_objects[i];
    return NULL;
}

static int mtp_object_table_has_free_slot(void)
{
    u32 i;
    for (i = 0; i < MTP_OBJECT_MAX; i++)
        if (!s_mtp_objects[i].used)
            return 1;
    return 0;
}

static char mtp_ascii_tolower(char c)
{
    return c >= 'A' && c <= 'Z' ? (char)(c + ('a' - 'A')) : c;
}

static int mtp_extension_is(const char *name, const char *extension)
{
    const char *dot = strrchr(name, '.');
    size_t i;

    if (!dot || dot == name || !extension[0])
        return 0;
    for (i = 0; dot[i] && extension[i]; i++)
        if (mtp_ascii_tolower(dot[i]) != mtp_ascii_tolower(extension[i]))
            return 0;
    return dot[i] == 0 && extension[i] == 0;
}

static u32 mtp_object_format_from_name(const char *name)
{
    if (mtp_extension_is(name, ".txt") || mtp_extension_is(name, ".log") ||
        mtp_extension_is(name, ".csv") || mtp_extension_is(name, ".ini"))
        return MTP_FORMAT_TEXT;
    if (mtp_extension_is(name, ".htm") || mtp_extension_is(name, ".html"))
        return MTP_FORMAT_HTML;
    if (mtp_extension_is(name, ".xml"))
        return MTP_FORMAT_XML;
    if (mtp_extension_is(name, ".mp3"))
        return MTP_FORMAT_MP3;
    if (mtp_extension_is(name, ".wav"))
        return MTP_FORMAT_WAV;
    if (mtp_extension_is(name, ".aac"))
        return MTP_FORMAT_AAC;
    if (mtp_extension_is(name, ".flac"))
        return MTP_FORMAT_FLAC;
    if (mtp_extension_is(name, ".mp2"))
        return MTP_FORMAT_MP2;
    if (mtp_extension_is(name, ".wma"))
        return MTP_FORMAT_ASF;
    if (mtp_extension_is(name, ".wmv"))
        return MTP_FORMAT_WMV;
    if (mtp_extension_is(name, ".avi"))
        return MTP_FORMAT_AVI;
    if (mtp_extension_is(name, ".mpg") || mtp_extension_is(name, ".mpeg"))
        return MTP_FORMAT_MPEG;
    if (mtp_extension_is(name, ".mp4"))
        return MTP_FORMAT_MPEG4;
    if (mtp_extension_is(name, ".3gp"))
        return MTP_FORMAT_3GP;
    if (mtp_extension_is(name, ".mov"))
        return MTP_FORMAT_QT;
    if (mtp_extension_is(name, ".jpg") || mtp_extension_is(name, ".jpeg"))
        return MTP_FORMAT_JPEG;
    if (mtp_extension_is(name, ".png"))
        return MTP_FORMAT_PNG;
    if (mtp_extension_is(name, ".gif"))
        return MTP_FORMAT_GIF;
    if (mtp_extension_is(name, ".bmp"))
        return MTP_FORMAT_BMP;
    if (mtp_extension_is(name, ".tif") || mtp_extension_is(name, ".tiff"))
        return MTP_FORMAT_TIFF;
    if (mtp_extension_is(name, ".jp2"))
        return MTP_FORMAT_JP2;
    return MTP_FORMAT_UNDEFINED;
}

static int mtp_object_format_matches(const struct mtp_vendor_object *obj, u32 format)
{
    const char *name;

    if (!format)
        return 1;
    if (obj->dir)
        return format == MTP_FORMAT_ASSOCIATION;
    name = strrchr(obj->path, '/');
    return format == mtp_object_format_from_name(name ? name + 1 : obj->path);
}

struct mtp_scan_context {
    u16 queue[MTP_OBJECT_MAX];
    u32 head;
    u32 tail;
};

static void mtp_object_scan_enqueue(struct mtp_scan_context *scan,
                                    struct mtp_vendor_object *obj)
{
    u32 index;

    if (!obj || !obj->dir)
        return;
    if (obj->depth > MTP_OBJECT_SCAN_MAX_DEPTH) {
        s_mtp_object_scan_complete = 0;
        return;
    }
    if (scan->tail >= MTP_OBJECT_MAX) {
        s_mtp_object_scan_complete = 0;
        return;
    }
    index = (u32)(obj - s_mtp_objects);
    scan->queue[scan->tail++] = (u16)index;
}

static void mtp_object_scan_dir(struct mtp_scan_context *scan, const char *path,
                                u32 parent, u32 depth)
{
    DIR *dir;
    struct dirent *entry;
    struct stat st;
    char child[MTP_PATH_MAX];
    struct mtp_vendor_object *obj;
    u32 child_depth = depth + 1U;

    if (depth > MTP_OBJECT_SCAN_MAX_DEPTH) {
        s_mtp_object_scan_complete = 0;
        return;
    }
    dir = opendir(path);
    if (!dir) {
        s_mtp_object_scan_complete = 0;
        return;
    }
    while ((entry = readdir(dir)) != NULL) {
        if (!entry->d_name[0] || entry->d_name[0] == '.')
            continue;
        if (!strcmp(path, "/")) {
            if (snprintf(child, sizeof(child), "/%s", entry->d_name) >=
                (int)sizeof(child)) {
                s_mtp_object_scan_complete = 0;
                continue;
            }
        } else if (snprintf(child, sizeof(child), "%s/%s", path,
                            entry->d_name) >= (int)sizeof(child)) {
            s_mtp_object_scan_complete = 0;
            continue;
        }
        if (stat(child, &st) < 0) {
            s_mtp_object_scan_complete = 0;
            continue;
        }
        obj = mtp_object_find_path(child);
        if (!obj)
            obj = mtp_object_add(child, parent, S_ISDIR(st.st_mode),
                                 child_depth);
        if (obj) {
            obj->parent = parent;
            obj->dir = S_ISDIR(st.st_mode);
            obj->depth = (u8)child_depth;
            obj->scan_generation = s_mtp_scan_generation;
            mtp_object_scan_enqueue(scan, obj);
        }
    }
    closedir(dir);
}

static void mtp_object_scan(void)
{
    struct mtp_scan_context scan = {0};

    mtp_object_scan_dir(&scan, MTP_FS_ROOT, MTP_OBJECT_ROOT_HANDLE, 0);
    while (scan.head < scan.tail) {
        struct mtp_vendor_object *obj =
            &s_mtp_objects[scan.queue[scan.head++]];

        if (obj->used && obj->dir &&
            obj->scan_generation == s_mtp_scan_generation)
            mtp_object_scan_dir(&scan, obj->path, obj->handle, obj->depth);
    }
}

static void mtp_object_scan_reset(void)
{
    memset(s_mtp_objects, 0, sizeof(s_mtp_objects));
    s_mtp_object_count = 0;
    s_mtp_object_table_full = 0;
    s_mtp_object_scan_complete = 1;
    mtp_object_scan();
    s_mtp_object_last_scan_ms = systick_get_time_ms();
}

static void mtp_object_rescan(void)
{
    u32 i;
    struct stat st;
    s_mtp_scan_generation++;
    if (!s_mtp_scan_generation)
        s_mtp_scan_generation = 1;
    s_mtp_object_scan_complete = 1;
    mtp_object_scan();
    for (i = 0; i < MTP_OBJECT_MAX; i++)
        if (s_mtp_objects[i].used && s_mtp_objects[i].scan_generation != s_mtp_scan_generation &&
            (s_mtp_object_scan_complete || stat(s_mtp_objects[i].path, &st) < 0))
            s_mtp_objects[i].used = 0;
    s_mtp_object_table_full = !mtp_object_table_has_free_slot();
    s_mtp_object_last_scan_ms = systick_get_time_ms();
}

static void mtp_object_rescan_if_stale(void)
{
    u64 now = systick_get_time_ms();

    if (now - s_mtp_object_last_scan_ms >= MTP_OBJECT_RESCAN_INTERVAL_MS)
        mtp_object_rescan();
}


static int mtp_object_info_get(void *ctx, u32 handle,
                               struct mtp_object_info *info_out)
{
    struct mtp_vendor_object *obj = mtp_object_find(handle);
    struct stat st;
    const char *name;
    (void)ctx;
    if (!obj || stat(obj->path, &st) < 0) {
        mtp_object_rescan();
        obj = mtp_object_find(handle);
        if (!obj || stat(obj->path, &st) < 0)
            return -1;
    }
    memset(info_out, 0, sizeof(*info_out));
    info_out->storage_id = MTP_TEST_STORAGE_ID;
    name = strrchr(obj->path, '/');
    info_out->format = obj->dir ? MTP_FORMAT_ASSOCIATION :
                       mtp_object_format_from_name(name ? name + 1 : obj->path);
    info_out->association_type = obj->dir ? MTP_ASSOCIATION_TYPE : 0;
    info_out->compressed_size = obj->dir ? 0 : (u32)(st.st_size < 0 ? 0 : st.st_size);
    info_out->parent = obj->parent;
    name = strrchr(obj->path, '/');
    strncpy(info_out->filename, name ? name + 1 : obj->path,
            sizeof(info_out->filename) - 1);
    mtp_object_time_string(info_out->date_created, sizeof(info_out->date_created),
                           st.st_mtime);
    mtp_object_time_string(info_out->date_modified, sizeof(info_out->date_modified),
                           st.st_mtime);
    return 0;
}

static int mtp_object_num_get(void *ctx, u32 parent, u32 format, u32 *count_out)
{
    u32 i;
    (void)ctx;
    mtp_object_rescan_if_stale();
    if (parent == MTP_OBJECT_INVALID_HANDLE)
        parent = MTP_OBJECT_ROOT_HANDLE;
    *count_out = 0;
    for (i = 0; i < MTP_OBJECT_MAX; i++)
        if (s_mtp_objects[i].used && s_mtp_objects[i].parent == parent &&
            mtp_object_format_matches(&s_mtp_objects[i], format))
            (*count_out)++;
    return 0;
}

static int mtp_object_handles_get(void *ctx, u32 parent, u32 format,
                                  u32 *handles_out, u32 max_handles,
                                  u32 *count_out)
{
    u32 i;
    (void)ctx;
    mtp_object_rescan_if_stale();
    if (parent == MTP_OBJECT_INVALID_HANDLE)
        parent = MTP_OBJECT_ROOT_HANDLE;
    *count_out = 0;
    for (i = 0; i < MTP_OBJECT_MAX && *count_out < max_handles; i++)
        if (s_mtp_objects[i].used && s_mtp_objects[i].parent == parent &&
            mtp_object_format_matches(&s_mtp_objects[i], format))
            handles_out[(*count_out)++] = s_mtp_objects[i].handle;
    return 0;
}

static int mtp_object_read(void *ctx, u32 handle, u64 offset, void *buf_out,
                           u32 len)
{
    struct mtp_vendor_object *obj = mtp_object_find(handle);
    int n, total = 0;
    (void)ctx;
    if (!obj || obj->dir) {
        printf("mtp: read handle=%u offset=%llu len=%u invalid\n",
                (unsigned int)handle, (unsigned long long)offset,
                (unsigned int)len);
        return -1;
    }
    if (s_mtp_download_fd < 0 || s_mtp_download_handle != handle) {
        mtp_object_download_close();
        s_mtp_download_fd = open(obj->path, O_RDONLY, 0);
        s_mtp_download_handle = handle;
    }
    if (s_mtp_download_fd < 0 || offset != s_mtp_download_offset) {
        if (s_mtp_download_fd < 0 || lseek(s_mtp_download_fd, offset, SEEK_SET) < 0) {
            printf("mtp: read handle=%u path=%s offset=%llu failed errno=%d\n",
                    (unsigned int)handle, obj->path,
                    (unsigned long long)offset, im_dfs_get_errno());
            mtp_object_download_close();
            return -1;
        }
        s_mtp_download_offset = offset;
    }
    if (s_mtp_download_fd < 0) {
        printf("mtp: read handle=%u path=%s offset=%llu failed errno=%d\n",
                (unsigned int)handle, obj->path,
                (unsigned long long)offset, im_dfs_get_errno());
        mtp_object_download_close();
        return -1;
    }
    while ((u32)total < len) {
        n = read(s_mtp_download_fd, (char *)buf_out + total, len - (u32)total);
        if (n < 0) {
            total = -1;
            break;
        }
        if (!n)
            break;
        total += n;
        s_mtp_download_offset += n;
    }
    return total;
}

static int mtp_object_write(void *ctx, u32 handle, u64 offset, const void *buf, u32 len)
{
    struct mtp_vendor_object *obj = mtp_object_find(handle);
    int fd, n;
    u32 total = 0;
    (void)ctx;
    if (!obj || obj->dir) return -1;
    if (s_mtp_upload_fd < 0 || s_mtp_upload_handle != handle) {
        mtp_object_upload_close(0);
        s_mtp_upload_fd = open(obj->path, O_WRONLY, 0);
        s_mtp_upload_handle = handle;
    }
    if (s_mtp_upload_fd < 0) {
        s_mtp_upload_handle = MTP_OBJECT_INVALID_HANDLE;
        return mtp_fs_error_from_errno(im_dfs_get_errno());
    }
    fd = s_mtp_upload_fd;
    if (lseek(fd, offset, SEEK_SET) < 0)
        return -EIO;
    while (total < len) {
        n = write(fd, (const char *)buf + total, len - total);
        if (n < 0)
            return mtp_fs_error_from_errno(im_dfs_get_errno());
        if (n == 0)
            return -EIO;
        total += (u32)n;
    }
    return (int)total;
}

static int mtp_object_sync(void *ctx, u32 handle)
{
    int ret;
    (void)ctx;

    if (s_mtp_upload_fd >= 0 && s_mtp_upload_handle != handle)
        return -1;
    ret = mtp_object_upload_close(1);
    if (!ret)
        mtp_object_rescan();
    return ret;
}

static void mtp_object_abort(void *ctx)
{
    (void)ctx;
    mtp_object_upload_close(0);
    mtp_object_download_close();
}

#define MTP_RM_RF_MAX_DEPTH 32
static char s_mtp_rm_rf_path[MTP_PATH_MAX];

/* Delete the directory currently stored in s_mtp_rm_rf_path. */
static int mtp_object_rm_rf_at(int depth)
{
    struct dirent *entry;
    struct stat st;
    DIR *dir;
    size_t base_len;
    int ret = 0;

    if (depth > MTP_RM_RF_MAX_DEPTH)
        return -ENAMETOOLONG;

    base_len = strlen(s_mtp_rm_rf_path);
    dir = opendir(s_mtp_rm_rf_path);
    if (dir) {
        while (!ret && (entry = readdir(dir)) != NULL) {
            size_t name_len;

            if (!entry->d_name[0] || entry->d_name[0] == '.')
                continue;
            name_len = strlen(entry->d_name);
            if (base_len + 1U + name_len >= sizeof(s_mtp_rm_rf_path)) {
                ret = -ENAMETOOLONG;
                break;
            }
            s_mtp_rm_rf_path[base_len] = '/';
            memcpy(s_mtp_rm_rf_path + base_len + 1U, entry->d_name,
                   name_len + 1U);
            if (stat(s_mtp_rm_rf_path, &st) < 0) {
                s_mtp_rm_rf_path[base_len] = 0;
                continue;
            }
            ret = S_ISDIR(st.st_mode) ? mtp_object_rm_rf_at(depth + 1) :
                                       unlink(s_mtp_rm_rf_path);
            s_mtp_rm_rf_path[base_len] = 0;
        }
        closedir(dir);
    }
    if (!ret)
        ret = rmdir(s_mtp_rm_rf_path);
    return ret;
}

/* Delete a directory tree without a path-sized stack frame per level. */
static int mtp_object_rm_rf(const char *path)
{
    size_t path_len = strlen(path);

    if (path_len >= sizeof(s_mtp_rm_rf_path))
        return -ENAMETOOLONG;
    memcpy(s_mtp_rm_rf_path, path, path_len + 1U);
    return mtp_object_rm_rf_at(0);
}

static int mtp_object_delete(void *ctx, u32 handle)
{
    struct mtp_vendor_object *obj = mtp_object_find(handle);
    int ret;
    (void)ctx;
    if (!obj) {
        printf("mtp: delete handle=%u not found\n", (unsigned int)handle);
        return -1;
    }
    /* The cached download may belong to a child of a directory being removed. */
    if (obj->dir || s_mtp_download_handle == handle)
        mtp_object_download_close();
    if (s_mtp_upload_fd >= 0)
        mtp_object_upload_close(1);
    printf("mtp: delete handle=%u path=%s dir=%u\n", (unsigned int)handle,
           obj->path, obj->dir);
    ret = obj->dir ? mtp_object_rm_rf(obj->path) : unlink(obj->path);
    if (ret)
        printf("mtp: delete handle=%u failed errno=%d\n", (unsigned int)handle,
               im_dfs_get_errno());
    if (!ret) {
        obj->used = 0;
        s_mtp_object_table_full = 0;
        s_mtp_object_last_scan_ms = systick_get_time_ms();
        printf("mtp: delete handle=%u ok\n", (unsigned int)handle);
    }
    return ret;
}

static int mtp_object_rename(void *ctx, u32 handle, const char *name)
{
    struct mtp_vendor_object *obj = mtp_object_find(handle);
    static char old[MTP_PATH_MAX], new_path[MTP_PATH_MAX], prefix[MTP_PATH_MAX];
    const char *slash;
    u32 i, old_len;
    (void)ctx;
    if (!obj || !name || !name[0] || strchr(name, '/') || strchr(name, '\\') ||
        !strcmp(name, ".") || !strcmp(name, ".."))
        return -1;
    if (s_mtp_download_handle == handle)
        mtp_object_download_close();
    if (s_mtp_upload_handle == handle && mtp_object_upload_close(1))
        return -1;
    strncpy(old, obj->path, sizeof(old) - 1);
    old[sizeof(old) - 1] = 0;
    slash = strrchr(old, '/');
    if (!slash)
        return -1;
    if ((size_t)(slash - old) + 1 + strlen(name) >= sizeof(new_path))
        return -1;
    memcpy(new_path, old, (size_t)(slash - old));
    new_path[slash - old] = 0;
    if (snprintf(new_path + (slash - old), sizeof(new_path) - (size_t)(slash - old),
                    "/%s", name) >=
        (int)(sizeof(new_path) - (size_t)(slash - old)))
        return -ENAMETOOLONG;
    if (!strcmp(old, new_path))
        return 0;
    if (stat(new_path, &(struct stat){0}) == 0)
        return -1;
    if (snprintf(prefix, sizeof(prefix), "%s/", old) >=
        (int)sizeof(prefix))
        return -ENAMETOOLONG;
    old_len = strlen(old);
    for (i = 0; i < MTP_OBJECT_MAX; i++) {
        if (!s_mtp_objects[i].used || strncmp(s_mtp_objects[i].path, prefix, old_len + 1))
            continue;
        if (strlen(new_path) + strlen(s_mtp_objects[i].path + old_len) >= MTP_PATH_MAX)
            return -ENAMETOOLONG;
    }
    if (rename(old, new_path) < 0) {
        printf("mtp: rename %s -> %s failed errno=%d\n", old, new_path,
               im_dfs_get_errno());
        return -1;
    }
    printf("mtp: rename %s -> %s ok\n", old, new_path);
    for (i = 0; i < MTP_OBJECT_MAX; i++) {
        if (!s_mtp_objects[i].used)
            continue;
        if (s_mtp_objects[i].handle == handle)
            strncpy(s_mtp_objects[i].path, new_path, sizeof(s_mtp_objects[i].path) - 1);
        else if (!strncmp(s_mtp_objects[i].path, prefix, old_len + 1)) {
            char child[MTP_PATH_MAX];
            if (snprintf(child, sizeof(child), "%s%s", new_path,
                            s_mtp_objects[i].path + old_len) >=
                (int)sizeof(child))
                return -ENAMETOOLONG;
            strncpy(s_mtp_objects[i].path, child, sizeof(s_mtp_objects[i].path) - 1);
        }
        s_mtp_objects[i].path[sizeof(s_mtp_objects[i].path) - 1] = 0;
    }
    s_mtp_object_last_scan_ms = systick_get_time_ms();
    return 0;
}

static int mtp_object_create(void *ctx, u32 parent,
                             const struct mtp_object_info *info,
                             u32 *handle_out)
{
    struct mtp_vendor_object *p;
    struct mtp_vendor_object *obj;
    char path[MTP_PATH_MAX];
    int fd;
    int is_dir;
    u32 child_depth;
    (void)ctx;
    if (parent == MTP_OBJECT_INVALID_HANDLE)
        parent = MTP_OBJECT_ROOT_HANDLE;
    p = parent ? mtp_object_find(parent) : NULL;
    if (parent && !p) {
        mtp_object_rescan();
        p = mtp_object_find(parent);
    }
    if (parent && (!p || !p->dir)) {
        printf("mtp: create parent=%u invalid or not directory\n",
               (unsigned int)parent);
        return -1;
    }
    if (!info->filename[0] || strchr(info->filename, '/') ||
        strchr(info->filename, '\\'))
        return -1;
    if (!strcmp(info->filename, ".") || !strcmp(info->filename, "..")) return -1;
    is_dir = info->association_type == MTP_ASSOCIATION_TYPE ||
                info->format == MTP_FORMAT_ASSOCIATION;
    child_depth = p ? (u32)p->depth + 1U : 1U;
    if (p) {
        if (strlen(p->path) + 1 + strlen(info->filename) >= sizeof(path)) return -1;
        snprintf(path, sizeof(path), "%s/%s", p->path, info->filename);
    } else {
        if (strlen(MTP_FS_ROOT) + 1 + strlen(info->filename) >= sizeof(path)) return -1;
        if (!strcmp(MTP_FS_ROOT, "/"))
            snprintf(path, sizeof(path), "/%s", info->filename);
        else
            snprintf(path, sizeof(path), "%s/%s", MTP_FS_ROOT, info->filename);
    }
    printf("mtp: create parent=%u parent_path=%s path=%s\n",
            (unsigned int)parent, p ? p->path : MTP_FS_ROOT, path);
    obj = mtp_object_find_path(path);
    if (obj) {
        if (!!obj->dir != !!(info->association_type == MTP_ASSOCIATION_TYPE ||
                                info->format == MTP_FORMAT_ASSOCIATION))
            return -1;
        if (!obj->dir) {
            int existing_fd;
            struct stat existing_st;
            u64 free_space;

            if (!stat(path, &existing_st) &&
                mtp_fs_space_get(true, &free_space) &&
                free_space + (u64)(existing_st.st_size > 0 ?
                                   existing_st.st_size : 0) < info->compressed_size) {
                printf("mtp: create %s rejected, size=%u free=%llu\n", path,
                        (unsigned int)info->compressed_size,
                        (unsigned long long)free_space);
                return -ENOSPC;
            }
            mtp_object_upload_close(0);
            if (s_mtp_download_handle == obj->handle)
                mtp_object_download_close();
            existing_fd = open(path, O_WRONLY | O_TRUNC, 0666);
            if (existing_fd < 0)
                return mtp_fs_error_from_errno(im_dfs_get_errno());
            close(existing_fd);
        }
        *handle_out = obj->handle;
        return 0;
    }
    if (!is_dir) {
        u64 free_space;

        if (mtp_fs_space_get(true, &free_space) &&
            free_space < info->compressed_size) {
            printf("mtp: create %s rejected, size=%u free=%llu\n", path,
                    (unsigned int)info->compressed_size,
                    (unsigned long long)free_space);
            return -ENOSPC;
        }
    }
    if (s_mtp_object_table_full && !mtp_object_table_has_free_slot())
        return -ENOSPC;
    if (is_dir) {
        if (mkdir(path, 0777) < 0) {
            int err = im_dfs_get_errno();

            printf("mtp: mkdir %s failed errno=%d\n", path, err);
            return mtp_fs_error_from_errno(err);
        }
        obj = mtp_object_add(path, parent, 1, child_depth);
    } else {
        fd = open(path, O_CREAT | O_WRONLY | O_TRUNC, 0666);
        if (fd < 0) {
            int err = im_dfs_get_errno();

            printf("mtp: create %s failed errno=%d\n", path, err);
            return mtp_fs_error_from_errno(err);
        }
        close(fd);
        obj = mtp_object_add(path, parent, 0, child_depth);
    }
    if (!obj) {
        if (is_dir)
            rmdir(path);
        else
            unlink(path);
        return -ENOSPC;
    }
    *handle_out = obj->handle;
    s_mtp_object_last_scan_ms = systick_get_time_ms();
    return 0;
}

static int mtp_yaffs_storage_info(void *ctx, struct mtp_storage_info *info_out)
{
    (void)ctx;
    if (!mtp_fs_is_mounted())
        return -ENODEV;
    memset(info_out, 0, sizeof(*info_out));
    info_out->storage_id = MTP_TEST_STORAGE_ID;
    info_out->storage_type = MTP_STORAGE_TYPE_FIXED;
    info_out->filesystem_type = MTP_STORAGE_FILESYSTEM_GENERIC_HIERARCHICAL;
    info_out->capacity = 0;
    info_out->free_space = 0;
    info_out->free_objects = MTP_OBJECT_INVALID_HANDLE;
    strcpy(info_out->description, "SF NAND YAFFS");
    strcpy(info_out->volume_label, "YAFFS");
    (void)mtp_fs_space_get(false, &info_out->capacity);
    (void)mtp_fs_space_get(true, &info_out->free_space);
    printf("mtp: storage id=0x%08x type=0x%04x fs=0x%04x capacity=%llu free=%llu\n",
            (unsigned int)info_out->storage_id, info_out->storage_type,
            info_out->filesystem_type,
            (unsigned long long)info_out->capacity,
            (unsigned long long)info_out->free_space);
    return 0;
}

static int mtp_fs_ensure_test_file(void)
{
    static const char initial_data[] = "FreeRTOS MTP test file\n";
    char path[MTP_MAX_STRING];
    struct stat st;
    int fd;

    if (!mtp_fs_is_mounted())
        return -1;
    if (!strcmp(s_mtp_fs.root, "/")) {
        if (snprintf(path, sizeof(path), "/mtp-test.txt") >=
            (int)sizeof(path))
            return -ENAMETOOLONG;
    } else if (snprintf(path, sizeof(path), "%s/mtp-test.txt", s_mtp_fs.root) >=
               (int)sizeof(path)) {
        return -ENAMETOOLONG;
    }
    if (!stat(path, &st) && S_ISREG(st.st_mode) &&
        st.st_size == (off_t)(sizeof(initial_data) - 1))
        return 0;

    fd = open(path, O_CREAT | O_RDWR | O_TRUNC, 0666);
    if (fd < 0) {
        printf("vendor init: open %s failed, errno=%d\n", path,
               im_dfs_get_errno());
        return -1;
    }
    if (write(fd, initial_data, sizeof(initial_data) - 1) != sizeof(initial_data) - 1) {
        printf("vendor init: write %s failed, errno=%d\n", path,
               im_dfs_get_errno());
        close(fd);
        return -1;
    }
    if (fsync(fd) < 0) {
        printf("vendor init: sync %s failed, errno=%d\n", path,
               im_dfs_get_errno());
        close(fd);
        return -1;
    }
    close(fd);
    return 0;
}

static const struct mtp_object_ops s_mtp_yaffs_objects = {
    .get_info = mtp_object_info_get,
    .get_num = mtp_object_num_get,
    .get_handles = mtp_object_handles_get,
    .read = mtp_object_read,
    .write = mtp_object_write,
    .sync = mtp_object_sync,
    .abort = mtp_object_abort,
    .create = mtp_object_create,
    .delete = mtp_object_delete,
    .rename = mtp_object_rename,
};
static struct mtp_storage_ops s_mtp_yaffs_storage = {
    .get_info = mtp_yaffs_storage_info,
    .objects = &s_mtp_yaffs_objects,
};

static struct mtp_config s_mtp_config = {
    .serialnumber = "yaffs-mtp-02", .manufacturer = "FreeRTOS",
    .product = "YAFFS MTP", .version = "1.0", .storage = &s_mtp_yaffs_storage,
    .storage_count = 1, .connect_cb = NULL,
};

error_code_t im_usb_example_gadget_mtp_test(void)
{
    int ret;

    if (mtp_fs_try_mount()) {
        printf("vendor init: YAFFS mount is unavailable at %s; MTP disabled\n", MTP_FS_ROOT);
        return IM_ERR_NOT_READY;
    }

    if (mtp_fs_ensure_test_file()) {
        printf("vendor init: cannot create %s/mtp-test.txt\n", MTP_FS_ROOT);
        return IM_ERR_IO;
    }

    mtp_object_scan_reset();
    ret = usb_core_init();
    if (ret != 0) {
        return IM_ERR_NOT_READY;
    }
    ret = gadget_mtp_init(&s_usb_id, &s_mtp_config);
    if (ret != 0) {
        usb_core_exit();
        return IM_ERR_NOT_READY;
    }

    return IM_OK;
}
