/* STUB: l2c_api.c xSemaphore* -> osi_sem; drop when l2c_api.c uses osi. */
#ifndef FREERTOS_SEMPHR_H
#define FREERTOS_SEMPHR_H

#include "osi/semaphore.h"

#ifndef SemaphoreHandle_t
typedef osi_sem_t SemaphoreHandle_t;
#endif

#ifndef portMAX_DELAY
#define portMAX_DELAY OSI_SEM_MAX_TIMEOUT
#endif

#ifndef portTICK_PERIOD_MS
#define portTICK_PERIOD_MS 1
#endif

#ifndef xSemaphoreTake
#define xSemaphoreTake(handle, timeout) osi_sem_take(&(handle), (timeout))
#endif

#ifndef xSemaphoreGive
#define xSemaphoreGive(handle) osi_sem_give(&(handle))
#endif

#ifndef vSemaphoreDelete
#define vSemaphoreDelete(handle) osi_sem_free(&(handle))
#endif

static inline SemaphoreHandle_t
xSemaphoreCreateBinary(void)
{
	osi_sem_t sem = NULL;

	if (osi_sem_new(&sem, 1, 0) != 0) {
		return NULL;
	}
	return sem;
}

#endif
