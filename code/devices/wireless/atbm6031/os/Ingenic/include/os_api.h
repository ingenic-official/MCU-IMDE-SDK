/**
 * @file os_api.h
 * @brief ATBM OS helper macros — adapted for proj platform.
 */
#ifndef ATBM_OS_OSAPI_H
#define ATBM_OS_OSAPI_H

#include <stdlib.h>
#include "atbm_type.h"

#define __INLINE  inline

#define atbm_random()   rand()

#define rcu_read_lock()
#define rcu_read_unlock()

/*
 * Tick conversion — proj uses 1 ms tick by default (CONFIG_HZ = 1000).
 */
#define OS_TICK_RATE_MS   1U
#define OS_MS2TICK(_ms)   ((_ms) / OS_TICK_RATE_MS)
#define OS_TICK2MS(_tick) ((_tick) * OS_TICK_RATE_MS)

atbm_uint32 atbm_os_random(void);

#define ZEROSIZE  0U

#endif /* ATBM_OS_OSAPI_H */
