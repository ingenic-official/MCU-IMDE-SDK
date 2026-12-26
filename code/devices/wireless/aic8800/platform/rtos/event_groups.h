/*
 * event_groups.h — FreeRTOS Event Groups API shim for AIC8800 driver
 *
 * Provides the standard FreeRTOS event_groups API declarations needed by
 * rtos_freertos.c. The Ingenic SDK's FreeRTOS (V10.0.1) is a stripped-down
 * build that omits event_groups; this shim fills the gap.
 *
 * Implementation is in event_groups.c (added to src-y alongside this header).
 */
#ifndef EVENT_GROUPS_H
#define EVENT_GROUPS_H

#include "FreeRTOS.h"
#include "task.h"

/* Event bits type — matches FreeRTOS convention (configUSE_16_BIT_TICKS=0) */
typedef uint32_t EventBits_t;

/* Opaque handle — implemented as pointer to internal struct */
typedef void *EventGroupHandle_t;

/* StaticEventGroup_t is already declared in FreeRTOS.h;
 * no re-declaration here to avoid conflict. */

/* --- Standard FreeRTOS Event Group API --- */

EventGroupHandle_t xEventGroupCreate(void);
void vEventGroupDelete(EventGroupHandle_t xEventGroup);

EventBits_t xEventGroupGetBits(EventGroupHandle_t xEventGroup);
EventBits_t xEventGroupGetBitsFromISR(EventGroupHandle_t xEventGroup);

EventBits_t xEventGroupWaitBits(EventGroupHandle_t xEventGroup,
                                 const EventBits_t uxBitsToWaitFor,
                                 const BaseType_t xClearOnExit,
                                 const BaseType_t xWaitForAllBits,
                                 TickType_t xTicksToWait);

EventBits_t xEventGroupSetBits(EventGroupHandle_t xEventGroup,
                                const EventBits_t uxBitsToSet);

BaseType_t xEventGroupSetBitsFromISR(EventGroupHandle_t xEventGroup,
                                      const EventBits_t uxBitsToSet,
                                      BaseType_t *pxHigherPriorityTaskWoken);

EventBits_t xEventGroupClearBits(EventGroupHandle_t xEventGroup,
                                  const EventBits_t uxBitsToClear);

EventBits_t xEventGroupClearBitsFromISR(EventGroupHandle_t xEventGroup,
                                         const EventBits_t uxBitsToClear);

#endif /* EVENT_GROUPS_H */
