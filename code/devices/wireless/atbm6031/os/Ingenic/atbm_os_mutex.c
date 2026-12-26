/**
 * @file atbm_os_mutex.c
 * @brief ATBM mutex/semaphore — adapted for proj os/mutex.h and os/semaphore.h.
 */
#include "atbm_os_mutex.h"
#include "atbm_os_debug.h"

/* --------------------------------------------------------------------------
 *  Semaphore / wait event (semaphore_def is always defined)
 * -------------------------------------------------------------------------- */

void atbm_os_init_waitevent(atbm_os_wait_queue_head_t *pulSem)
{
    os_semaphore_init(pulSem, 0);
}

void atbm_os_DeleteSem(atbm_os_wait_queue_head_t *pulSem)
{
    os_semaphore_uninit(pulSem);
}

atbm_uint8 atbm_os_wait_event_timeout(atbm_os_wait_queue_head_t *pulSem,
                                      atbm_uint32 ulTimeout)
{
    int ret;

    ret = os_semaphore_wait_timeout(pulSem, ulTimeout);
    if (ret == -1) {
        return 0;   /* timeout */
    }
    return 1;       /* signalled */
}

void atbm_os_wakeup_event(atbm_os_wait_queue_head_t *pulSem)
{
    os_semaphore_post(pulSem);
}

int atbm_os_wait_event_count_get(atbm_os_wait_queue_head_t *pulSem)
{
    return (int)os_semaphore_get_value(pulSem);
}

/* --------------------------------------------------------------------------
 *  Mutex
 * -------------------------------------------------------------------------- */

atbm_uint32 atbm_os_mutexLockInit(atbm_mutex *pmutex)
{
    os_mutex_init(pmutex);
    return 0;
}

atbm_uint8 atbm_os_DeleteMutex(atbm_mutex *pmutex)
{
    os_mutex_uninit(pmutex);
    return 0;
}

atbm_uint8 atbm_os_mutexLock(atbm_mutex *pmutex, atbm_uint32 ulTimeout)
{
    int ret;

    if (ulTimeout == 0) {
        os_mutex_lock(pmutex);
        return 0;
    }

    ret = os_mutex_lock_timeout(pmutex, ulTimeout);
    if (ret == 0) {
        return 0;
    }
    return 1;   /* timeout */
}

atbm_uint8 atbm_os_mutexUnLock(atbm_mutex *pmutex)
{
    os_mutex_unlock(pmutex);
    return 0;
}

atbm_uint8 atbm_os_mutextryLock(atbm_mutex *pmutex)
{
    /* Vendor callers use 0 as "acquired", matching the Linux port. */
    return (os_mutex_try_lock(pmutex) != 0) ? 0 : 1;
}
