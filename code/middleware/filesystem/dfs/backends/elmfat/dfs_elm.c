#include "ffconf.h"
#include "ff.h"
#include "diskio.h"
#include "im_check.h"
#include "im_log.h"
#include <stdio.h>
#include <string.h>
#include <time.h>

/* ELM FatFs provide a DIR struct */
#define HAVE_DIR_STRUCTURE

#include <dfs_fs.h>
#include <dfs_file.h>

/*
 * FatFs calls disk_*() with only a volume index. This table maps each FatFs
 * volume to the DFS block device mounted on it. Entries are written during
 * dfs_elm_mount(), dfs_elm_unmount(), and the temporary mkfs path, then read
 * by the FatFs disk I/O callbacks. This backend does not add a separate lock
 * around disk[]; callers must not run FatFs mount, unmount, or mkfs paths
 * concurrently for the same backend. After a volume is mounted, the entry
 * remains stable until unmount.
 */
static device_t disk[FF_VOLUMES] = {0};
static FATFS fat_pool[FF_VOLUMES];
static uint8_t fat_pool_used[FF_VOLUMES];

static FATFS *elm_fat_acquire(int index)
{
    if ((index < 0) || (index >= FF_VOLUMES))
        return NULL;
    if (fat_pool_used[index] != 0U)
        return NULL;

    memset(&fat_pool[index], 0, sizeof(fat_pool[index]));
    fat_pool_used[index] = 1U;
    return &fat_pool[index];
}

static void elm_fat_release(FATFS *fat)
{
    int index;

    if (fat == NULL)
        return;

    for (index = 0; index < FF_VOLUMES; index++) {
        if (&fat_pool[index] == fat) {
            memset(&fat_pool[index], 0, sizeof(fat_pool[index]));
            fat_pool_used[index] = 0U;
            return;
        }
    }
}

static device_t disk_get_device(BYTE drv)
{
    if (drv >= FF_VOLUMES) {
        return NULL;
    }

    return disk[drv];
}

static DRESULT disk_get_geometry(device_t device,
                                 struct device_blk_geometry *geometry)
{
    if ((device == NULL) || (geometry == NULL)) {
        return RES_PARERR;
    }

    memset(geometry, 0, sizeof(*geometry));
    if (device_control(device, IM_DEVICE_CTRL_BLK_GETGEOME, geometry) != IM_OK) {
        return RES_ERROR;
    }

    return RES_OK;
}

static int elm_result_to_dfs(FRESULT result)
{
    int status = IM_OK;

    switch (result) {
    case FR_OK:
        break;

    case FR_NO_FILE:
    case FR_NO_PATH:
    case FR_NO_FILESYSTEM:
        status = -IM_ERR_NOT_FOUND;
        break;

    case FR_INVALID_NAME:
        status = -IM_ERR_INVALID_PARAM;
        break;

    case FR_EXIST:
    case FR_INVALID_OBJECT:
        status = -IM_ERR_ALREADY_EXISTS;
        break;

    case FR_DISK_ERR:
    case FR_NOT_READY:
    case FR_INT_ERR:
        status = -IM_ERR_IO;
        break;

    case FR_WRITE_PROTECTED:
    case FR_DENIED:
        status = -IM_ERR_READ_ONLY;
        break;

    case FR_MKFS_ABORTED:
        status = -IM_ERR_INVALID_PARAM;
        break;

    default:
        status = -IM_ERR_UNKNOWN;
        break;
    }

    return status;
}

/* results:
 *  -1, no space to install fatfs driver
 *  >= 0, there is an space to install fatfs driver
 */
static int get_disk(device_t id)
{
    int index;

    for (index = 0; index < FF_VOLUMES; index++) {
        if (disk[index] == id) {
            return index;
        }
    }

    return -1;
}

#if FF_VOLUMES > 1
extern int elm_get_vol(FATFS *fat);
#endif

