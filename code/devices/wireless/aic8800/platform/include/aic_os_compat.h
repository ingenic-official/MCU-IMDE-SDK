/**
 * @file aic_os_compat.h
 * @brief OS-level compatibility header for AIC8800 driver.
 *
 * Provides typedefs, macros, and include redirects
 *
 * Include this header before other AIC platform headers.
 *
 * Phase 4.4 — AIC8800 porting.
 */
#ifndef AIC_OS_COMPAT_H
#define AIC_OS_COMPAT_H

#include <stdint.h>
#include <stddef.h>
#include <stdbool.h>
#include <errno.h>
#include <string.h>
#include <stdlib.h>

#include "im_error.h"
#include "im_types.h"
#include "im_log.h"

#ifdef __cplusplus
extern "C" {
#endif

/* --------------------------------------------------------------------------
 *  Boolean types — ensure they exist regardless of C standard
 * -------------------------------------------------------------------------- */

#ifndef bool
#define bool  _Bool
#endif

#ifndef true
#define true  1
#endif

#ifndef false
#define false 0
#endif

/* --------------------------------------------------------------------------
 *  Inline keyword 
 *  Map to plain `inline`; the caller provides `static` separately.
 * -------------------------------------------------------------------------- */

#ifndef __INLINE
#define __INLINE  inline
#endif

/* --------------------------------------------------------------------------
 *  String utility — only map sprintf to snprintf if snprintf is available.
 *  Bare-metal newlib typically provides snprintf() as part of stdio.h.
 *  If not, define AIC_COMPAT_NO_SNPRINTF before including this header.
 * -------------------------------------------------------------------------- */

#if !defined(AIC_COMPAT_KEEP_SPRINTF) && !defined(AIC_COMPAT_NO_SNPRINTF)
#include <stdio.h>
#ifdef sprintf
#undef sprintf
#endif
#define sprintf(buf, fmt, ...) \
    snprintf((buf), (size_t)(-1), (fmt), ##__VA_ARGS__)
#endif

/* --------------------------------------------------------------------------
 *  RTOS tick type — must match the FreeRTOS port's TickType_t width
 * -------------------------------------------------------------------------- */

typedef uint32_t rtos_tick_type;

/* --------------------------------------------------------------------------
 *
 *  The AIC platform RTOS layer defines its own rtos_mutex (void *) and
 *  uses aicwf_rtos_mutex_*() wrappers.  These wrappers are implemented in
 *  rtos_freertos.c using FreeRTOS directly, so they do NOT need this
 *  mapping.
 * -------------------------------------------------------------------------- */

#ifndef RTOS_AL_H_  /* rtos_port.h not yet included */

#include <os/mutex.h>

#ifndef DEFINE_MUTEX
#define DEFINE_MUTEX(m)        struct mutex m = __MUTEX_INITIALIZER(m)
#endif
#ifndef DEFINE_MUTEX_RECURSIVE
#define DEFINE_MUTEX_RECURSIVE(m) struct mutex m = __MUTEX_RECURSIVE_INITIALIZER(m)
#endif

/*
 * The proj OS layer provides
 * the same names in os/mutex.h.  We forward-declare them here so they
 * resolve even when os/mutex.h isn't directly included.
 */
#ifndef os_mutex_lock
void os_mutex_lock(struct mutex *mutex);
#endif
#ifndef os_mutex_unlock
void os_mutex_unlock(struct mutex *mutex);
#endif

#endif /* RTOS_AL_H_ */

/* --------------------------------------------------------------------------
 *  Semaphore compatibility
 * -------------------------------------------------------------------------- */

#ifndef RTOS_AL_H_

#include <os/semaphore.h>

#ifndef DEFINE_SEMAPHORE
#define DEFINE_SEMAPHORE(name, val) semaphore_t name = __SEMAPHORE_INITIALIZER(name, val)
#endif

#endif /* RTOS_AL_H_ */

/* --------------------------------------------------------------------------
 *  Thread compatibility
 * -------------------------------------------------------------------------- */

#ifndef RTOS_AL_H_

#include <os/thread.h>

#endif /* RTOS_AL_H_ */

/* --------------------------------------------------------------------------
 *  FreeRTOS-to-proj OS type mappings
 *
 *  The AIC platform RTOS implementation (rtos_freertos.c) includes
 *  FreeRTOS headers directly.  When CONFIG_OS_BACKEND_FREERTOS=y, the
 *  proj build adds the FreeRTOS include paths automatically, so those
 *  includes resolve natively.  When building against the baremetal
 *  backend, these typedefs provide minimal stub types.
 * -------------------------------------------------------------------------- */

#if !defined(CONFIG_OS_BACKEND_FREERTOS) && !defined(FreeRTOS_H)

/* Stub FreeRTOS types for baremetal builds (WiFi generally needs an RTOS). */
typedef void * TaskHandle_t;
typedef void * QueueHandle_t;
typedef void * SemaphoreHandle_t;
typedef void * TimerHandle_t;
typedef void * EventGroupHandle_t;
typedef void * StaticSemaphore_t;
typedef void * StaticEventGroup_t;

typedef uint32_t TickType_t;
typedef uint32_t UBaseType_t;
typedef int32_t  BaseType_t;

#define pdFALSE  ((BaseType_t)0)
#define pdTRUE   ((BaseType_t)1)
#define pdPASS   (pdTRUE)
#define pdFAIL   (pdFALSE)

#define portMAX_DELAY  ((TickType_t)0xffffffffUL)

#endif /* !CONFIG_OS_BACKEND_FREERTOS && !FreeRTOS_H */

/* --------------------------------------------------------------------------
 *  Additional standard library mappings
 * -------------------------------------------------------------------------- */

#ifndef os_strcmp
#define os_strcmp(s1, s2)  strcmp((s1), (s2))
#endif
#ifndef os_strlen
#define os_strlen(s)       strlen(s)
#endif
#ifndef os_strcat
#define os_strcat(s1, s2)  strcat((s1), (s2))
#endif

/* --------------------------------------------------------------------------
 *  POSIX clock_gettime stub — AIC rtos_freertos.c uses clock_gettime() for
 *  seeding random numbers.  Bare-metal newlib provides struct timespec and
 *  CLOCK_REALTIME but does NOT provide clock_gettime().  Provide a stub.
 * -------------------------------------------------------------------------- */

#include <sys/types.h>

/*
 * struct timespec is provided by the toolchain's <sys/_timespec.h> which
 * is pulled in by <time.h> or <sys/types.h>.  Do NOT redefine it here.
 */

#ifndef _SYS__TIMESPEC_H_
/* Fallback in case the toolchain doesn't define timespec (shouldn't happen) */
#include <time.h>
#endif

#ifndef clock_gettime
#define clock_gettime(clk_id, tp) \
    do { \
        (void)(clk_id); \
        (tp)->tv_sec  = 0; \
        (tp)->tv_nsec = 0; \
    } while (0)
#endif

#ifdef __cplusplus
}
#endif

#endif /* AIC_OS_COMPAT_H */
