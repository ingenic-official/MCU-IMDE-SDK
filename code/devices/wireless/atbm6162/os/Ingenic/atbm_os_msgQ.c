/**
 * @file atbm_os_msgQ.c
 * @brief ATBM message queue — FreeRTOS queue backend.
 *
 * Matches the old platform port: a real FreeRTOS queue is used, so
 * blocking send/receive use the same tick based semantics as
 * xQueueSend()/xQueueReceive() (no polling / sleep back-off).
 */
#include "atbm_os_msgQ.h"
#include "atbm_os_debug.h"
#include "os/os.h"          /* os_in_handler_mode */

atbm_int8 atbm_os_MsgQ_Create(atbm_os_msgq *pmsgQ,
                              atbm_void *pstack,
                              atbm_uint32 item_size,
                              atbm_uint32 item_num)
{
    (void)pstack;   /* storage is taken from the FreeRTOS heap */

    *pmsgQ = xQueueCreate((UBaseType_t)item_num, (UBaseType_t)item_size);
    if (*pmsgQ == NULL) {
        iot_printf("atbm_os_MsgQ_Create: create failed\n");
        return -1;
    }
    return 0;
}

atbm_int8 atbm_os_MsgQ_Delete(atbm_os_msgq *pmsgQ)
{
    vQueueDelete(*pmsgQ);
    *pmsgQ = NULL;
    return 0;
}

atbm_int8 atbm_os_MsgQ_Recv(atbm_os_msgq *pmsgQ,
                            atbm_void *pbuf,
                            atbm_uint32 len,
                            int timeout)
{
    TickType_t ticks = portMAX_DELAY;

    (void)len;
    if (timeout != 0) {
        ticks = (TickType_t)(timeout / portTICK_PERIOD_MS);
        if (ticks == 0) {
            ticks = 1;
        }
    }
    if (xQueueReceive(*pmsgQ, pbuf, ticks) != 1) {
        iot_printf("atbm_os_MsgQ_Recv err\r\n");
        return -1;
    }
    return 0;
}

atbm_int8 atbm_os_MsgQ_Send(atbm_os_msgq *pmsgQ,
                            atbm_void *pbuf,
                            atbm_uint32 len,
                            int timeout)
{
    TickType_t ticks = portMAX_DELAY;
    BaseType_t taskWoken = 0;
    int mode;

    (void)len;
    if (timeout != 0) {
        ticks = (TickType_t)(timeout / portTICK_PERIOD_MS);
        if (ticks == 0) {
            ticks = 1;
        }
    }
    mode = os_in_handler_mode();
    if (mode) {
        if (xQueueSendFromISR(*pmsgQ, pbuf, &taskWoken) != 1) {
            iot_printf("xQueueSendFromISR err\r\n");
            return -1;
        }
        if (mode == 1) {
            portEND_SWITCHING_ISR(taskWoken);
        }
    } else {
        if (xQueueSend(*pmsgQ, pbuf, ticks) != 1) {
            iot_printf("xQueueSend err\r\n");
            return -1;
        }
    }
    return 0;
}