static int elm_build_drive_path(struct dfs_filesystem *fs,
                                const char *path,
                                char **drive_path_out)
{
    IM_INTERNAL_CHECK_RETURN(IM_CHECK_SCOPE_INTERNAL, path != NULL,
                             -IM_ERR_INVALID_PARAM);
    IM_INTERNAL_CHECK_RETURN(IM_CHECK_SCOPE_INTERNAL, drive_path_out != NULL,
                             -IM_ERR_INVALID_PARAM);

    *drive_path_out = NULL;

#if FF_VOLUMES > 1
    {
        char *drive_path;
        size_t drive_path_size;
        int vol;
        int ret;

        IM_INTERNAL_CHECK_RETURN(IM_CHECK_SCOPE_INTERNAL, fs != NULL,
                                 -IM_ERR_INVALID_PARAM);

        vol = elm_get_vol((FATFS *)fs->data);
        if (vol < 0) {
            return -IM_ERR_NOT_FOUND;
        }

        drive_path_size = strlen(path) + 4U;
        drive_path = malloc(drive_path_size);
        if (drive_path == NULL) {
            return -IM_ERR_NO_MEMORY;
        }

        ret = snprintf(drive_path, drive_path_size, "%d:%s", vol, path);
        if ((ret < 0) || ((size_t)ret >= drive_path_size)) {
            free(drive_path);
            return -IM_ERR_INVALID_PARAM;
        }

        *drive_path_out = drive_path;
    }
#else
    (void)fs;
    *drive_path_out = (char *)path;
#endif

    return IM_OK;
}

static void elm_release_drive_path(char *drive_path)
{
#if FF_VOLUMES > 1
    free(drive_path);
#else
    (void)drive_path;
#endif
}

int dfs_elm_mount(struct dfs_filesystem *fs, unsigned long rwflag, const void *data)
{
    FATFS *fat;
    DIR dir;
    FRESULT result;
    int index;
    int ret;
    struct device_blk_geometry geometry;
    char logic_nbr[3] = {'0', ':', '\0'};
    char drive[8];

    (void)rwflag;
    (void)data;
    fat = NULL;

    /* get an empty position */
    index = get_disk(NULL);
    if (index == -1) {
        return -IM_ERR_NOT_FOUND;
    }
    logic_nbr[0] = '0' + index;

    /* save device */
    disk[index] = fs->dev_id;
    /* check sector size */
    memset(&geometry, 0, sizeof(geometry));
    ret = device_control(fs->dev_id, IM_DEVICE_CTRL_BLK_GETGEOME, &geometry);
    if (ret == IM_OK) {
        if (geometry.bytes_per_sector > FF_MAX_SS) {
            IM_LOGE("the sector size of device is greater than the sector size of FAT");
            ret = -IM_ERR_INVALID_PARAM;
            goto __err_disk;
        }
    }

    fat = elm_fat_acquire(index);
    if (fat == NULL) {
        ret = -IM_ERR_BUSY;
        goto __err_disk;
    }

    /* mount fatfs, always 0 logic driver */
    result = f_mount(fat, (const TCHAR *)logic_nbr, 1);
    if (result != FR_OK) {
        ret = elm_result_to_dfs(result);
        goto __err_mount;
    }

    snprintf(drive, sizeof(drive), "%d:/", index);
    memset(&dir, 0, sizeof(dir));

    /* open the root directory to test whether the fatfs is valid */
    result = f_opendir(&dir, drive);
    if (result != FR_OK) {
        ret = elm_result_to_dfs(result);
        goto __err_mount;
    }

    /* mount succeed! */
    fs->data = fat;
    f_closedir(&dir);
    return 0;

__err_mount:
    f_mount(NULL, (const TCHAR *)logic_nbr, 1);
    elm_fat_release(fat);
__err_disk:
    fs->data = NULL;
    disk[index] = NULL;
    return ret;
}

int dfs_elm_unmount(struct dfs_filesystem *fs)
{
    FATFS *fat;
    FRESULT result;
    int  index;
    char logic_nbr[3] = {'0', ':', '\0'};

    fat = (FATFS *)fs->data;

    IM_INTERNAL_CHECK_RETURN(IM_CHECK_SCOPE_INTERNAL, fat != NULL,
                             -IM_ERR_INVALID_PARAM);

    /* find the device index and then umount it */
    index = get_disk(fs->dev_id);
    if (index == -1) { /* not found */
        return -IM_ERR_NOT_FOUND;
    }

    logic_nbr[0] = '0' + index;
    result = f_mount(NULL, logic_nbr, (BYTE)0);
    if (result != FR_OK) {
        return elm_result_to_dfs(result);
    }

    fs->data = NULL;
    disk[index] = NULL;
    elm_fat_release(fat);

    return IM_OK;
}

