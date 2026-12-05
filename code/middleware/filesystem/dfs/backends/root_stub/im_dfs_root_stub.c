#include "im_dfs_root_stub.h"

#include <stdlib.h>
#include <string.h>

#include <dfs_file.h>
#include <dfs_fs.h>
#include <os/os.h>

#define IM_DFS_ROOT_STUB_NAME "root-stub"

struct im_dfs_root_stub_entry {
    char *name;
    struct im_dfs_root_stub_entry *next;
};

static DEFINE_MUTEX(s_root_stub_lock);
static struct im_dfs_root_stub_entry *s_root_stub_entries;
static bool s_root_stub_registered;
static bool s_root_stub_mounted;

static const char *im_dfs_root_stub_name(const char *path)
{
    const char *name;

    if (path == NULL || path[0] != '/')
        return NULL;
    name = path + 1;
    if (name[0] == '\0' || strchr(name, '/') != NULL ||
        strlen(name) >= DFS_PATH_MAX)
        return NULL;
    return name;
}

static bool im_dfs_root_stub_entry_exists_locked(const char *name)
{
    struct im_dfs_root_stub_entry *entry;

    for (entry = s_root_stub_entries; entry != NULL; entry = entry->next) {
        if (strcmp(entry->name, name) == 0)
            return true;
    }
    return false;
}

static int im_dfs_root_stub_mount(struct dfs_filesystem *fs,
                                  unsigned long flags, const void *data)
{
    (void)flags;
    (void)data;
    if (fs == NULL || fs->dev_id != NULL)
        return -IM_ERR_INVALID_PARAM;
    s_root_stub_mounted = true;
    return 0;
}

static int im_dfs_root_stub_unmount(struct dfs_filesystem *fs)
{
    (void)fs;
    return -IM_ERR_READ_ONLY;
}

static int im_dfs_root_stub_open(struct dfs_fd *fd)
{
    const char *name;
    bool exists;

    if (fd == NULL || fd->path == NULL)
        return -IM_ERR_INVALID_PARAM;
    if ((fd->flags & O_CREAT) != 0)
        return -IM_ERR_READ_ONLY;
    if ((fd->flags & O_DIRECTORY) == 0)
        return -IM_ERR_IS_DIRECTORY;
    if (strcmp(fd->path, "/") == 0)
        return 0;

    name = im_dfs_root_stub_name(fd->path);
    if (name == NULL)
        return -IM_ERR_NOT_FOUND;
    os_mutex_lock(&s_root_stub_lock);
    exists = im_dfs_root_stub_entry_exists_locked(name);
    os_mutex_unlock(&s_root_stub_lock);
    return exists ? 0 : -IM_ERR_NOT_FOUND;
}

static int im_dfs_root_stub_close(struct dfs_fd *fd)
{
    (void)fd;
    return 0;
}

static int im_dfs_root_stub_read(struct dfs_fd *fd, void *buffer, size_t count)
{
    (void)fd;
    (void)buffer;
    (void)count;
    return -IM_ERR_IS_DIRECTORY;
}

static int im_dfs_root_stub_write(struct dfs_fd *fd, const void *buffer,
                                  size_t count)
{
    (void)fd;
    (void)buffer;
    (void)count;
    return -IM_ERR_READ_ONLY;
}

static int im_dfs_root_stub_getdents(struct dfs_fd *fd, struct dirent *dirp,
                                     uint32_t count)
{
    struct im_dfs_root_stub_entry *entry;
    uint32_t capacity;
    uint32_t index;
    uint32_t skip;

    if (fd == NULL || dirp == NULL || strcmp(fd->path, "/") != 0)
        return -IM_ERR_INVALID_PARAM;
    capacity = count / sizeof(*dirp);
    if (capacity == 0U)
        return -IM_ERR_INVALID_PARAM;
    skip = (uint32_t)fd->pos / sizeof(*dirp);
    index = 0U;

    os_mutex_lock(&s_root_stub_lock);
    entry = s_root_stub_entries;
    while (entry != NULL && skip != 0U) {
        entry = entry->next;
        skip--;
    }
    while (entry != NULL && index < capacity) {
        size_t length = strlen(entry->name);

        memset(&dirp[index], 0, sizeof(dirp[index]));
        dirp[index].d_type = DT_DIR;
        dirp[index].d_namlen = (uint8_t)length;
        dirp[index].d_reclen = (uint16_t)sizeof(dirp[index]);
        memcpy(dirp[index].d_name, entry->name, length + 1U);
        index++;
        entry = entry->next;
    }
    os_mutex_unlock(&s_root_stub_lock);
    fd->pos += (off_t)(index * sizeof(*dirp));
    return (int)(index * sizeof(*dirp));
}

