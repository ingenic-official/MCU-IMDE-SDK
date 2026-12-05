#include <dfs.h>
#include <dfs_posix.h>
#include "dfs_private.h"
#include "im_log.h"
#include "newlib_port.h"

/* Standard IO device handles. */
#define STDIN       0
#define STDOUT      1
#define STDERR      2

/* Standard IO device name defines. */
static const char s_stdin_name[]  = "STDIN";
static const char s_stdout_name[] = "STDOUT";
static const char s_stderr_name[] = "STDERR";

/*
 * this function is a POSIX compliant version, which will open a file and
 * return a file descriptor according specified flags.
 *
 * @param file the path name of file.
 * @param flags the file open flags.
 *
 * @return the non-negative integer on successful open, others for failed.
 */
int open(const char *file, int flags, ...)
{
    int fd, result;
    struct dfs_fd *d;

    if (file == NULL) {
        im_dfs_set_errno(-IM_ERR_INVALID_PARAM);
        return -1;
    }

    /* Register standard Input Output devices. */
    if (strcmp(file, s_stdin_name) == 0) {
        return (STDIN);
    }
    if (strcmp(file, s_stdout_name) == 0) {
        return (STDOUT);
    }
    if (strcmp(file, s_stderr_name) == 0) {
        return (STDERR);
    }

    /* allocate a fd */
    fd = fd_new();
    if (fd < 0) {
        im_dfs_set_errno(-IM_ERR_NO_MEMORY);

        return -1;
    }
    d = fd_get(fd);
    if (d == NULL) {
        im_dfs_set_errno(-IM_ERR_BAD_FILE);

        return -1;
    }

    result = dfs_file_open(d, file, flags);
    if (result < 0) {
        /* release the ref-count of fd */
        fd_put(d);
        fd_put(d);

        im_dfs_set_errno(result);

        return -1;
    }

    /* release the ref-count of fd */
    fd_put(d);

    return fd;
}

/*
 * this function is a POSIX compliant version, which will close the open
 * file descriptor.
 *
 * @param fd the file descriptor.
 *
 * @return 0 on successful, -1 on failed.
 */
int close(int fd)
{
    int result;
    struct dfs_fd *d;

    d = fd_get(fd);
    if (d == NULL) {
        im_dfs_set_errno(-IM_ERR_BAD_FILE);

        return -1;
    }

    result = dfs_file_close(d);
    fd_put(d);

    if (result < 0) {
        /* release the ref-count of fd */
        fd_put(d);

        im_dfs_set_errno(result);

        return -1;
    }

    fd_put(d);

    return 0;
}

/*
 * this function is a POSIX compliant version, which will read specified data
 * buffer length for an open file descriptor.
 *
 * @param fd the file descriptor.
 * @param buf the buffer to save the read data.
 * @param len the maximal length of data buffer
 *
 * @return the actual read data buffer length. If the returned value is 0, it
 * may be reach the end of file, please check fs error.
 */
#if defined(_USING_NEWLIB) && defined(_EXFUN)
_READ_WRITE_RETURN_TYPE _EXFUN(read, (int fd, void *buf, size_t len))
#else
int read(int fd, void *buf, size_t len)
#endif
{
    int result;
    struct dfs_fd *d;

    if (fd == STDIN) {
        return (int)newlib_port_stdin_read(buf, len);
    }

    if ((fd == STDOUT) || (fd == STDERR)) {
        return -1;
    }

    /* get the fd */
    d = fd_get(fd);
    if (d == NULL) {
        im_dfs_set_errno(-IM_ERR_BAD_FILE);

        return -1;
    }

    result = dfs_file_read(d, buf, len);
    if (result < 0) {
        fd_put(d);
        im_dfs_set_errno(result);

        return -1;
    }

    /* release the ref-count of fd */
    fd_put(d);

    return result;
}

/*
 * this function is a POSIX compliant version, which will write specified data
 * buffer length for an open file descriptor.
 *
 * @param fd the file descriptor
 * @param buf the data buffer to be written.
 * @param len the data buffer length.
 *
 * @return the actual written data buffer length.
 */
