/*
 * event_groups.c — Minimal FreeRTOS Event Groups implementation
 *
 * Provides the event group functionality required by the AIC8800 WiFi driver.
 * Uses a mutex + task notification pattern for synchronization.
 *
 * This is a simplified but functional implementation that covers the
 * API surface used by rtos_freertos.c:
 *   - xEventGroupCreate / vEventGroupDelete
 *   - xEventGroupGetBits / xEventGroupGetBitsFromISR
 *   - xEventGroupWaitBits (with clear-on-exit, wait-for-all, timeout)
 *   - xEventGroupSetBits / xEventGroupSetBitsFromISR
 *   - xEventGroupClearBits / xEventGroupClearBitsFromISR
 */

#include "event_groups.h"
#include "FreeRTOS.h"
#include "task.h"
#include "semphr.h"

/* Internal event group structure */
typedef struct {
    EventBits_t uxEventBits;
    SemaphoreHandle_t xMutex;
    /* Task notification-based signaling: waiters use xTaskNotifyWait */
    TaskHandle_t xWaitingTask;  /* only one waiter supported (sufficient for AIC8800) */
} EventGroup_t;

/* ------------------------------------------------------------------ */

EventGroupHandle_t xEventGroupCreate(void)
{
    EventGroup_t *pxEG = pvPortMalloc(sizeof(EventGroup_t));
    if (pxEG == NULL) {
        return NULL;
    }

    pxEG->uxEventBits = 0;
    pxEG->xWaitingTask = NULL;
    pxEG->xMutex = xSemaphoreCreateMutex();
    if (pxEG->xMutex == NULL) {
        vPortFree(pxEG);
        return NULL;
    }

    return (EventGroupHandle_t)pxEG;
}

/* ------------------------------------------------------------------ */

void vEventGroupDelete(EventGroupHandle_t xEventGroup)
{
    EventGroup_t *pxEG = (EventGroup_t *)xEventGroup;

    if (pxEG != NULL) {
        /* Wake up any waiting task before deletion */
        if (pxEG->xWaitingTask != NULL) {
            xTaskNotifyGive(pxEG->xWaitingTask);
        }
        vSemaphoreDelete(pxEG->xMutex);
        vPortFree(pxEG);
    }
}

/* ------------------------------------------------------------------ */

EventBits_t xEventGroupGetBits(EventGroupHandle_t xEventGroup)
{
    EventGroup_t *pxEG = (EventGroup_t *)xEventGroup;
    EventBits_t uxReturn;

    if (pxEG == NULL) {
        return 0;
    }

    xSemaphoreTake(pxEG->xMutex, portMAX_DELAY);
    uxReturn = pxEG->uxEventBits;
    xSemaphoreGive(pxEG->xMutex);

    return uxReturn;
}

/* ------------------------------------------------------------------ */

EventBits_t xEventGroupGetBitsFromISR(EventGroupHandle_t xEventGroup)
{
    EventGroup_t *pxEG = (EventGroup_t *)xEventGroup;
    EventBits_t uxReturn;

    if (pxEG == NULL) {
        return 0;
    }

    /* ISR-safe: just read the bits (32-bit aligned read is atomic on RISC-V) */
    uxReturn = pxEG->uxEventBits;
    return uxReturn;
}

/* ------------------------------------------------------------------ */

