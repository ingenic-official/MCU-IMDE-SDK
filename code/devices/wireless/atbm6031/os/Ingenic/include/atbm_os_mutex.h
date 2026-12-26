/**
 * @file atbm_os_mutex.h
 * @brief ATBM OS mutex/semaphore abstraction — mapped to proj os/mutex.h and os/semaphore.h.
 */
#ifndef ATBM_OS_MUTEX_H
#define ATBM_OS_MUTEX_H

#include "atbm_type.h"
#include "os/mutex.h"
#include "os/semaphore.h"

typedef struct mutex atbm_mutex;

#define semaphore_def

#ifdef semaphore_def
typedef semaphore_t atbm_os_wait_queue_head_t;
#else
typedef thread_waiter_t atbm_os_wait_queue_head_t;
#endif

/* semaphore / wait event */
atbm_uint8 atbm_os_wait_event_timeout(atbm_os_wait_queue_head_t *pulSemId,
                                      atbm_uint32 ulTimeout);
void      atbm_os_wakeup_event(atbm_os_wait_queue_head_t *pulSemId);
void      atbm_os_init_waitevent(atbm_os_wait_queue_head_t *pulSemId);
int       atbm_os_wait_event_count_get(atbm_os_wait_queue_head_t *pulSemId);
void      atbm_os_DeleteSem(atbm_os_wait_queue_head_t *pulSem);
#define   atbm_os_delete_waitevent(x) atbm_os_DeleteSem((atbm_os_wait_queue_head_t *)(x))

/* mutex */
atbm_uint32 atbm_os_mutexLockInit(atbm_mutex *pmutex_id);
atbm_uint8  atbm_os_DeleteMutex(atbm_mutex *pmutex_id);
atbm_uint8  atbm_os_mutexLock(atbm_mutex *pmutex_id, atbm_uint32 ulTimeout);
atbm_uint8  atbm_os_mutexUnLock(atbm_mutex *pmutex_id);
atbm_uint8  atbm_os_mutextryLock(atbm_mutex *pmutex_id);

#endif /* ATBM_OS_MUTEX_H */