int dfs_elm_mkfs(device_t dev_id)
{
#define FSM_STATUS_USE_TEMP_DRIVER 0x01
#define FSM_STATUS_DEVICE_OPENED   0x02
#define FSM_STATUS_FAT_MOUNTED     0x04
    FATFS *fat = NULL;
    BYTE *work;
    int flag;
    FRESULT result;
    int index;
    int ret;
    char logic_nbr[3] = {'0', ':', '\0'};

    work = malloc(FF_MAX_SS);
    if (NULL == work) {
        return -IM_ERR_NO_MEMORY;
    }

    if (dev_id == NULL) {
        free(work); /* release memory */
        return -IM_ERR_INVALID_PARAM;
    }

    /* if the device is already mounted, then just do mkfs to the drv,
     * while if it is not mounted yet, then find an empty drive to do mkfs
     */

    flag = 0;
    index = get_disk(dev_id);
    if (index == -1) {
        /* not found the device id */
        index = get_disk(NULL);
        if (index == -1) {
            /* no space to store an temp driver */
            IM_LOGE("there is no space to do mkfs");
            free(work); /* release memory */
            return -IM_ERR_NO_SPACE;
        } else {
            fat = elm_fat_acquire(index);
            if (fat == NULL) {
                free(work); /* release memory */
                return -IM_ERR_BUSY;
            }

            flag = FSM_STATUS_USE_TEMP_DRIVER;

            disk[index] = dev_id;
            /* try to open device */
            ret = device_open(dev_id, IM_DEVICE_OFLAG_RDWR);
            if (ret != IM_OK) {
                disk[index] = NULL;
                elm_fat_release(fat);
                free(work); /* release memory */
                return (ret > 0) ? -ret : ret;
            }
            flag |= FSM_STATUS_DEVICE_OPENED;

            /* just fill the FatFs[vol] in ff.c, or mkfs will fail!
             * consider this condition: you just umount the elm fat,
             * then the space in FatFs[index] is released, and now do mkfs
             * on the disk, you will get a failure. so we need f_mount here,
             * just fill the FatFS[index] in elm fatfs to make mkfs work.
             */
            logic_nbr[0] = '0' + index;
            result = f_mount(fat, logic_nbr, 0);
            if (result != FR_OK) {
                device_close(dev_id);
                disk[index] = NULL;
                elm_fat_release(fat);
                free(work); /* release memory */
                return elm_result_to_dfs(result);
            }
            flag |= FSM_STATUS_FAT_MOUNTED;
        }
    } else {
        logic_nbr[0] = '0' + index;
    }

    /* [IN] Logical drive number */
    /* [IN] Format options */
    /* [IN] Size of the allocation unit */
    /* [-]  Working buffer */
    /* [IN] Size of working buffer */
    MKFS_PARM opt;
    memset(&opt, 0x00, sizeof(opt));
    opt.fmt = FM_ANY | FM_SFD;
    opt.n_root = FF_MAX_SS / 32;
    if (opt.n_root < 512) {
        opt.n_root = 512;
    }

    result = f_mkfs(logic_nbr, &opt, work, FF_MAX_SS);
    free(work);
    work = NULL;

    /* check flag status, we need clear the temp driver stored in disk[] */
    if (flag & FSM_STATUS_USE_TEMP_DRIVER) {
        if (flag & FSM_STATUS_FAT_MOUNTED) {
            f_mount(NULL, logic_nbr, (BYTE)index);
        }
        elm_fat_release(fat);
        disk[index] = NULL;
        /* close device */
        if (flag & FSM_STATUS_DEVICE_OPENED) {
            device_close(dev_id);
        }
    }

    if (result != FR_OK) {
        IM_LOGE("format error");
        return elm_result_to_dfs(result);
    }

    return IM_OK;
}

