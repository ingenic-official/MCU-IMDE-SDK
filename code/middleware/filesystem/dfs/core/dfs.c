#include <dfs.h>
#include <dfs_fs.h>
#include <dfs_file.h>
#include "im_check.h"
#include "im_log.h"
#include "dfs_private.h"

#ifdef CONFIG_DFS_ELMFAT
#include "../backends/elmfat/dfs_elm.h"
#endif

#ifdef _USING_SHELL
#include "middleware/im_shell.h"
#endif

#if defined(CONFIG_DFS_YAFFS) && defined(CONFIG_MIDDLEWARE_SFC_NAND)
extern int dfs_yaffs_init(void);
#endif

/* device filesystem lock */
static struct mutex fslock;

#ifdef DFS_USING_WORKDIR
static char s_working_directory[DFS_PATH_MAX] = {"/"};
#endif

static struct dfs_fdtable _fdtab;
static int  fd_alloc(struct dfs_fdtable *fdt, int startfd);

#ifdef DFS_USING_WORKDIR
const char *dfs_working_directory_get(void)
{
    return s_working_directory;
}

void dfs_working_directory_reset(void)
{
    memset(s_working_directory, 0, sizeof(s_working_directory));
    s_working_directory[0] = '/';
}

void dfs_working_directory_set(const char *path, size_t path_len)
{
    IM_INTERNAL_CHECK_RETURN_VOID(IM_CHECK_SCOPE_INTERNAL, path != NULL);
    IM_INTERNAL_CHECK_RETURN_VOID(IM_CHECK_SCOPE_INTERNAL,
                                  path_len < sizeof(s_working_directory));

    memcpy(s_working_directory, path, path_len + 1U);
}
#endif

/*
 * this function will initialize device file system.
 */
int dfs_init(void)
{
    static bool init_ok = false;
    int ret;

    if (init_ok) {
        IM_LOGW("dfs already init");
        return 0;
    }

    dfs_filesystem_table_init();
    /* clean fd table */
    memset(&_fdtab, 0, sizeof(_fdtab));

    /* create device filesystem lock */
    os_mutex_init(&fslock);

#ifdef DFS_USING_WORKDIR
    /* set current working directory */
    dfs_working_directory_reset();
#endif

#ifdef CONFIG_DFS_ELMFAT
    ret = elm_init();
    if (ret < 0) {
        dfs_filesystem_table_init();
        memset(&_fdtab, 0, sizeof(_fdtab));
        return ret;
    }
#endif

#if defined(CONFIG_DFS_YAFFS) && defined(CONFIG_MIDDLEWARE_SFC_NAND)
    ret = dfs_yaffs_init();
    if (ret < 0) {
        dfs_filesystem_table_init();
        memset(&_fdtab, 0, sizeof(_fdtab));
        return ret;
    }
#endif

    init_ok = true;

    return 0;
}


/*
 * this function will lock device file system.
 *
 * @note please don't invoke it on ISR.
 */
void dfs_lock(void)
{
    os_mutex_lock(&fslock);
}

/*
 * this function will lock device file system.
 *
 * @note please don't invoke it on ISR.
 */
void dfs_unlock(void)
{
    os_mutex_unlock(&fslock);
}

static int fd_alloc(struct dfs_fdtable *fdt, int startfd)
{
    int idx;

    /* find an empty fd entry */
    for (idx = startfd; idx < (int)fdt->maxfd; idx++) {
        if (fdt->fds[idx] == NULL) {
            break;
        }
        if (fdt->fds[idx]->ref_count == 0) {
            break;
        }
    }

    /* allocate a larger FD container */
    if ((idx == (int)fdt->maxfd) && (fdt->maxfd < DFS_FD_MAX)) {
        int cnt, index;
        struct dfs_fd **fds;

        /* increase the number of FD with 4 step length */
        cnt = fdt->maxfd + 4;
        cnt = cnt > DFS_FD_MAX ? DFS_FD_MAX : cnt;

        fds = realloc(fdt->fds, cnt * sizeof(struct dfs_fd *));
        if (fds == NULL) {
            goto __exit; /* return fdt->maxfd */
        }

        /* clean the new allocated fds */
        for (index = fdt->maxfd; index < cnt; index++) {
            fds[index] = NULL;
        }

        fdt->fds   = fds;
        fdt->maxfd = cnt;
    }

    /* allocate  'struct dfs_fd' */
    if (idx < (int)fdt->maxfd && fdt->fds[idx] == NULL) {
        fdt->fds[idx] = calloc(1, sizeof(struct dfs_fd));
        if (fdt->fds[idx] == NULL) {
            idx = fdt->maxfd;
        }
    }

__exit:
    return idx;
}

