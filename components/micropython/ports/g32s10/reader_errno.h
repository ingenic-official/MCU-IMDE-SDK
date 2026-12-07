#ifndef MICROPY_INCLUDED_G32S10_READER_ERRNO_H
#define MICROPY_INCLUDED_G32S10_READER_ERRNO_H

#include <errno.h>
#include <dfs_device.h>
#include "py/mpconfig.h"
#include "py/mperrno.h"

/* Only py/reader.c uses this header. New DFS errno values are SDK error codes;
 * the upstream POSIX reader expects positive Python/POSIX errno values.
 */
static inline int micropython_reader_errno(void)
{
    int error = im_dfs_get_errno();
    if (error < 0) {
        error = -error;
    }
    switch (error) {
    case IM_ERR_INVALID_PARAM: return MP_EINVAL;
    case IM_ERR_NOT_READY: return MP_EAGAIN;
    case IM_ERR_TIMEOUT: return MP_ETIMEDOUT;
    case IM_ERR_BUSY: return MP_EBUSY;
    case IM_ERR_NO_MEMORY: return MP_ENOMEM;
    case IM_ERR_NOT_FOUND: return MP_ENOENT;
    case IM_ERR_ALREADY_EXISTS: return MP_EEXIST;
    case IM_ERR_UNSUPPORTED: return MP_EOPNOTSUPP;
    case IM_ERR_BAD_FILE: return MP_EBADF;
    case IM_ERR_NO_DEVICE: return MP_ENODEV;
    case IM_ERR_PERMISSION_DENIED: return MP_EACCES;
    case IM_ERR_CROSS_DEVICE: return MP_EXDEV;
    case IM_ERR_NOT_DIRECTORY: return MP_ENOTDIR;
    case IM_ERR_IS_DIRECTORY: return MP_EISDIR;
    case IM_ERR_NO_SPACE: return MP_ENOSPC;
    case IM_ERR_ILLEGAL_SEEK: return MP_ESPIPE;
    case IM_ERR_READ_ONLY: return MP_EROFS;
    default: return MP_EIO;
    }
}

#undef errno
#define errno (micropython_reader_errno())

#endif /* MICROPY_INCLUDED_G32S10_READER_ERRNO_H */