int dfs_elm_statfs(struct dfs_filesystem *fs, struct statfs *buf)
{
    FATFS *f;
    FRESULT res;
    char driver[4];
    DWORD fre_clust, fre_sect, tot_sect;

    IM_INTERNAL_CHECK_RETURN(IM_CHECK_SCOPE_INTERNAL, fs != NULL,
                             -IM_ERR_INVALID_PARAM);
    IM_INTERNAL_CHECK_RETURN(IM_CHECK_SCOPE_INTERNAL, buf != NULL,
                             -IM_ERR_INVALID_PARAM);

    f = (FATFS *)fs->data;

    snprintf(driver, sizeof(driver), "%d:", f->pdrv);
    res = f_getfree(driver, &fre_clust, &f);
    if (res) {
        return elm_result_to_dfs(res);
    }

    /* Get total sectors and free sectors */
    tot_sect = (f->n_fatent - 2) * f->csize;
    fre_sect = fre_clust * f->csize;

    buf->f_bfree = fre_sect;
    buf->f_blocks = tot_sect;
#if FF_MAX_SS != 512
    buf->f_bsize = f->ssize;
#else
    buf->f_bsize = 512;
#endif

    return 0;
}

int dfs_elm_open(struct dfs_fd *file)
{
    FIL *fd;
    BYTE mode;
    FRESULT result;
    char *drivers_fn;
    struct dfs_filesystem *fs = (struct dfs_filesystem *)file->data;
    int ret;

    if (fs == NULL) {
        return -IM_ERR_INVALID_PARAM;
    }

    ret = elm_build_drive_path(fs, file->path, &drivers_fn);
    if (ret < 0) {
        return ret;
    }

    if (file->flags & O_DIRECTORY) {
        DIR *dir;

        if (file->flags & O_CREAT) {
            result = f_mkdir(drivers_fn);
            if (result != FR_OK) {
                elm_release_drive_path(drivers_fn);
                return elm_result_to_dfs(result);
            }
        }

        /* open directory */
        dir = (DIR *)malloc(sizeof(DIR));
        if (dir == NULL) {
            elm_release_drive_path(drivers_fn);
            return -IM_ERR_NO_MEMORY;
        }

        result = f_opendir(dir, drivers_fn);
        elm_release_drive_path(drivers_fn);
        if (result != FR_OK) {
            free(dir);
            return elm_result_to_dfs(result);
        }

        file->data = dir;
        return IM_OK;
    } else {
        mode = FA_READ;

        if (file->flags & O_WRONLY) {
            mode |= FA_WRITE;
        }
        if ((file->flags & O_ACCMODE) & O_RDWR) {
            mode |= FA_WRITE;
        }
        /* Opens the file, if it is existing. If not, a new file is created. */
        if (file->flags & O_CREAT) {
            mode |= FA_OPEN_ALWAYS;
        }
        /* Creates a new file. If the file is existing, it is truncated and overwritten. */
        if (file->flags & O_TRUNC) {
            mode |= FA_CREATE_ALWAYS;
        }
        /* Creates a new file. The function fails if the file is already existing. */
        if (file->flags & O_EXCL) {
            mode |= FA_CREATE_NEW;
        }

        /* allocate a fd */
        fd = (FIL *)malloc(sizeof(FIL));
        if (fd == NULL) {
            elm_release_drive_path(drivers_fn);
            return -IM_ERR_NO_MEMORY;
        }

        result = f_open(fd, drivers_fn, mode);
        elm_release_drive_path(drivers_fn);
        if (result == FR_OK) {
            file->pos  = fd->fptr;
            file->size = f_size(fd);
            file->data = fd;

            if (file->flags & O_APPEND) {
                /* seek to the end of file */
                f_lseek(fd, f_size(fd));
                file->pos = fd->fptr;
            }
        } else {
            /* open failed, return */
            free(fd);
            return elm_result_to_dfs(result);
        }
    }

    return IM_OK;
}

