/**
 * @file skw6621_platform_compat.h
 * @brief Platform API compatibility layer.
 *
 */

#ifndef SKW6621_PLATFORM_COMPAT_H
#define SKW6621_PLATFORM_COMPAT_H

#include "im_config.h"
#include "im_log.h"

#include <os/mutex.h>
#include <os/thread.h>

#ifdef __cplusplus
extern "C" {
#endif

/* --------------------------------------------------------------------------
 *  Mutex (already compatible — just re-export from os/mutex.h)
 * -------------------------------------------------------------------------- */

/* DEFINE_MUTEX, os_mutex_lock, os_mutex_unlock are provided by os/mutex.h. */

/* --------------------------------------------------------------------------
 *  Sleep (already compatible — os_msleep is in os/thread.h)
 * -------------------------------------------------------------------------- */

/* os_msleep is provided by os/thread.h. */

#ifdef __cplusplus
}
#endif

#endif /* SKW6621_PLATFORM_COMPAT_H */