#if defined(_USING_NEWLIB) && defined(_EXFUN)
_READ_WRITE_RETURN_TYPE _EXFUN(write, (int fd, const void *buf, size_t len))
#else
int write(int fd, const void *buf, size_t len)
#endif
{
    int result;
    struct dfs_fd *d;

    if ((fd == STDOUT) || (fd == STDERR)) {
        return (int)newlib_port_stdout_write(buf, len);
    }

    if (fd == STDIN) {
        return -1;
    }

    /* get the fd */
    d = fd_get(fd);
    if (d == NULL) {
        im_dfs_set_errno(-IM_ERR_BAD_FILE);

        return -1;
    }

    result = dfs_file_write(d, buf, len);
    if (result < 0) {
        fd_put(d);
        im_dfs_set_errno(result);

        return -1;
    }

    /* release the ref-count of fd */
    fd_put(d);

    return result;
}

/*
 * this function is a POSIX compliant version, which will seek the offset for
 * an open file descriptor.
 *
 * @param fd the file descriptor.
 * @param offset the offset to be seeked.
 * @param whence the directory of seek.
 *
 * @return the current read/write position in the file, or -1 on failed.
 */
off_t lseek(int fd, off_t offset, int whence)
{
    int result;
    struct dfs_fd *d;

    d = fd_get(fd);
    if (d == NULL) {
        im_dfs_set_errno(-IM_ERR_BAD_FILE);

        return -1;
    }

    switch (whence) {
    case SEEK_SET:
        break;

    case SEEK_CUR:
        offset += d->pos;
        break;

    case SEEK_END:
        offset += d->size;
        break;

    default:
        fd_put(d);
        im_dfs_set_errno(-IM_ERR_INVALID_PARAM);

        return -1;
    }

    if (offset < 0) {
        fd_put(d);
        im_dfs_set_errno(-IM_ERR_INVALID_PARAM);

        return -1;
    }
    result = dfs_file_lseek(d, offset);
    if (result < 0) {
        fd_put(d);
        im_dfs_set_errno(result);

        return -1;
    }

    /* release the ref-count of fd */
    fd_put(d);

    return offset;
}


/*
 * this function is a POSIX compliant version, which will rename old file name
 * to new file name.
 *
 * @param old the old file name.
 * @param new the new file name.
 *
 * @return 0 on successful, -1 on failed.
 *
 * note: the old and new file name must be belong to a same file system.
 */
int rename(const char *old, const char *new)
{
    int result;

    result = dfs_file_rename(old, new);
    if (result < 0) {
        im_dfs_set_errno(result);

        return -1;
    }

    return 0;
}


/*
 * this function is a POSIX compliant version, which will unlink (remove) a
 * specified path file from file system.
 *
 * @param pathname the specified path name to be unlinked.
 *
 * @return 0 on successful, -1 on failed.
 */
int unlink(const char *pathname)
{
    int result;

    result = dfs_file_unlink(pathname);
    if (result < 0) {
        im_dfs_set_errno(result);

        return -1;
    }

    return 0;
}

#ifndef _WIN32 /* we can not implement these functions */
/*
 * this function is a POSIX compliant version, which will get file information.
 *
 * @param file the file name
 * @param buf the data buffer to save stat description.
 *
 * @return 0 on successful, -1 on failed.
 */
int stat(const char *file, struct stat *buf)
{
    int result;

    result = dfs_file_stat(file, buf);
    if (result < 0) {
        im_dfs_set_errno(result);

        return -1;
    }

    return result;
}

/*
 * this function is a POSIX compliant version, which will get file status.
 *
 * @param fildes the file description
 * @param buf the data buffer to save stat description.
 *
 * @return 0 on successful, -1 on failed.
 */
int fstat(int fildes, struct stat *buf)
{
    struct dfs_fd *d;

    /* get the fd */
    d = fd_get(fildes);
    if (d == NULL) {
        im_dfs_set_errno(-IM_ERR_BAD_FILE);

        return -1;
    }

    /* it's the root directory */
    buf->st_dev = 0;

    buf->st_mode = S_IFREG | S_IRUSR | S_IRGRP | S_IROTH |
                   S_IWUSR | S_IWGRP | S_IWOTH;
    if (d->type == FT_DIRECTORY) {
        buf->st_mode &= ~S_IFREG;
        buf->st_mode |= S_IFDIR | S_IXUSR | S_IXGRP | S_IXOTH;
    }

    buf->st_size    = d->size;
    buf->st_mtime   = 0;

    fd_put(d);

    return IM_OK;
}