/*
 * @ingroup Fd
 * This function will allocate a file descriptor.
 *
 * @return -1 on failed or the allocated file descriptor.
 */
int fd_new(void)
{
    struct dfs_fd *d;
    int idx;
    struct dfs_fdtable *fdt;

    fdt = dfs_fdtable_get();
    /* lock filesystem */
    dfs_lock();

    /* find an empty fd entry */
    idx = fd_alloc(fdt, 0);

    /* can't find an empty fd entry */
    if (idx == (int)fdt->maxfd) {
        idx = -(1 + DFS_FD_OFFSET);
        IM_LOGE("dfs fd new failed: no empty fd entry");
        goto __result;
    }

    d = fdt->fds[idx];
    d->ref_count = 1;
    d->magic = DFS_FD_MAGIC;

__result:
    dfs_unlock();
    return idx + DFS_FD_OFFSET;
}

/*
 * @ingroup Fd
 *
 * This function will return a file descriptor structure according to file
 * descriptor.
 *
 * @return NULL on on this file descriptor or the file descriptor structure
 * pointer.
 */
struct dfs_fd *fd_get(int fd)
{
    struct dfs_fd *d;
    struct dfs_fdtable *fdt;

    fdt = dfs_fdtable_get();
    fd = fd - DFS_FD_OFFSET;
    if ((fd < 0) || (fd >= (int)fdt->maxfd)) {
        return NULL;
    }

    dfs_lock();
    d = fdt->fds[fd];

    /* check dfs_fd valid or not */
    if ((d == NULL) || (d->magic != DFS_FD_MAGIC)) {
        dfs_unlock();
        return NULL;
    }

    /* increase the reference count */
    d->ref_count++;
    dfs_unlock();

    return d;
}

/*
 * @ingroup Fd
 *
 * This function will put the file descriptor.
 */
void fd_put(struct dfs_fd *fd)
{
    IM_INTERNAL_CHECK_RETURN_VOID(IM_CHECK_SCOPE_INTERNAL, fd != NULL);

    dfs_lock();

    fd->ref_count--;

    /* clear this fd entry */
    if (fd->ref_count == 0) {
        int index;
        struct dfs_fdtable *fdt;

        fdt = dfs_fdtable_get();
        for (index = 0; index < (int)fdt->maxfd; index++) {
            if (fdt->fds[index] == fd) {
                free(fd);
                fdt->fds[index] = 0;
                break;
            }
        }
    }
    dfs_unlock();
}

/*
 * @ingroup Fd
 *
 * This function will return whether this file has been opend.
 *
 * @param pathname the file path name.
 *
 * @return 0 on file has been open successfully, -1 on open failed.
 */
int fd_is_open(const char *pathname)
{
    char *fullpath;
    unsigned int index;
    struct dfs_filesystem *fs;
    struct dfs_fd *fd;
    struct dfs_fdtable *fdt;

    fdt = dfs_fdtable_get();
    fullpath = dfs_normalize_path(NULL, pathname);
    if (fullpath != NULL) {
        char *mountpath;
        fs = dfs_filesystem_lookup(fullpath);
        if (fs == NULL) {
            /* can't find mounted file system */
            free(fullpath);

            return -1;
        }

        /* get file path name under mounted file system */
        if (fs->path[0] == '/' && fs->path[1] == '\0') {
            mountpath = fullpath;
        } else {
            mountpath = fullpath + strlen(fs->path);
        }

        dfs_lock();

        for (index = 0; index < fdt->maxfd; index++) {
            fd = fdt->fds[index];
            if ((fd == NULL) || (fd->fops == NULL) || (fd->path == NULL)) {
                continue;
            }

            if (fd->fs == fs && strcmp(fd->path, mountpath) == 0) {
                /* found file in file descriptor table */
                free(fullpath);
                dfs_unlock();

                return 0;
            }
        }
        dfs_unlock();

        free(fullpath);
    }

    return -1;
}

