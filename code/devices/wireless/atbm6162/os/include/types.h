/**
 * @file types.h
 * @brief Type aliases and POSIX errno values used by the ATBM vendor code.
 *
 * When JZ_FREERTOS is defined, atbm_ratectrl.h includes <types.h>.
 * This stub provides the typedefs and error codes expected by that code path.
 */
#ifndef ATBM_TYPES_H
#define ATBM_TYPES_H

#include "atbm_type.h"

/* Type aliases expected by ATBM rate-control code. */
typedef atbm_uint8  u8;
typedef atbm_uint16 u16;
typedef atbm_uint32 u32;
typedef atbm_int32  s32;
typedef atbm_int8   s8;
typedef atbm_int16  s16;
typedef atbm_uint64 u64;
typedef atbm_int64  s64;

/*
 * POSIX errno values used by ATBM vendor code.
 * The ATBM type system defines ATBM_EINVAL etc., but some vendor files
 * reference the raw POSIX names directly.
 */
#define ENOENT            ATBM_ENOENT
#define EINVAL            ATBM_EINVAL
#define EIO               ATBM_EIO
#define ENODEV            ATBM_ENODEV
#define ENOMEM            ATBM_ENOMEM
#define EBUSY             ATBM_EBUSY
#define ETIMEDOUT         ATBM_ETIMEDOUT
#define EAGAIN            ATBM_EAGAIN
#define EOPNOTSUPP        ATBM_EOPNOTSUPP
#define ENOTSUPP          ATBM_ENOTSUPP

#endif /* ATBM_TYPES_H */