#endif

/*
 * this function is a POSIX compliant version, which shall request that all data
 * for the open file descriptor named by fildes is to be transferred to the storage
 * device associated with the file described by fildes.
 *
 * @param fildes the file description
 *
 * @return 0 on successful completion. Otherwise, -1 shall be returned and fs error
 * set to indicate the error.
 */
int fsync(int fildes)
{
    int ret;
    struct dfs_fd *d;

    /* get the fd */
    d = fd_get(fildes);
    if (d == NULL) {
        im_dfs_set_errno(-IM_ERR_BAD_FILE);
        return -1;
    }

    ret = dfs_file_flush(d);

    fd_put(d);
    return ret;
}

/*
 * this function is a POSIX compliant version, which shall perform a variety of
 * control functions on devices.
 *
 * @param fildes the file description
 * @param cmd the specified command
 * @param data represents the additional information that is needed by this
 * specific device to perform the requested function.
 *
 * @return 0 on successful completion. Otherwise, -1 shall be returned and fs error
 * set to indicate the error.
 */
int fcntl(int fildes, int cmd, ...)
{
    int ret = -1;
    struct dfs_fd *d;

    /* get the fd */
    d = fd_get(fildes);
    if (d) {
        void *arg;
        va_list ap;

        va_start(ap, cmd);
        arg = va_arg(ap, void *);
        va_end(ap);

        ret = dfs_file_ioctl(d, cmd, arg);
        fd_put(d);
    } else {
        ret = -IM_ERR_BAD_FILE;
    }

    if (ret < 0) {
        im_dfs_set_errno(ret);
        ret = -1;
    }

    return ret;
}

/*
 * this function is a POSIX compliant version, which shall perform a variety of
 * control functions on devices.
 *
 * @param fildes the file description
 * @param cmd the specified command
 * @param data represents the additional information that is needed by this
 * specific device to perform the requested function.
 *
 * @return 0 on successful completion. Otherwise, -1 shall be returned and fs error
 * set to indicate the error.
 */
int ioctl(int fildes, int cmd, ...)
{
    void *arg;
    va_list ap;

    va_start(ap, cmd);
    arg = va_arg(ap, void *);
    va_end(ap);

    /* we use fcntl for this API. */
    return fcntl(fildes, cmd, arg);
}


/*
 * this function is a POSIX compliant version, which will return the
 * information about a mounted file system.
 *
 * @param path the path which mounted file system.
 * @param buf the buffer to save the returned information.
 *
 * @return 0 on successful, others on failed.
 */
int statfs(const char *path, struct statfs *buf)
{
    int result;

    result = dfs_statfs(path, buf);
    if (result < 0) {
        im_dfs_set_errno(result);

        return -1;
    }

    return result;
}


/*
 * this function is a POSIX compliant version, which will make a directory
 *
 * @param path the directory path to be made.
 * @param mode
 *
 * @return 0 on successful, others on failed.
 */
int mkdir(const char *path, mode_t mode)
{
    int fd;
    struct dfs_fd *d;
    int result;

    (void)mode;

    fd = fd_new();
    if (fd == -1) {
        im_dfs_set_errno(-IM_ERR_NO_MEMORY);

        return -1;
    }

    d = fd_get(fd);
    if (d == NULL) {
        im_dfs_set_errno(-IM_ERR_BAD_FILE);

        return -1;
    }

    result = dfs_file_open(d, path, O_DIRECTORY | O_CREAT);

    if (result < 0) {
        fd_put(d);
        fd_put(d);
        im_dfs_set_errno(result);

        return -1;
    }

    dfs_file_close(d);
    fd_put(d);
    fd_put(d);

    return 0;
}


/*
 * this function is a POSIX compliant version, which will remove a directory.
 *
 * @param pathname the path name to be removed.
 *
 * @return 0 on successful, others on failed.
 */
