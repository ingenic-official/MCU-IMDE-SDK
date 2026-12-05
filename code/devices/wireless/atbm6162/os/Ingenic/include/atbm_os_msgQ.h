/**
 * @file atbm_os_msgQ.h
 * @brief ATBM message queue — mapped directly to a FreeRTOS queue.
 *
 * Matches the old platform port: the queue is a real FreeRTOS queue so
 * blocking send/receive use the same tick-based semantics as xQueueSend()
 * / xQueueReceive().
 */
#ifndef ATBM_OS_MSGQ_H
#define ATBM_OS_MSGQ_H

#include "atbm_type.h"
#include "FreeRTOS.h"
#include "queue.h"

typedef QueueHandle_t atbm_os_msgq;

atbm_int8 atbm_os_MsgQ_Create(atbm_os_msgq *pmsgQ,
                              atbm_void *pstack,
                              atbm_uint32 item_size,
                              atbm_uint32 item_num);

atbm_int8 atbm_os_MsgQ_Delete(atbm_os_msgq *pmsgQ);

atbm_int8 atbm_os_MsgQ_Recv(atbm_os_msgq *pmsgQ,
                            atbm_void *pbuf,
                            atbm_uint32 len,
                            int timeout);

atbm_int8 atbm_os_MsgQ_Send(atbm_os_msgq *pmsgQ,
                            atbm_void *pbuf,
                            atbm_uint32 len,
                            int timeout);

#endif /* ATBM_OS_MSGQ_H */
