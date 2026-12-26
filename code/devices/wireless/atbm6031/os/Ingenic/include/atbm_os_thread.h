/**
 * @file atbm_os_thread.h
 * @brief ATBM OS thread abstraction — mapped to proj os/thread.h.
 */
#ifndef ATBM_OS_THREAD_H
#define ATBM_OS_THREAD_H

#include "atbm_type.h"
#include "os/thread.h"

/* Thread priority definitions — mapped to proj os_priority_id. */
#define BH_TASK_PRIO            OS_priority_realtime
#define TX_BH_TASK_PRIO         OS_priority_realtime
#define RX_BH_TASK_PRIO         OS_priority_realtime
#define HIF_TASK_PRIO           OS_priority_high
#define WORK_TASK_PRIO          OS_priority_high
#define ELOOP_TASK_PRIO         OS_priority_high
#define TEST_TASK_PRIO          OS_priority_normal
#define BLE_XMIT_PRIO           OS_priority_normal
#define BLE_RECV_PRIO           OS_priority_normal
#define CMPL_BH_TASK_PRIO       OS_priority_normal

typedef thread_ptr_t pAtbm_thread_t;

pAtbm_thread_t atbm_createThread(const char *name,
                                 thread_func_t task,
                                 atbm_void *p_arg,
                                 int prio);

int atbm_stopThread(pAtbm_thread_t thread_id);
int atbm_ThreadStopEvent(pAtbm_thread_t thread_id);
void *atbm_getCurThreadId(void);

#endif /* ATBM_OS_THREAD_H */