/*
 * this function will return a sub-path name under directory.
 *
 * @param directory the parent directory.
 * @param filename the filename.
 *
 * @return the subdir pointer in filename
 */
const char *dfs_subdir(const char *directory, const char *filename)
{
    const char *dir;

    if (strlen(directory) == strlen(filename)) { /* it's a same path */
        return NULL;
    }

    dir = filename + strlen(directory);
    if ((*dir != '/') && (dir != filename)) {
        dir--;
    }

    return dir;
}


/*
 * this function will normalize a path according to specified parent directory
 * and file name.
 *
 * @param directory the parent path
 * @param filename the file name
 *
 * @return the built full file path (absolute path)
 */
char *dfs_normalize_path(const char *directory, const char *filename)
{
    char *fullpath;
    char *dst0, *dst, *src;
    char *current_path = NULL;
    /* check parameters */
    IM_INTERNAL_CHECK_RETURN(IM_CHECK_SCOPE_INTERNAL, filename != NULL, NULL);

#ifdef DFS_USING_WORKDIR
    if (directory == NULL) { /* shall use working directory */
        directory = dfs_working_directory_get();

    } else if (directory[0] != '/') {
        /* directory is relative path */
        const char *workdir = dfs_working_directory_get();

        current_path = malloc(strlen(workdir) + strlen(directory) + 2);
        if (current_path == NULL) {
            return NULL;
        }

        snprintf(current_path, strlen(workdir) + strlen(directory) + 2,
                 "%s/%s", workdir, directory);
        directory = current_path;

    } else {
        /* directory is absolute path */
        /* nothing todo */
    }
#else
    if ((directory == NULL) && (filename[0] != '/')) {
        IM_LOGE(NO_WORKING_DIR);

        return NULL;
    }
#endif

    if (filename[0] != '/') { /* it's a absolute path, use it directly */
        fullpath = malloc(strlen(directory) + strlen(filename) + 2);

        if (fullpath == NULL) {
            if (current_path) {
                free(current_path);
            }
            return NULL;
        }

        /* join path and file name */
        snprintf(fullpath, strlen(directory) + strlen(filename) + 2,
                 "%s/%s", directory, filename);
    } else {
        fullpath = strdup(filename); /* copy string */

        if (fullpath == NULL) {
            if (current_path) {
                free(current_path);
            }
            return NULL;
        }
    }

    src = fullpath;
    dst = fullpath;

    dst0 = dst;
    for (;;) {
        char c = *src;

        if (c == '.') {
            if (!src[1]) { /* '.' and ends */
                src++;
            } else if (src[1] == '/') {
                /* './' case */
                src += 2;

                while ((*src == '/') && (*src != '\0')) {
                    src++;
                }
                continue;
            } else if (src[1] == '.') {
                if (!src[2]) {
                    /* '..' and ends case */
                    src += 2;
                    goto up_one;
                } else if (src[2] == '/') {
                    /* '../' case */
                    src += 3;

                    while ((*src == '/') && (*src != '\0')) {
                        src++;
                    }
                    goto up_one;
                }
            }
        }

        /* copy up the next '/' and erase all '/' */
        while (((c = *src++) != '\0') && (c != '/')) {
            *dst++ = c;
        }

        if (c == '/') {
            *dst++ = '/';
            while (c == '/') {
                c = *src++;
            }

            src--;
        } else if (!c) {
            break;
        }

        continue;

up_one:
        dst--;
        if (dst < dst0) {
            free(fullpath);
            if (current_path) {
                free(current_path);
            }
            return NULL;
        }
        while ((dst0 < dst) && (dst[-1] != '/')) {
            dst--;
        }
    }

    *dst = '\0';

    /* remove '/' in the end of path if exist */
    dst--;
    if ((dst != fullpath) && (*dst == '/')) {
        *dst = '\0';
    }

    /* final check fullpath is not empty, for the special path of lwext "/.." */
    if ('\0' == fullpath[0]) {
        fullpath[0] = '/';
        fullpath[1] = '\0';
    }

    if (current_path) {
        free(current_path);
    }

    return fullpath;
}


/*
 * This function will get the file descriptor table of current process.
 */