int dfs_elm_close(struct dfs_fd *file)
{
    FRESULT result;

    result = FR_OK;
    if (file->type == FT_DIRECTORY) {
        DIR *dir;

        dir = (DIR *)(file->data);
        IM_INTERNAL_CHECK_RETURN(IM_CHECK_SCOPE_INTERNAL, dir != NULL,
                                 -IM_ERR_INVALID_PARAM);

        result = f_closedir(dir);
        free(dir);
        file->data = NULL;
    } else if (file->type == FT_REGULAR) {
        FIL *fd;

        fd = (FIL *)(file->data);
        IM_INTERNAL_CHECK_RETURN(IM_CHECK_SCOPE_INTERNAL, fd != NULL,
                                 -IM_ERR_INVALID_PARAM);

        result = f_close(fd);
        free(fd);
        file->data = NULL;
    }

    return elm_result_to_dfs(result);
}

int dfs_elm_ioctl(struct dfs_fd *file, int cmd, void *args)
{
    (void)file;
    (void)cmd;
    (void)args;

    return -IM_ERR_UNSUPPORTED;
}

int dfs_elm_read(struct dfs_fd *file, void *buf, size_t len)
{
    FIL *fd;
    FRESULT result;
    UINT byte_read;

    if (file->type == FT_DIRECTORY) {
        return -IM_ERR_IS_DIRECTORY;
    }

    fd = (FIL *)(file->data);
    IM_INTERNAL_CHECK_RETURN(IM_CHECK_SCOPE_INTERNAL, fd != NULL,
                             -IM_ERR_INVALID_PARAM);

    result = f_read(fd, buf, len, &byte_read);
    /* update position */
    file->pos  = fd->fptr;
    if (result == FR_OK) {
        return byte_read;
    }

    return elm_result_to_dfs(result);
}

int dfs_elm_write(struct dfs_fd *file, const void *buf, size_t len)
{
    FIL *fd;
    FRESULT result;
    UINT byte_write;

    if (file->type == FT_DIRECTORY) {
        return -IM_ERR_IS_DIRECTORY;
    }

    fd = (FIL *)(file->data);
    IM_INTERNAL_CHECK_RETURN(IM_CHECK_SCOPE_INTERNAL, fd != NULL,
                             -IM_ERR_INVALID_PARAM);

    result = f_write(fd, buf, len, &byte_write);
    /* update position and file size */
    file->pos  = fd->fptr;
    file->size = f_size(fd);
    if (result == FR_OK) {
        return byte_write;
    }

    return elm_result_to_dfs(result);
}

int dfs_elm_flush(struct dfs_fd *file)
{
    FIL *fd;
    FRESULT result;

    fd = (FIL *)(file->data);
    IM_INTERNAL_CHECK_RETURN(IM_CHECK_SCOPE_INTERNAL, fd != NULL,
                             -IM_ERR_INVALID_PARAM);

    result = f_sync(fd);
    return elm_result_to_dfs(result);
}

int dfs_elm_lseek(struct dfs_fd *file, off_t offset)
{
    FRESULT result = FR_OK;
    if (file->type == FT_REGULAR) {
        FIL *fd;

        /* regular file type */
        fd = (FIL *)(file->data);
        IM_INTERNAL_CHECK_RETURN(IM_CHECK_SCOPE_INTERNAL, fd != NULL,
                                 -IM_ERR_INVALID_PARAM);

        result = f_lseek(fd, offset);
        if (result == FR_OK) {
            /* return current position */
            file->pos = fd->fptr;
            return fd->fptr;
        }
    } else if (file->type == FT_DIRECTORY) {
        /* which is a directory */
        DIR *dir;

        dir = (DIR *)(file->data);
        IM_INTERNAL_CHECK_RETURN(IM_CHECK_SCOPE_INTERNAL, dir != NULL,
                                 -IM_ERR_INVALID_PARAM);

        result = f_seekdir(dir, offset / sizeof(struct dirent));
        if (result == FR_OK) {
            /* update file position */
            file->pos = offset;
            return file->pos;
        }
    }

    return elm_result_to_dfs(result);
}

