/**************************************************************************************************************
 * altobeam RTOS
 *
 * Copyright (c) 2018, altobeam.inc   All rights reserved.
 *
 *  The source code contains proprietary information of AltoBeam, and shall not be distributed, 
 *  copied, reproduced, or disclosed in whole or in part without prior written permission of AltoBeam.
*****************************************************************************************************************/

#ifndef _ATBM_BLE_ADAPT_H_
#define _ATBM_BLE_ADAPT_H_

/* The platform's common types already provide s8 as plain char. */
// typedef signed char s8;

typedef unsigned char u8;

typedef signed short s16;

typedef unsigned short u16;

typedef signed int s32;

typedef unsigned int u32;

typedef signed long long s64;

typedef unsigned long long u64;

#if 0
typedef signed char int8_t;
typedef unsigned char uint8_t;
typedef signed short int16_t;
typedef unsigned short uint16_t;
typedef signed long int32_t;
typedef unsigned long uint32_t;
typedef signed long long int64_t;
typedef unsigned long long uint64_t;
#endif

#ifndef __INLINE
#define __INLINE inline
#endif

#ifndef bool
typedef int bool;
#define true 1
#define false 0
#endif

#define INT_MAX		((int)(~0U>>1))
#define INT_MIN		(-INT_MAX - 1)
#define UINT_MAX	(~0U)
#define LONG_MAX	((long)(~0UL>>1))
#define LONG_MIN	(-LONG_MAX - 1)

#ifndef min
#define min(a,b)            (((a) < (b)) ? (a) : (b))
#endif
#ifndef max
#define max(a,b)            (((a) > (b)) ? (a) : (b))
#endif


enum BLE_THREAD_PRIO
{
	BLE_TASK_PRIO = 5,
	BLE_AT_PRIO,
	BLE_APP_PRIO,
};

#include "atbm_type.h"

/*
 * Only the vendor OS abstractions the NimBLE port needs.  atbm_sysops.h would
 * pull the whole Wi-Fi stack (including the SDIO/MSC headers, which include
 * the proj os/os.h); the NimBLE host is compiled with its own os/os.h earlier
 * on the include path, so keep that chain out of the BLE build.
 */
void os_enter_critical(void);
void os_exit_critical(void);

/* Same mapping as atbm_os_spinlock.h.  That header includes os/os.h, which in
 * this chain resolves to NimBLE's copy before nimble_npl_os.h has defined
 * struct ble_npl_event, so os_mbuf.h would see an incomplete type.  The NimBLE
 * port only needs these two macros from it. */
#define atbm_disable_irq()                 (os_enter_critical(), 1)
#define atbm_enable_irq(saved)             ((void)(saved), os_exit_critical())

#include <errno.h>

#include "atbm_os_debug.h"
#include "atbm_os_mem.h"
#include "atbm_os_msgQ.h"
#include "atbm_os_mutex.h"
#include "atbm_os_timer.h"
#include "atbm_os_thread.h"

#endif /*_ATBM_BLE_ADAPT_H_*/