int rmdir(const char *pathname)
{
    int result;

    result = dfs_file_unlink(pathname);
    if (result < 0) {
        im_dfs_set_errno(result);

        return -1;
    }

    return 0;
}


/*
 * this function is a POSIX compliant version, which will open a directory.
 *
 * @param name the path name to be open.
 *
 * @return the DIR pointer of directory, NULL on open directory failed.
 */
DIR *opendir(const char *name)
{
    struct dfs_fd *d;
    int fd, result;
    DIR *t;

    t = NULL;

    /* allocate a fd */
    fd = fd_new();
    if (fd == -1) {
        im_dfs_set_errno(-IM_ERR_NO_MEMORY);

        return NULL;
    }
    d = fd_get(fd);
    if (d == NULL) {
        im_dfs_set_errno(-IM_ERR_BAD_FILE);

        return NULL;
    }

    result = dfs_file_open(d, name, O_RDONLY | O_DIRECTORY);
    if (result >= 0) {
        /* open successfully */
        t = (DIR *) malloc(sizeof(DIR));
        if (t == NULL) {
            dfs_file_close(d);
            fd_put(d);
        } else {
            memset(t, 0, sizeof(DIR));

            t->fd = fd;
        }
        fd_put(d);

        return t;
    }

    /* open failed */
    fd_put(d);
    fd_put(d);
    im_dfs_set_errno(result);

    return NULL;
}


/*
 * this function is a POSIX compliant version, which will return a pointer
 * to a dirent structure representing the next directory entry in the
 * directory stream.
 *
 * @param d the directory stream pointer.
 *
 * @return the next directory entry, NULL on the end of directory or failed.
 */
struct dirent *readdir(DIR *d)
{
    int result;
    struct dfs_fd *fd;

    fd = fd_get(d->fd);
    if (fd == NULL) {
        im_dfs_set_errno(-IM_ERR_BAD_FILE);
        return NULL;
    }

    if (d->num) {
        struct dirent *dirent_ptr;
        dirent_ptr = (struct dirent *)&d->buf[d->cur];
        d->cur += dirent_ptr->d_reclen;
    }

    if (!d->num || d->cur >= d->num) {
        /* get a new entry */
        result = dfs_file_getdents(fd,
                                   (struct dirent *)d->buf,
                                   sizeof(d->buf) - 1);
        if (result <= 0) {
            fd_put(fd);
            im_dfs_set_errno(result);

            return NULL;
        }

        d->num = result;
        d->cur = 0; /* current entry index */
    }

    fd_put(fd);

    return (struct dirent *)(d->buf + d->cur);
}


/*
 * this function is a POSIX compliant version, which will return current
 * location in directory stream.
 *
 * @param d the directory stream pointer.
 *
 * @return the current location in directory stream.
 */
long telldir(DIR *d)
{
    struct dfs_fd *fd;
    long result;

    fd = fd_get(d->fd);
    if (fd == NULL) {
        im_dfs_set_errno(-IM_ERR_BAD_FILE);

        return 0;
    }

    result = fd->pos - d->num + d->cur;
    fd_put(fd);

    return result;
}


/*
 * this function is a POSIX compliant version, which will set position of
 * next directory structure in the directory stream.
 *
 * @param d the directory stream.
 * @param offset the offset in directory stream.
 */
void seekdir(DIR *d, off_t offset)
{
    struct dfs_fd *fd;

    fd = fd_get(d->fd);
    if (fd == NULL) {
        im_dfs_set_errno(-IM_ERR_BAD_FILE);

        return ;
    }

    /* seek to the offset position of directory */
    if (dfs_file_lseek(fd, offset) >= 0) {
        d->num = d->cur = 0;
    }
    fd_put(fd);
}


/*
 * this function is a POSIX compliant version, which will reset directory
 * stream.
 *
 * @param d the directory stream.
 */
void rewinddir(DIR *d)
{
    struct dfs_fd *fd;

    fd = fd_get(d->fd);
    if (fd == NULL) {
        im_dfs_set_errno(-IM_ERR_BAD_FILE);

        return ;
    }

    /* seek to the beginning of directory */
    if (dfs_file_lseek(fd, 0) >= 0) {
        d->num = d->cur = 0;
    }
    fd_put(fd);
}