struct dfs_fdtable *dfs_fdtable_get(void)
{
    struct dfs_fdtable *fdt;
    fdt = &_fdtab;

    return fdt;
}

#ifdef _USING_SHELL

int list_fd(void)
{
    int index;
    struct dfs_fdtable *fd_table;

    fd_table = dfs_fdtable_get();
    if (fd_table == NULL) {
        return -1;
    }

    os_enter_critical();

    im_shell_printf("fd type    ref magic  path\r\n");
    im_shell_printf("-- ------  --- ----- ------\r\n");
    for (index = 0; index < (int)fd_table->maxfd; index++) {
        struct dfs_fd *fd = fd_table->fds[index];

        if (fd && fd->fops) {
            im_shell_printf("%2d ", index);
            if (fd->type == FT_DIRECTORY) {
                im_shell_printf("%-7.7s ", "dir");
            } else if (fd->type == FT_REGULAR) {
                im_shell_printf("%-7.7s ", "file");
            } else if (fd->type == FT_SOCKET) {
                im_shell_printf("%-7.7s ", "socket");
            } else if (fd->type == FT_USER) {
                im_shell_printf("%-7.7s ", "user");
            } else {
                im_shell_printf("%-8.8s ", "unknown");
            }
            im_shell_printf("%3d ", fd->ref_count);
            im_shell_printf("%04x  ", fd->magic);
            if (fd->path) {
                im_shell_printf("%s\r\n", fd->path);
            } else {
                im_shell_printf("\r\n");
            }
        }
    }
    os_exit_critical();

    return 0;
}

#endif

#include <dfs_posix.h>

int mount_fs(const char *dir_name, const char *device_name,
             const char *fs_type, unsigned long rwflag,
             const void *data, enum format_filesystem_type format)
{
    int ret;
    DIR *dir = NULL;
    int try_count = 0;
    int fs_errno;

    if (!device_name || !fs_type) {
        return -IM_ERR_NO_DEVICE;
    }

    for (;;) {
        /*
         * mount fs to test fs exist
         */
        ret = dfs_mount(device_name, dir_name, fs_type, rwflag, data);
        if (ret) {
            fs_errno = im_dfs_get_errno();
            if (fs_errno == -IM_ERR_NOT_FOUND) {
                goto mkfs_and_try_again;
            } else {
                IM_LOGE("filesystem mount device(%s) type(%s) to dir(%s) failed ret=%d error=%d",
                        device_name, fs_type, dir_name, ret, fs_errno);
                return ret;
            }
        }
        /*
         * open root dir to ensure fs is ok
         */
        dir = opendir(dir_name);
        if (dir == NULL) {
            fs_errno = im_dfs_get_errno();
            ret = fs_errno;
            dfs_unmount(dir_name);
            if (fs_errno == -IM_ERR_NOT_FOUND) {
                goto mkfs_and_try_again;
            }
            return ret;
        }
        /*
         * now fs is ok
         */
        closedir(dir);

        return 0;

mkfs_and_try_again:
        if (try_count++ == 1) {
            IM_LOGE("filesystem retry mount device(%s) type(%s) to dir(%s) failed ret=%d error=%d",
                    device_name, fs_type, dir_name, ret, fs_errno);
            return ret;
        }

#if defined(CONFIG_DFS_MOUNT_AUTO_FORMAT)
        /*
         * mkfs: if fs is not exist or have error, mkfs and test again
         *
         * The reason goes straight to the console instead of IM_LOGW: a
         * queued line would be drained right here, while the mount point is
         * still a plain directory of the root filesystem, and the storage
         * log sink would bind its file to that directory and keep writing
         * there after this mount completes.
         */
        if (FORMAT_FILESYSTEM_TYPE_NO_FORMAT != format) {
            (void)printf("dfs: device(%s) type(%s) dir(%s) carries no usable "
                         "filesystem (errno=%d), mkfs and mount again\n",
                         device_name, fs_type, dir_name, fs_errno);
            ret = dfs_mkfs(fs_type, device_name);
            if (ret) {
                return ret;
            }
            continue;
        }
#else
        (void)format;
#endif

        IM_LOGE("filesystem mount device(%s) type(%s) to dir(%s) failed ret=%d error=%d",
                device_name, fs_type, dir_name, ret, fs_errno);
        return ret;
    }

    return 0;
}