int dfs_elm_getdents(struct dfs_fd *file, struct dirent *dirp, uint32_t count)
{
    DIR *dir;
    FILINFO fno;
    FRESULT result;
    uint32_t index;
    struct dirent *d;

    dir = (DIR *)(file->data);
    IM_INTERNAL_CHECK_RETURN(IM_CHECK_SCOPE_INTERNAL, dir != NULL,
                             -IM_ERR_INVALID_PARAM);

    /* make integer count */
    count = (count / sizeof(struct dirent)) * sizeof(struct dirent);
    if (count == 0) {
        return -IM_ERR_INVALID_PARAM;
    }

    index = 0;
    for (;;) {
        char *fn;

        d = dirp + index;

        result = f_readdir(dir, &fno);
        if ((result != FR_OK) || (fno.fname[0] == 0)) {
            break;
        }

#if FF_USE_LFN
        fn = *fno.fname ? fno.fname : fno.altname;
#else
        fn = fno.fname;
#endif

        d->d_type = DT_UNKNOWN;
        if (fno.fattrib & AM_DIR) {
            d->d_type = DT_DIR;
        } else {
            d->d_type = DT_REG;
        }

        d->d_namlen = (uint8_t)strlen(fn);
        d->d_reclen = (uint16_t)sizeof(struct dirent);
        strncpy(d->d_name, fn, strlen(fn) + 1);

        index++;
        if ((index * sizeof(struct dirent)) >= count) {
            break;
        }
    }

    if (index == 0) {
        return elm_result_to_dfs(result);
    }

    file->pos += index * sizeof(struct dirent);

    return index * sizeof(struct dirent);
}

int dfs_elm_unlink(struct dfs_filesystem *fs, const char *path)
{
    FRESULT result;
    char *drivers_fn;
    int ret;

    ret = elm_build_drive_path(fs, path, &drivers_fn);
    if (ret < 0) {
        return ret;
    }

    result = f_unlink(drivers_fn);
    elm_release_drive_path(drivers_fn);
    return elm_result_to_dfs(result);
}

int dfs_elm_rename(struct dfs_filesystem *fs, const char *oldpath, const char *newpath)
{
    FRESULT result;
    char *drivers_oldfn;
    char *drivers_newfn;
    int ret;

    ret = elm_build_drive_path(fs, oldpath, &drivers_oldfn);
    if (ret < 0) {
        return ret;
    }

    ret = elm_build_drive_path(fs, newpath, &drivers_newfn);
    if (ret < 0) {
        elm_release_drive_path(drivers_oldfn);
        return ret;
    }

    result = f_rename(drivers_oldfn, drivers_newfn);
    elm_release_drive_path(drivers_oldfn);
    elm_release_drive_path(drivers_newfn);
    return elm_result_to_dfs(result);
}

int dfs_elm_stat(struct dfs_filesystem *fs, const char *path, struct stat *st)
{
    FILINFO file_info;
    FRESULT result;
    char *drivers_fn;
    int ret;

    ret = elm_build_drive_path(fs, path, &drivers_fn);
    if (ret < 0) {
        return ret;
    }

    result = f_stat(drivers_fn, &file_info);
    elm_release_drive_path(drivers_fn);
    if (result == FR_OK) {
        /* convert to dfs stat structure */
        st->st_dev = 0;

        st->st_mode = S_IFREG | S_IRUSR | S_IRGRP | S_IROTH |
                      S_IWUSR | S_IWGRP | S_IWOTH;
        if (file_info.fattrib & AM_DIR) {
            st->st_mode &= ~S_IFREG;
            st->st_mode |= S_IFDIR | S_IXUSR | S_IXGRP | S_IXOTH;
        }
        if (file_info.fattrib & AM_RDO) {
            st->st_mode &= ~(S_IWUSR | S_IWGRP | S_IWOTH);
        }

        st->st_size  = file_info.fsize;

        /* get st_mtime. */
        {
            struct tm tm_file;
            int year, mon, day, hour, min, sec;
            WORD tmp;

            tmp = file_info.fdate;
            day = tmp & 0x1F;           /* bit[4:0] Day(1..31) */
            tmp >>= 5;
            mon = tmp & 0x0F;           /* bit[8:5] Month(1..12) */
            tmp >>= 4;
            year = (tmp & 0x7F) + 1980; /* bit[15:9] Year origin from 1980(0..127) */

            tmp = file_info.ftime;
            sec = (tmp & 0x1F) * 2;     /* bit[4:0] Second/2(0..29) */
            tmp >>= 5;
            min = tmp & 0x3F;           /* bit[10:5] Minute(0..59) */
            tmp >>= 6;
            hour = tmp & 0x1F;          /* bit[15:11] Hour(0..23) */

            memset(&tm_file, 0, sizeof(tm_file));
            tm_file.tm_year = year - 1900; /* Years since 1900 */
            tm_file.tm_mon  = mon - 1;     /* Months *since* january: 0-11 */
            tm_file.tm_mday = day;         /* Day of the month: 1-31 */
            tm_file.tm_hour = hour;        /* Hours since midnight: 0-23 */
            tm_file.tm_min  = min;         /* Minutes: 0-59 */
            tm_file.tm_sec  = sec;         /* Seconds: 0-59 */

            //st->st_mtime = mktime(&tm_file);
            st->st_mtime = 0;   /* for debug */
        } /* get st_mtime. */
    }

    return elm_result_to_dfs(result);
}