/*
 * this function is a POSIX compliant version, which will close a directory
 * stream.
 *
 * @param d the directory stream.
 *
 * @return 0 on successful, -1 on failed.
 */
int closedir(DIR *d)
{
    int result;
    struct dfs_fd *fd;

    fd = fd_get(d->fd);
    if (fd == NULL) {
        im_dfs_set_errno(-IM_ERR_BAD_FILE);

        return -1;
    }

    result = dfs_file_close(fd);
    fd_put(fd);

    fd_put(fd);
    free(d);

    if (result < 0) {
        im_dfs_set_errno(result);

        return -1;
    } else {
        return 0;
    }
}


#ifdef DFS_USING_WORKDIR
/*
 * this function is a POSIX compliant version, which will change working
 * directory.
 *
 * @param path the path name to be changed to.
 *
 * @return 0 on successful, -1 on failed.
 */
int chdir(const char *path)
{
    char *fullpath;
    size_t fullpath_len;
    DIR *d;

    if (path == NULL) {
        dfs_lock();
        IM_LOGI("%s", dfs_working_directory_get());
        dfs_unlock();

        return 0;
    }

    if (strlen(path) > DFS_PATH_MAX) {
        im_dfs_set_errno(-IM_ERR_NOT_DIRECTORY);

        return -1;
    }

    fullpath = dfs_normalize_path(NULL, path);
    if (fullpath == NULL) {
        im_dfs_set_errno(-IM_ERR_NOT_DIRECTORY);

        return -1; /* build path failed */
    }

    fullpath_len = strlen(fullpath);
    if (fullpath_len >= DFS_PATH_MAX) {
        free(fullpath);
        im_dfs_set_errno(-IM_ERR_NOT_DIRECTORY);

        return -1;
    }

    d = opendir(fullpath);
    if (d == NULL) {
        /* this is a not exist directory */
        free(fullpath);

        return -1;
    }

    /* close directory stream */
    closedir(d);

    dfs_lock();

    /* copy full path to working directory */
    dfs_working_directory_set(fullpath, fullpath_len);
    /* release normalize directory path name */
    free(fullpath);

    dfs_unlock();

    return 0;
}

#endif

/*
 * this function is a POSIX compliant version, which shall check the file named
 * by the pathname pointed to by the path argument for accessibility according
 * to the bit pattern contained in amode.
 *
 * @param path the specified file/dir path.
 * @param amode the value is either the bitwise-inclusive OR of the access
 * permissions to be checked (R_OK, W_OK, X_OK) or the existence test (F_OK).
 */
int access(const char *path, int amode)
{
    struct stat sb;

    (void)amode;

    if (stat(path, &sb) < 0) {
        return -1; /* already records error */
    }

    /* ignore R_OK,W_OK,X_OK condition */
    return 0;
}

/*
 * this function is a POSIX compliant version, which will return current
 * working directory.
 *
 * @param buf the returned current directory.
 * @param size the buffer size.
 *
 * @return the returned current directory.
 */
char *getcwd(char *buf, size_t size)
{
#ifdef DFS_USING_WORKDIR
    size_t path_len;

    if ((buf == NULL) || (size == 0U)) {
        im_dfs_set_errno(-IM_ERR_INVALID_PARAM);
        return NULL;
    }

    dfs_lock();
    path_len = strlen(dfs_working_directory_get());
    if (path_len >= size) {
        dfs_unlock();
        im_dfs_set_errno(-IM_ERR_NO_MEMORY);
        return NULL;
    }

    memcpy(buf, dfs_working_directory_get(), path_len + 1U);
    dfs_unlock();
#else
    (void)buf;
    (void)size;
    IM_LOGE(NO_WORKING_DIR);
    im_dfs_set_errno(-IM_ERR_UNSUPPORTED);
    return NULL;
#endif

    return buf;
}

int isatty(int fd)
{
    if ((STDIN <= fd) && (fd <= STDERR)) {
        return 1;
    }

    im_dfs_set_errno(-IM_ERR_INVALID_PARAM);
    return 0;
}