static int im_dfs_root_stub_stat(struct dfs_filesystem *fs,
                                 const char *path, struct stat *buffer)
{
    const char *name;
    bool exists;

    (void)fs;
    if (path == NULL || buffer == NULL)
        return -IM_ERR_INVALID_PARAM;
    name = im_dfs_root_stub_name(path);
    if (name == NULL)
        return -IM_ERR_NOT_FOUND;
    os_mutex_lock(&s_root_stub_lock);
    exists = im_dfs_root_stub_entry_exists_locked(name);
    os_mutex_unlock(&s_root_stub_lock);
    if (!exists)
        return -IM_ERR_NOT_FOUND;
    memset(buffer, 0, sizeof(*buffer));
    buffer->st_mode = S_IFDIR | S_IRUSR | S_IRGRP | S_IROTH |
                      S_IXUSR | S_IXGRP | S_IXOTH;
    return 0;
}

static int im_dfs_root_stub_read_only(struct dfs_filesystem *fs,
                                      const char *path)
{
    (void)fs;
    (void)path;
    return -IM_ERR_READ_ONLY;
}

static int im_dfs_root_stub_rename(struct dfs_filesystem *fs,
                                   const char *old_path,
                                   const char *new_path)
{
    (void)fs;
    (void)old_path;
    (void)new_path;
    return -IM_ERR_READ_ONLY;
}

static const struct dfs_file_ops s_root_stub_file_ops = {
    .open = im_dfs_root_stub_open,
    .close = im_dfs_root_stub_close,
    .read = im_dfs_root_stub_read,
    .write = im_dfs_root_stub_write,
    .getdents = im_dfs_root_stub_getdents,
};

static const struct dfs_filesystem_ops s_root_stub_ops = {
    .name = IM_DFS_ROOT_STUB_NAME,
    .flags = DFS_FS_FLAG_DEFAULT,
    .fops = &s_root_stub_file_ops,
    .mount = im_dfs_root_stub_mount,
    .unmount = im_dfs_root_stub_unmount,
    .unlink = im_dfs_root_stub_read_only,
    .stat = im_dfs_root_stub_stat,
    .rename = im_dfs_root_stub_rename,
};

int im_dfs_root_stub_init(void)
{
    int status;

    if (s_root_stub_registered)
        return 0;
    status = dfs_register(&s_root_stub_ops);
    if (status == 0)
        s_root_stub_registered = true;
    return status;
}

error_code_t im_dfs_root_stub_mount_point_create(const char *path)
{
    struct im_dfs_root_stub_entry *entry;
    const char *name = im_dfs_root_stub_name(path);

    if (!s_root_stub_mounted)
        return IM_ERR_NOT_READY;
    if (name == NULL)
        return IM_ERR_INVALID_PARAM;
    entry = calloc(1U, sizeof(*entry));
    if (entry == NULL)
        return IM_ERR_NO_MEMORY;
    entry->name = strdup(name);
    if (entry->name == NULL) {
        free(entry);
        return IM_ERR_NO_MEMORY;
    }
    os_mutex_lock(&s_root_stub_lock);
    if (im_dfs_root_stub_entry_exists_locked(name)) {
        os_mutex_unlock(&s_root_stub_lock);
        free(entry->name);
        free(entry);
        return IM_ERR_ALREADY_EXISTS;
    }
    entry->next = s_root_stub_entries;
    s_root_stub_entries = entry;
    os_mutex_unlock(&s_root_stub_lock);
    return IM_OK;
}

error_code_t im_dfs_root_stub_mount_point_remove(const char *path)
{
    struct im_dfs_root_stub_entry **link;
    struct im_dfs_root_stub_entry *entry;
    const char *name = im_dfs_root_stub_name(path);

    if (!s_root_stub_mounted)
        return IM_ERR_NOT_READY;
    if (name == NULL)
        return IM_ERR_INVALID_PARAM;
    os_mutex_lock(&s_root_stub_lock);
    for (link = &s_root_stub_entries; *link != NULL;
         link = &(*link)->next) {
        if (strcmp((*link)->name, name) == 0) {
            entry = *link;
            *link = entry->next;
            os_mutex_unlock(&s_root_stub_lock);
            free(entry->name);
            free(entry);
            return IM_OK;
        }
    }
    os_mutex_unlock(&s_root_stub_lock);
    return IM_ERR_NOT_FOUND;
}

bool im_dfs_root_stub_is_mounted(void)
{
    return s_root_stub_mounted;
}