EventBits_t xEventGroupWaitBits(EventGroupHandle_t xEventGroup,
                                 const EventBits_t uxBitsToWaitFor,
                                 const BaseType_t xClearOnExit,
                                 const BaseType_t xWaitForAllBits,
                                 TickType_t xTicksToWait)
{
    EventGroup_t *pxEG = (EventGroup_t *)xEventGroup;
    EventBits_t uxReturn = 0;
    TickType_t xRemainingTicks = xTicksToWait;
    TickType_t xEntryTime;

    if (pxEG == NULL || uxBitsToWaitFor == 0) {
        return 0;
    }

    xEntryTime = xTaskGetTickCount();

    for (;;) {
        xSemaphoreTake(pxEG->xMutex, portMAX_DELAY);

        /* Check if the requested bits are set */
        if (xWaitForAllBits) {
            if ((pxEG->uxEventBits & uxBitsToWaitFor) == uxBitsToWaitFor) {
                uxReturn = pxEG->uxEventBits;
                if (xClearOnExit) {
                    pxEG->uxEventBits &= ~uxBitsToWaitFor;
                }
                xSemaphoreGive(pxEG->xMutex);
                break;
            }
        } else {
            if ((pxEG->uxEventBits & uxBitsToWaitFor) != 0) {
                uxReturn = pxEG->uxEventBits;
                if (xClearOnExit) {
                    pxEG->uxEventBits &= ~uxBitsToWaitFor;
                }
                xSemaphoreGive(pxEG->xMutex);
                break;
            }
        }

        /* Register as waiting task before releasing mutex */
        pxEG->xWaitingTask = xTaskGetCurrentTaskHandle();
        xSemaphoreGive(pxEG->xMutex);

        /* Check timeout */
        if (xTicksToWait == 0) {
            /* No block — just return current bits */
            xSemaphoreTake(pxEG->xMutex, portMAX_DELAY);
            uxReturn = pxEG->uxEventBits;
            pxEG->xWaitingTask = NULL;
            xSemaphoreGive(pxEG->xMutex);
            break;
        }

        /* Wait for notification from SetBits */
        xTaskNotifyWait(0, 0xFFFFFFFF, NULL, xRemainingTicks);

        /* Re-acquire mutex */
        xSemaphoreTake(pxEG->xMutex, portMAX_DELAY);
        pxEG->xWaitingTask = NULL;

        /* Check timeout */
        if (xTicksToWait != portMAX_DELAY) {
            TickType_t xElapsed = xTaskGetTickCount() - xEntryTime;
            if (xElapsed >= xTicksToWait) {
                uxReturn = pxEG->uxEventBits;
                xSemaphoreGive(pxEG->xMutex);
                break;
            }
            xRemainingTicks = xTicksToWait - xElapsed;
        }

        xSemaphoreGive(pxEG->xMutex);
    }

    return uxReturn;
}

/* ------------------------------------------------------------------ */

EventBits_t xEventGroupSetBits(EventGroupHandle_t xEventGroup,
                                const EventBits_t uxBitsToSet)
{
    EventGroup_t *pxEG = (EventGroup_t *)xEventGroup;
    EventBits_t uxReturn;

    if (pxEG == NULL) {
        return 0;
    }

    xSemaphoreTake(pxEG->xMutex, portMAX_DELAY);
    pxEG->uxEventBits |= uxBitsToSet;
    uxReturn = pxEG->uxEventBits;

    /* Notify waiting task */
    if (pxEG->xWaitingTask != NULL) {
        xTaskNotifyGive(pxEG->xWaitingTask);
    }

    xSemaphoreGive(pxEG->xMutex);

    return uxReturn;
}

/* ------------------------------------------------------------------ */

BaseType_t xEventGroupSetBitsFromISR(EventGroupHandle_t xEventGroup,
                                      const EventBits_t uxBitsToSet,
                                      BaseType_t *pxHigherPriorityTaskWoken)
{
    EventGroup_t *pxEG = (EventGroup_t *)xEventGroup;

    if (pxEG == NULL) {
        return pdFALSE;
    }

    /* Set bits (atomic on RISC-V for 32-bit aligned access) */
    pxEG->uxEventBits |= uxBitsToSet;

    /* Notify waiting task from ISR */
    if (pxEG->xWaitingTask != NULL) {
        vTaskNotifyGiveFromISR(pxEG->xWaitingTask,
                                pxHigherPriorityTaskWoken);
        return pdTRUE;
    }

    return pdFALSE;
}

/* ------------------------------------------------------------------ */

EventBits_t xEventGroupClearBits(EventGroupHandle_t xEventGroup,
                                  const EventBits_t uxBitsToClear)
{
    EventGroup_t *pxEG = (EventGroup_t *)xEventGroup;
    EventBits_t uxReturn;

    if (pxEG == NULL) {
        return 0;
    }

    xSemaphoreTake(pxEG->xMutex, portMAX_DELAY);
    uxReturn = pxEG->uxEventBits;
    pxEG->uxEventBits &= ~uxBitsToClear;
    xSemaphoreGive(pxEG->xMutex);

    return uxReturn;
}

/* ------------------------------------------------------------------ */

EventBits_t xEventGroupClearBitsFromISR(EventGroupHandle_t xEventGroup,
                                         const EventBits_t uxBitsToClear)
{
    EventGroup_t *pxEG = (EventGroup_t *)xEventGroup;
    EventBits_t uxReturn;

    if (pxEG == NULL) {
        return 0;
    }

    uxReturn = pxEG->uxEventBits;
    pxEG->uxEventBits &= ~uxBitsToClear;

    return uxReturn;
}