static const struct dfs_file_ops dfs_elm_fops =
{
    dfs_elm_open,
    dfs_elm_close,
    dfs_elm_ioctl,
    dfs_elm_read,
    dfs_elm_write,
    dfs_elm_flush,
    dfs_elm_lseek,
    dfs_elm_getdents,
    NULL, /* poll interface */
};

static const struct dfs_filesystem_ops dfs_elm =
{
    "elm",
    DFS_FS_FLAG_DEFAULT,
    &dfs_elm_fops,

    dfs_elm_mount,
    dfs_elm_unmount,
    dfs_elm_mkfs,
    dfs_elm_statfs,

    dfs_elm_unlink,
    dfs_elm_stat,
    dfs_elm_rename,
};

int elm_init(void)
{
    /* register fatfs file system */
    return dfs_register(&dfs_elm);
}

/*
 * Device Interface for ELM FatFs
 */
/* Initialize a Drive */
DSTATUS disk_initialize(BYTE drv)
{
    if (drv >= FF_VOLUMES) {
        return STA_NOINIT;
    }

    return 0;
}

/* Return Disk Status */
DSTATUS disk_status(BYTE drv)
{
    if (disk_get_device(drv) == NULL) {
        return STA_NOINIT;
    }

    return 0;
}

/* Read Sector(s) */
DRESULT disk_read(BYTE drv, BYTE *buff, DWORD sector, UINT count)
{
    error_code_t ret;
    uint32_t read_count;
    device_t device;

    if ((buff == NULL) && (count != 0U)) {
        return RES_PARERR;
    }
    if (count == 0U) {
        return RES_OK;
    }

    device = disk_get_device(drv);
    if (device == NULL) {
        return RES_NOTRDY;
    }

    ret = device_read(device, sector, buff, count, &read_count);
    if ((ret == IM_OK) && (read_count == count)) {
        return RES_OK;
    }

    return RES_ERROR;
}

/* Write Sector(s) */
DRESULT disk_write(BYTE drv, const BYTE *buff, DWORD sector, UINT count)
{
    error_code_t ret;
    uint32_t write_count;
    device_t device;

    if ((buff == NULL) && (count != 0U)) {
        return RES_PARERR;
    }
    if (count == 0U) {
        return RES_OK;
    }

    device = disk_get_device(drv);
    if (device == NULL) {
        return RES_NOTRDY;
    }

    ret = device_write(device, sector, buff, count, &write_count);
    if ((ret == IM_OK) && (write_count == count)) {
        return RES_OK;
    }

    return RES_ERROR;
}

/* Miscellaneous Functions */
DRESULT disk_ioctl(BYTE drv, BYTE ctrl, void *buff)
{
    device_t device;

    device = disk_get_device(drv);
    if (device == NULL) {
        return RES_NOTRDY;
    }

    if (ctrl == GET_SECTOR_COUNT) {
        struct device_blk_geometry geometry;

        if (buff == NULL) {
            return RES_PARERR;
        }

        if (disk_get_geometry(device, &geometry) != RES_OK) {
            return RES_ERROR;
        }

        *(DWORD *)buff = geometry.sector_count;
        if (geometry.sector_count == 0) {
            return RES_ERROR;
        }
    } else if (ctrl == GET_SECTOR_SIZE) {
        struct device_blk_geometry geometry;

        if (buff == NULL) {
            return RES_PARERR;
        }

        if (disk_get_geometry(device, &geometry) != RES_OK) {
            return RES_ERROR;
        }

        if (geometry.bytes_per_sector == 0U) {
            return RES_ERROR;
        }

        *(WORD *)buff = (WORD)(geometry.bytes_per_sector);
    } else if (ctrl == GET_BLOCK_SIZE) {
        struct device_blk_geometry geometry;

        /* Get erase block size in unit of sectors (DWORD). */
        if (buff == NULL) {
            return RES_PARERR;
        }

        if (disk_get_geometry(device, &geometry) != RES_OK) {
            return RES_ERROR;
        }
        if ((geometry.block_size == 0U) ||
            (geometry.bytes_per_sector == 0U)) {
            return RES_ERROR;
        }

        *(DWORD *)buff = geometry.block_size / geometry.bytes_per_sector;
        if (*(DWORD *)buff == 0U) {
            return RES_ERROR;
        }
    } else if (ctrl == CTRL_SYNC) {
        if (device_control(device, IM_DEVICE_CTRL_BLK_SYNC, NULL) != IM_OK) {
            return RES_ERROR;
        }
    } else if (ctrl == CTRL_TRIM) {
        if (buff == NULL) {
            return RES_PARERR;
        }

        if (device_control(device, IM_DEVICE_CTRL_BLK_ERASE, buff) != IM_OK) {
            return RES_ERROR;
        }
    } else {
        return RES_PARERR;
    }

    return RES_OK;
}

DWORD get_fattime(void)
{
    DWORD fat_time = 0;

#ifdef _USING_LIBC
    time_t now;
    struct tm *p_tm;
    struct tm tm_now;

    /* get current time */
    now = time(NULL);

    /* lock scheduler. */
    os_enter_critical();
    /* converts calendar time time into local time. */
    p_tm = localtime(&now);
    /* copy the statically located variable */
    memcpy(&tm_now, p_tm, sizeof(struct tm));
    /* unlock scheduler. */
    os_exit_critical();

    fat_time = (DWORD)(tm_now.tm_year - 80) << 25 |
               (DWORD)(tm_now.tm_mon + 1)   << 21 |
               (DWORD)tm_now.tm_mday        << 16 |
               (DWORD)tm_now.tm_hour        << 11 |
               (DWORD)tm_now.tm_min         <<  5 |
               (DWORD)tm_now.tm_sec / 2 ;
#endif /* _USING_LIBC  */

    return fat_time;
}

#if FF_FS_REENTRANT
int ff_cre_syncobj(BYTE drv, FF_SYNC_t *m)
{
    mutex_t *mutex;

    (void)drv;

    mutex = calloc(1, sizeof(mutex_t));
    if (mutex != NULL) {
        os_mutex_init(mutex);
        *m = mutex;

        return TRUE;
    }

    return FALSE;
}

int ff_del_syncobj(FF_SYNC_t m)
{
    if (m != NULL) {
        while (os_mutex_is_locked(m)) {
            os_thread_yield();
        }

        os_mutex_uninit(m);
        free(m);
    }

    return TRUE;
}

int ff_req_grant(FF_SYNC_t m)
{
    if (m != NULL) {
        os_mutex_lock(m);
    }

    return TRUE;
}

void ff_rel_grant(FF_SYNC_t m)
{
    if (m != NULL) {
        os_mutex_unlock(m);
    }
}

#endif

/* Memory functions */
#if FF_USE_LFN == 3
/* Allocate memory block */
void *ff_memalloc(UINT size)
{
    return malloc(size);
}

/* Free memory block */
void ff_memfree(void *mem)
{
    free(mem);
}
#endif /* _USE_LFN == 3 */
